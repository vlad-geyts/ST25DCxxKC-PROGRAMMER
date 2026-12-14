"""Decode I2C from LeCroy LabNotebook (.lnb) waveforms and measure timing vs ST25DVxxKC limits.

Usage: python lnb_i2c.py <outdir> file.lnb [file.lnb ...]
    <outdir> receives the scope screen image (PNG) embedded in each notebook.
    Requires numpy (pip install numpy). PlatformIO's Python can be used:
    %USERPROFILE%\.platformio\penv\Scripts\python.exe
Reads the LECROY_2_3 waveform blocks inside the .lnb; the trace with more edges is taken as SCL.
Edge timing reference: 50 % crossing. Rise/fall: 30 %..70 % of VOH (I2C spec convention).
Bit ownership (ESP32 vs tag) follows the I2C frame; at driver hand-over only pull-downs are attributed
to the new driver, and bit timing is discarded when a START/STOP follows (STOP/Sr preparation).
"""
import os
import re
import struct
import sys

import numpy as np

SPIKE_NS = 50e-9  # ignore pulses shorter than this (I2C spike suppression)


# ---------------------------------------------------------------- file access
def read_waves(buf):
    waves = []
    for m in re.finditer(b'WAVEDESC', buf):
        o = m.start()
        if buf[o + 16:o + 26] != b'LECROY_2_3':
            continue
        e = '<' if struct.unpack_from('<h', buf, o + 34)[0] == 1 else '>'
        comm_type = struct.unpack_from(e + 'h', buf, o + 32)[0]
        wd, ut, rd1, tt, rt, ra1, wa1 = struct.unpack_from(e + '7i', buf, o + 36)
        n = struct.unpack_from(e + 'i', buf, o + 116)[0]
        gain, voff = struct.unpack_from(e + '2f', buf, o + 156)
        dt = struct.unpack_from(e + 'f', buf, o + 176)[0]
        t0 = struct.unpack_from(e + 'd', buf, o + 180)[0]
        data_off = o + wd + ut + rd1 + tt + rt + ra1
        dtype = np.dtype(e + ('i2' if comm_type == 1 else 'i1'))
        raw = np.frombuffer(buf, dtype=dtype, count=n, offset=data_off)
        v = raw.astype(np.float32) * gain - voff
        waves.append({'v': v, 'dt': dt, 't0': t0})
    return waves


def extract_png(buf, path):
    i = buf.find(b'\x89PNG\r\n\x1a\n')
    if i < 0:
        return False
    j = buf.find(b'IEND', i)
    open(path, 'wb').write(buf[i:j + 8])
    return True


# ---------------------------------------------------------------- signal helpers
def levels(v):
    mid = (float(v.max()) + float(v.min())) / 2
    hi = float(np.median(v[v > mid]))
    lo = float(np.median(v[v < mid]))
    return lo, hi


def edges(v, dt, t0, lo, hi):
    """Hysteresis digitizing at 30/70 %. Returns list of (t50, rising, t_rf, i30, i70)."""
    span = hi - lo
    v30, v50, v70 = lo + 0.3 * span, lo + 0.5 * span, lo + 0.7 * span
    s = np.full(v.shape, -1, dtype=np.int8)
    s[v > v70] = 1
    s[v < v30] = 0
    idx = np.flatnonzero(s >= 0)
    st = s[idx]
    ch = np.flatnonzero(np.diff(st)) + 1  # positions in idx where state changes
    out = []
    for k in ch:
        i_new = idx[k]        # first sample past the far threshold
        i_old = idx[k - 1]    # last sample at the near threshold
        rising = st[k] == 1
        seg = v[i_old:i_new + 1]
        if rising:
            i50 = i_old + int(np.argmax(seg > v50))
        else:
            i50 = i_old + int(np.argmax(seg < v50))
        t_rf = (i_new - i_old) * dt
        out.append([t0 + i50 * dt, bool(rising), t_rf])
    # spike filter: drop pulse pairs shorter than SPIKE_NS
    spikes = 0
    filt = []
    for e in out:
        if filt and e[1] != filt[-1][1] and e[0] - filt[-1][0] < SPIKE_NS:
            filt.pop()
            spikes += 1
            continue
        filt.append(e)
    initial = 1 if np.median(v[:1000]) > v50 else 0
    return filt, spikes, initial


def state_at(edge_list, initial, t):
    s = initial
    for e in edge_list:
        if e[0] > t:
            break
        s = 1 if e[1] else 0
    return s


# ---------------------------------------------------------------- I2C decode + timing
def analyse(scl_e, scl_init, sda_e, sda_init):
    ev = [(e[0], 'SCL', e[1], e[2]) for e in scl_e] + [(e[0], 'SDA', e[1], e[2]) for e in sda_e]
    ev.sort(key=lambda x: x[0])
    scl, sda = scl_init, sda_init
    m = {k: [] for k in ('tHIGH', 'tLOW', 'fSCL', 'tHD_STA', 'tSU_STA', 'tSU_STO', 'tBUF',
                         'tSU_DAT', 'tHD_DAT', 'tAA', 'tR_SCL', 'tF_SCL', 'tR_SDA', 'tF_SDA_m', 'tF_SDA_s')}
    frames = []
    cur = None          # current transaction
    bits = []           # bits of current byte
    byte_idx = 0        # byte index within transaction segment (after S/Sr)
    is_read = False
    last_scl_rise = last_scl_fall = None
    last_stop = None
    pending_start = None
    prev_rise = None
    cond = False        # START/STOP seen since last SCL rise
    low_edges = []      # SDA edges while SCL low (since last SCL fall)
    prev_driver = 'M'   # driver of previous bit: 'M' master (ESP32), 'S' slave (tag)
    glitches = 0        # SDA high pulses at driver hand-over (ACK release), harmless while SCL low
    pending = []        # bit timing waiting for bit completion
    for t, ch, rising, trf in ev:
        if ch == 'SDA':
            if rising:
                m['tR_SDA'].append(trf)
            if scl == 1:
                cond = True
                if not rising:  # START / repeated START
                    if last_scl_rise is not None and cur is not None:
                        m['tSU_STA'].append(t - last_scl_rise)
                    if last_stop is not None and cur is None:
                        m['tBUF'].append(t - last_stop)
                    if cur is None:
                        cur = {'t': t, 'items': []}
                    cur['items'].append('Sr' if cur['items'] else 'S')
                    pending_start = t
                    bits, byte_idx, prev_driver = [], 0, 'M'
                else:           # STOP
                    if last_scl_rise is not None:
                        m['tSU_STO'].append(t - last_scl_rise)
                    if cur is not None:
                        cur['items'].append('P')
                        cur['t_end'] = t
                        frames.append(cur)
                    cur, last_stop, bits = None, t, []
            else:
                low_edges.append((t, rising, trf))
            sda = 1 if rising else 0
        else:  # SCL
            if rising:
                m['tR_SCL'].append(trf)
                if last_scl_fall is not None and cur is not None:
                    m['tLOW'].append(t - last_scl_fall)
                if prev_rise is not None and cur is not None and not cond and t - prev_rise < 50e-6:
                    m['fSCL'].append(1.0 / (t - prev_rise))
                prev_rise = t
                last_scl_rise = t
                cond = False
                if cur is not None:
                    nbit = len(bits)
                    # ACK bit (8) is driven by the slave for address/write bytes, by the master for read data;
                    # data bits 0..7 are driven by the slave only for read data bytes.
                    driver = 'S' if ((nbit == 8) != (is_read and byte_idx > 0)) else 'M'
                    if driver == prev_driver:
                        use = low_edges[-1:]
                    else:
                        # hand-over: a rising edge may be the previous driver releasing the line;
                        # only a pull-down can be attributed to the new driver.
                        use = [e for e in low_edges if not e[1]][-1:]
                        if len(low_edges) >= 2:
                            glitches += 1
                    # Commit only when the bit completes (next SCL fall): a START/STOP in between means
                    # the SDA edge was STOP/Sr preparation by the master, not a data bit.
                    pending = []
                    for ts, r, trf_s in use:
                        if driver == 'S':
                            pending.append(('tAA', ts - last_scl_fall))
                            if not r:
                                pending.append(('tF_SDA_s', trf_s))
                        else:
                            pending.append(('tSU_DAT', t - ts))
                            pending.append(('tHD_DAT', ts - last_scl_fall))
                            if not r:
                                pending.append(('tF_SDA_m', trf_s))
                    prev_driver = driver
                    bits.append(sda)
                    if len(bits) == 9:
                        val = int(''.join(str(b) for b in bits[:8]), 2)
                        ack = 'A' if bits[8] == 0 else 'N'
                        if byte_idx == 0:
                            is_read = bool(val & 1)
                            cur['items'].append(f'{val:02X}{ack}')
                        else:
                            cur['items'].append(f'{val:02X}{ack}')
                        byte_idx += 1
                        bits = []
            else:
                m['tF_SCL'].append(trf)
                if not cond:
                    for k, val in pending:
                        m[k].append(val)
                pending = []
                if last_scl_rise is not None and cur is not None and not cond:
                    m['tHIGH'].append(t - last_scl_rise)
                if pending_start is not None:
                    m['tHD_STA'].append(t - pending_start)
                    pending_start = None
                last_scl_fall = t
                low_edges = []
            scl = 1 if rising else 0
    m['_glitches'] = glitches
    return frames, m


LIMITS = {  # (label, unit scale, unit, min, max) - ST25DVxxKC Table 251 (85 degC)
    'fSCL':     ('SCL frequency',             1e-3, 'kHz', 50, 1000),
    'tHIGH':    ('tHIGH',                     1e6, 'us', 0.26, 25000),
    'tLOW':     ('tLOW',                      1e6, 'us', 0.5, 25000),
    'tHD_STA':  ('tHD:STA (START hold)',      1e6, 'us', 0.25, 35000),
    'tSU_STA':  ('tSU:STA (rep. START setup)', 1e9, 'ns', 250, None),
    'tSU_STO':  ('tSU:STO (STOP setup)',      1e9, 'ns', 250, None),
    'tBUF':     ('tBUF (STOP->START)',        1e6, 'us', 1.4, None),
    'tSU_DAT':  ('tSU:DAT (master data)',     1e9, 'ns', 50, None),
    'tHD_DAT':  ('tHD:DAT (master data)',     1e9, 'ns', 0, None),
    'tAA':      ('tAA (tag SCL low->SDA)',    1e9, 'ns', None, 450),
    'tR_SCL':   ('tR SCL (30-70 %)',          1e9, 'ns', None, None),
    'tF_SCL':   ('tF SCL (70-30 %)',          1e9, 'ns', None, None),
    'tR_SDA':   ('tR SDA (30-70 %)',          1e9, 'ns', None, None),
    'tF_SDA_m': ('tF SDA by ESP32 (70-30 %)', 1e9, 'ns', None, None),
    'tF_SDA_s': ('tF SDA by tag (70-30 %)',   1e9, 'ns', 20, 120),
}


def report(name, m):
    print(f'  {"parameter":30s} {"n":>5s} {"min":>10s} {"max":>10s}  limit           result')
    for k, (label, sc, unit, lo, hi) in LIMITS.items():
        a = np.array(m[k])
        if a.size == 0:
            print(f'  {label:30s} {0:5d} {"-":>10s} {"-":>10s}')
            continue
        mn, mx = a.min() * sc, a.max() * sc
        lim = ('>= %g' % lo if lo is not None else '') + (' ' if lo is not None and hi is not None else '') + \
              ('<= %g' % hi if hi is not None else '')
        ok = (lo is None or mn >= lo) and (hi is None or mx <= hi)
        res = '' if lo is None and hi is None else ('OK' if ok else 'VIOLATION')
        print(f'  {label:30s} {a.size:5d} {mn:10.3f} {mx:10.3f}  {lim:14s} {unit:3s} {res}')


def main():
    outdir = sys.argv[1]
    for path in sys.argv[2:]:
        buf = open(path, 'rb').read()
        base = os.path.splitext(os.path.basename(path))[0]
        print(f'\n===== {base}')
        if extract_png(buf, os.path.join(outdir, base + '.png')):
            print(f'  screen image -> {os.path.join(outdir, base + ".png")}')
        waves = read_waves(buf)
        info = []
        for w in waves:
            lo, hi = levels(w['v'])
            e, sp, init = edges(w['v'], w['dt'], w['t0'], lo, hi)
            info.append((w, lo, hi, e, sp, init))
        # SCL = trace with more edges
        info.sort(key=lambda x: -len(x[3]))
        (wc, loc, hic, ec, spc, ic), (wd, lod, hid, ed, spd, idd) = info
        print(f'  record: {len(wc["v"])} pts, dt={wc["dt"]*1e9:.1f} ns, t0={wc["t0"]*1e3:.3f} ms, '
              f'span={len(wc["v"])*wc["dt"]*1e3:.2f} ms')
        print(f'  SCL: VOL={loc*1e3:.0f} mV VOH={hic:.3f} V edges={len(ec)} spikes<50ns={spc}')
        print(f'  SDA: VOL={lod*1e3:.0f} mV VOH={hid:.3f} V edges={len(ed)} spikes<50ns={spd}')
        frames, m = analyse(ec, ic, ed, idd)
        prev_end = None
        for f in frames:
            gap = '' if prev_end is None else f'  (+{(f["t"]-prev_end)*1e6:8.1f} us after prev STOP)'
            print(f'  {f["t"]*1e3:9.4f} ms  dur {(f["t_end"]-f["t"])*1e6:7.1f} us  ' + ' '.join(f['items']) + gap)
            prev_end = f['t_end']
        print(f'  SDA hand-over pulses while SCL low (ACK release): {m["_glitches"]}')
        report(base, m)


if __name__ == '__main__':
    main()
