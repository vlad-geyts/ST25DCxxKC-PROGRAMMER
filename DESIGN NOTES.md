## ST25DVxxKC-PROGRAMMER

Simple I2C programmer for validation of selected ST25DVxxKC functionality.
Host: Olimex ESP32-S3-DevKit-LiPo (Arduino framework, PlatformIO).
Bus validation: LeCroy HDO4034 with I2C decoder.

# HMI
- GPIO38 LED 3 (`SYSTEM STATUS`). On-module green user LED. Active LOW.
- GPIO14 Button 1 (`READ` function). Active LOW.
- GPIO13 Button 2 (`WRITE` function). Active LOW.
- GPIO11 LED 1 (`READ STATUS`). Active LOW.
- GPIO12 LED 2 (`WRITE STATUS`). Active LOW.

    Button "registration" (debounce):
        - Sample buttons every 5 ms.
        - Press is registered when the pin is stable LOW for 25 ms (5 consecutive samples).
        - Action is executed on the press edge, once per press. Re-arm only after a stable release (HIGH for 25 ms).
        - Presses are ignored while an I2C transaction is in progress (busy flag).

    LED indication (LED 1 / LED 2):
        - ON during the transaction.
        - Success: steady ON for 1 s, then OFF.
        - Failure (NACK, timeout, read-back mismatch): fast blink (10 Hz) for 2 s, then OFF.

    LED 3 (SYSTEM STATUS), for debugging:
        - Slow heartbeat (1 Hz): main loop alive, idle.
        - Solid ON: I2C transaction in progress (also usable as a scope trigger / timing marker).
        - Fast blink: I2C bus error at startup (tag not answering ACK polling on A6h/AEh).

    Serial log (UART0 via CH343, 115200 baud):
        - Every transaction is printed as raw bytes plus the Wire return code, e.g.
            TX AE 00 02 | RX AF -> 01 | rc=0
          so it can be compared line by line with the HDO4034 I2C decode.
        - Optional serial menu: keys '1'..'4' run Phases 1..4 (same as buttons, faster for repeated validation runs).

# I2C interface with ST25DVxxKC
- GPIO48 - SDA (serial data)
- GPIO47 - SCL (serial clock = 100 kHz)
- GPIO21 - INT (GPO output of ST25DVxxKC, interrupt request to host). Active LOW, open drain, external pull-up.
    NOTE: moved from GPIO45 to GPIO21. GPIO45 is an ESP32-S3 strapping pin (VDD_SPI voltage select);
          a pulled-up GPO line on GPIO45 could affect boot.

    Arduino setup: Wire.begin(48, 47, 100000);   // SDA, SCL, Hz

## Device select codes (Ref A: Table 89, Table 91, Appendix B.1 Table 266)
    Device select byte = 1010 E2 E1 E0 R/W
    - Device code 1010b and E0 come from the I2C_CFG static register (000Eh). Factory values: device code = 1010b, E0 = 1b.
    - E0 is NOT a pin: with factory I2C_CFG it is always 1.

        Target                                      Write   Read    7-bit address (Arduino Wire)
        User memory / Dynamic registers / Mailbox   A6h     A7h     0x53     (E2=0, E1=1, E0=1)
        System memory                               AEh     AFh     0x57     (E2=1, E1=1, E0=1)

    CAUTION: never write I2C_CFG (000Eh) unintentionally. Changing the device code or E0 takes effect at STOP,
             and the tag no longer answers at A6h/AEh. The write path must only allow whitelisted addresses.

## Wire library return codes (endTransmission)
    Installed core: arduino-esp32 on ESP-IDF >= 5.4 (new i2c_master driver, esp32-hal-i2c-ng.c).
    0 = OK
    2 = NACK on device select - only from a zero-length write (i2c_master_probe), i.e. probe / ACK polling
    4 = other error. With this driver a NACK on the address OR on a data byte during a write with data ends up here;
        the driver does not tell which byte was NACKed -> use the HDO4034 decode to identify it.
    5 = timeout
    NOTE: rc = 3 (NACK on data) is never returned by this core.
    Reads (endTransmission(false) + requestFrom) are one combined transaction; a failure is only visible as 0 bytes received.
    Driver codes (st25dv.h): 0x10 short read, 0x11 write refused (not whitelisted), 0x12 ACK-polling timeout.

## I2C sequence building blocks
    Random address read, sequential (Ref A: section 6.5.1, 6.5.3, Fig 35):
        S  DevSel(W)  ADDR_MSB  ADDR_LSB  Sr  DevSel(R)  Data1 ACK ... DataN NACK  P
        - Dummy write (2 address bytes) without STOP, then repeated START.
        - Host ACKs every byte except the last one, which is NACKed, then STOP.
        - Arduino: endTransmission(false) (no STOP => repeated START), then requestFrom(dev, n).

    Byte write (Ref A: section 6.4.1, Fig 32):
        S  DevSel(W)  ADDR_MSB  ADDR_LSB  DATA  P
        - Internal EEPROM programming starts at STOP, duration tW (5 ms max).
        - System memory: only ONE byte per write command (sequential write is inhibited).
        - Dynamic registers: programming is immediate at STOP, no polling needed.

    Write cycle ACK polling (Ref A: section 6.4.3, Fig 34, Table 276):
        repeat { S  DevSel(W)  -> NACK = busy }  until ACK, then P
        - Timeout after 10 ms => failure.
        - Log number of polls / elapsed time (compare with tW measured on scope).
        - Verify on scope that a zero-length Wire write generates exactly "S AEh P".

    I2C present password (Ref A: section 6.6.1, Fig 36):
        S  AEh  09h  00h  PWD[63:56] ... PWD[7:0]  09h  PWD[63:56] ... PWD[7:0]  P
        - 19 bytes after device select, all ACKed. Password MSB first, sent twice, validation code 09h in between.
        - Comparison is done at STOP. Match => session open, I2C_SSO_Dyn = 01h. Mismatch => session closed, I2C_SSO_Dyn = 00h.
        - Factory I2C password = 00000000 00000000h.
        - Session closes at power-off or by presenting a wrong password.


# Development Phase 1 - RANDOM ADDRESS READ FROM SYSTEM MEMORY
    After registration of "Button 1": execute I2C command sequence (Ref A: section 6.5.1, Fig 35) to read content of a single parameter from System Memory.

        Parameter Name      Device Select           Address    Type     Factory value
        EH_MODE             E2=1, E1=1, E0=1        0002h      R/W      00000001b

        I2C COMMANDS SEQUENCE:
            - Initiate I2C Start condition.
            - Send Device Select Code with R/W bit = 0 (AEh = 10101110b), without sending a Stop condition. Device should ACK.
            - Dummy write of two address bytes (00h, 02h) to load address 0002h into the address counter, without sending a Stop condition. Device should ACK each byte.
            - Initiate another Start condition (repeated Start).
            - Repeat the Device Select Code with R/W bit = 1 (AFh = 10101111b). Device should ACK.
            - Device outputs the content of the addressed byte.
            - The I2C controller must NOT ACK the byte.
            - Initiate a Stop condition.

        Expected bus trace:  S AE(A) 00(A) 02(A) Sr AF(A) 01(N) P


# Development Phase 2 - SEQUENTIAL RANDOM ADDRESS READ FROM DYNAMIC REGISTERS
    After registration of "Button 1", execute I2C command sequence (Ref A: section 6.5.1 & 6.5.3, Fig 35) to read content of the Dynamic Registers.
    NOTE: these are Dynamic Registers (not User Memory), accessed with the user memory device select (A6h/A7h).
          2000h..2007h is contiguous (2001h is Reserved, RO), so a single sequential read of 8 bytes covers all of them.
    CAUTION: IT_STS_Dyn is cleared (00h) once read (Ref A: section 5.4.4). The Phase 2 read consumes pending interrupt flags;
             a second read shows 00h. Relevant when GPO/INT handling is added later.

        Parameter Name  Device select           Address         Type    Factory value
        GPO_CTRL_Dyn    E2=0, E1=1, E0=1        2000h           R/W     00000001b
        (Reserved)      E2=0, E1=1, E0=1        2001h           RO      -
        EH_CTRL_Dyn     E2=0, E1=1, E0=1        2002h           R/W     0000**00b
        RF_MNGT_Dyn     E2=0, E1=1, E0=1        2003h           R/W     00000000b
        I2C_SSO_Dyn     E2=0, E1=1, E0=1        2004h           RO      00000000b
        IT_STS_Dyn      E2=0, E1=1, E0=1        2005h           RO      00000000b
        MB_CTRL_Dyn     E2=0, E1=1, E0=1        2006h           R/W     00000000b
        MB_LEN_Dyn      E2=0, E1=1, E0=1        2007h           RO      00000000b

        I2C COMMANDS SEQUENCE:
            - Initiate I2C Start condition.
            - Send Device Select Code with R/W bit = 0 (A6h = 10100110b), without sending a Stop condition. Device should ACK.
            - Dummy write of two address bytes (20h, 00h) to load address 2000h into the address counter, without sending a Stop condition. Device should ACK each byte.
            - Initiate another Start condition (repeated Start).
            - Repeat the Device Select Code with R/W bit = 1 (A7h = 10100111b). Device should ACK.
            - Device outputs 8 consecutive bytes (2000h..2007h); the address counter auto-increments.
            - The I2C controller ACKs bytes 1..7 and must NOT ACK byte 8.
            - Initiate a Stop condition.

        Expected bus trace:  S A6(A) 20(A) 00(A) Sr A7(A) d0(A) d1(A) ... d6(A) d7(N) P


# Development Phase 3 - SEQUENTIAL RANDOM ADDRESS READ FROM SYSTEM MEMORY
    After registration of "Button 1", execute I2C command sequence to read content of selected system memory:

        Parameter Name  Device select           Address        Type    Factory value
        GPO1            E2=1, E1=1, E0=1        0000h          R/W     00010001b
        GPO2            E2=1, E1=1, E0=1        0001h          R/W     00001100b
        EH_MODE         E2=1, E1=1, E0=1        0002h          R/W     00000001b
        I2C_CFG         E2=1, E1=1, E0=1        000Eh          R/W     00011010b
        DSFID           E2=1, E1=1, E0=1        0012h          RO      -
        AFI             E2=1, E1=1, E0=1        0013h          RO      00000000b
        IC_REF          E2=1, E1=1, E0=1        0017h          RO      0101000*b  (50h = ST25DV04KC, 51h = ST25DV16KC/64KC; prototype reads 51h)
        UID             E2=1, E1=1, E0=1        0018h-001Fh    RO      -          (8 bytes, top bytes E0h 02h = ISO15693 / ST manufacturer code)
        IC_REV          E2=1, E1=1, E0=1        0020h          RO      -
        I2C_PWD         E2=1, E1=1, E0=1        0900h-0907h    R/W     0          (readable ONLY if I2C security session is open)

        I2C COMMANDS SEQUENCE:
            Registers are not contiguous => one sequential random address read (see building blocks) per block:
            - Block A: AEh, 0000h, Sr AFh, 3 bytes   (GPO1, GPO2, EH_MODE)
            - Block B: AEh, 000Eh, Sr AFh, 1 byte    (I2C_CFG)
            - Block C: AEh, 0012h, Sr AFh, 2 bytes   (DSFID, AFI)
            - Block D: AEh, 0017h, Sr AFh, 10 bytes  (IC_REF, UID[8], IC_REV)
            - Block E: I2C_PWD - only after the I2C security session is open (see Phase 4).
              With the session closed the device returns FFh and enters I2C "dead state" (Ref A: section 6.5) - usable as a negative test.


# Development Phase 4 - RANDOM ADDRESS WRITE TO SYSTEM MEMORY
    After registration of "Button 2", execute I2C command sequence to write New User value into selected static register.
    NOTE: I2C host must open the I2C security session (by presenting a valid I2C password) to enable write access to system configuration static registers.

        Parameter Name  Device select           Address         Type    Factory value   New User value     Comment
        EH_MODE         E2=1, E1=1, E0=1        0002h           R/W     00000001b       00000000b          To force EH after boot

        EH_MODE b0: 0 = EH forced after boot, 1 = EH on demand only (Ref A: Table 40).
        Writing 0 to EH_MODE at any time after boot also sets EH_EN (EH_CTRL_Dyn b0) to 1 immediately (Ref A: Table 43).

        I2C COMMANDS SEQUENCE:
            1. Present I2C password (factory 00..00h):
                   S AEh 09h 00h PWD[8] 09h PWD[8] P               - all bytes ACKed
            2. Verify session open: random read of I2C_SSO_Dyn:
                   S A6h 20h 04h Sr A7h -> 01h (N) P               - must be 01h, else abort
            3. Byte write EH_MODE:
                   S AEh 00h 02h 00h P                             - all bytes ACKed, programming starts at STOP
            4. ACK polling until device ready (tW <= 5 ms, timeout 10 ms):
                   S AEh (N) ... S AEh (A) P
            5. Read back EH_MODE (Phase 1 sequence) -> must be 00h.
            6. Read EH_CTRL_Dyn (2002h) -> EH_EN (b0) should be 1.
            7. (Optional) Close session: present a wrong password, verify I2C_SSO_Dyn = 00h.

        To restore factory state: same sequence with New User value = 01h.

        Firmware: Button 2 / serial '4' = write 00h; serial 'r' = restore factory 01h (same sequence).
        Step 7 is always executed once a password has been presented, also when an earlier step failed,
        so the session never stays open. The wrong password used to close it is the bitwise inverse of the valid one.
        After restore (01h), EH_EN stays 1 until the next power cycle (Ref A: Table 43) - not a failure.


# Validation with LeCroy HDO4034
    Decoder setup:
        - Display address as 8-bit (including R/W bit), so values match the datasheet (A6h/A7h/AEh/AFh).
        - Trigger on address 57h (system) or 53h (user/dynamic), 7-bit.
        - Short ground springs on probes, bandwidth limit OFF for edge measurements.
        - LED 3 "solid ON during transaction" can serve as an extra trigger / marker channel.

    Timing limits (Ref A: Table 251, up to 85 degC; Table 252 for 125 degC):
        Symbol       Parameter                               Limit                                   What to check
        fSCL         Clock frequency                         50 kHz min, 1 MHz max                   Actual SCL frequency (ESP32 often runs slightly below the set value)
        tHIGH/tLOW   Clock pulse width high/low              0.26/0.5 us min, 25 ms max (timeout)    A debugger halt mid-transfer resets the tag's I2C logic
        tSTART_OUT   Timeout on Start condition              35 ms                                   START to first SCL rising edge
        tSU:STA      Start setup time (repeated Start)       >= 250 ns                               At the repeated Start of read sequences
        tHD:STA      Start hold time                         >= 0.25 us
        tSU:STO      Stop setup time                         >= 250 ns
        tBUF         Stop to next Start                      >= 1.4 us                               In the ACK polling loop
        tSU:DAT      Data in setup time                      >= 50 ns
        tAA          SCL low to data valid (tag output)      <= 450 ns                               Tag read data
        tF (SDA out) SDA fall time (tag output)              20..120 ns
        tR           Input rise time                         < 120 ns recommended by ST              I2C spec allows 1000 ns @ 100 kHz - selects pull-up value
        tW           I2C write time                          <= 5 ms (5.5 ms @ 125 degC)             Trigger on write STOP, measure to first ACKed AEh

    Protocol checks in the decode:
        - No STOP between the dummy write and the repeated Start.
        - Host NACKs the last read byte.
        - All 19 bytes of the password command are ACKed.
        - Polling sequence shows NACK ... NACK, then ACK.

    Negative tests:
        - Write EH_MODE with session closed              -> NACK on data byte (rc = 4, confirm byte on scope), value unchanged.
        - Present wrong password                         -> I2C_SSO_Dyn = 00h.
        - Read I2C_PWD with session closed               -> FFh.
        - Write a RO register (e.g. IC_REF 0017h)        -> NACK on data byte.
        - Wrong device select (e.g. A4h)                 -> NACK on address byte (rc = 2 for probe, 4 / 0 bytes for read).


## Reference captures (Documents folder, HDO4034 LabNotebooks, saved 2026-12-14)
    Analysed offline from the raw waveforms (C1 = SCL, C2 = SDA) with tools/lnb_i2c.py:
    I2C decoded from samples, timing at 50 % crossings, rise/fall 30-70 % and 10-90 %.
    All captures were taken with EH_MODE = 00h programmed (i.e. after Phase 4, before restore).

        File                       Record             Decoded bus traffic                                                   Status
        STDV25XXKC-PROBE.lnb       1 ms,  0.4 ns/pt   S A6 A P | S AE A P (149 us apart)                                     OK
        STDV25XXKC-PHASE1.lnb      1 ms,  0.4 ns/pt   S AE 00 02 Sr AF -> 00 N P                                             OK
        STDV25XXKC-PHASE2.lnb      2 ms,  0.4 ns/pt   S A6 20 00 Sr A7 -> 01 FF 0B 00 00 00 00 00 N P  (complete)            OK
        STDV25XXKC-PHASE3.lnb      10 ms, 0.8 ns/pt   4 blocks complete: 11 0C 00 | 1A | 00 00 | 51 FA 3D DC 65 67 51 02 E0 13   OK
        STDV25XXKC-PHASE4.lnb      20 ms, 2 ns/pt     password, SSO=01, AE 00 02 00, 15 NACK + 1 ACK polls, read-back 00,
                                                      EH_CTRL 0B, wrong password (FF x8), SSO=00                             OK
        STDV25XXKC-RESTORE--00001  20 ms, 2 ns/pt     password, SSO=01, AE 00 02 01, 15 NACK + 1 ACK polls, read-back 01,
                                                      EH_CTRL 0B, wrong password, SSO=00; tW 4.40 - 4.63 ms             OK

    Device identity: ST25DV64KC (confirmed by user 2026-12-14). IC_REF = 51h, UID (MSB..LSB) = E0 02 51 67 65 DC 3D FA, IC_REV = 13h.
        User memory: 8 KB (0000h-1FFFh). MEM_SIZE (0014h-0015h) should read 07FFh.

    Measured bus timing (all captures, room temperature)           Limit (Table 251)       Result
        SCL frequency            99.98 - 100.02 kHz                50 - 1000 kHz            OK
        tHIGH / tLOW             4.97 us / 5.03 us                 >= 0.26 / >= 0.5 us      OK
        tHD:STA                  4.98 - 5.00 us                    >= 0.25 us               OK
        tSU:STA (repeated START) 7.39 us                           >= 250 ns                OK
        tSU:STO                  7.42 us                           >= 250 ns                OK
        tBUF                     129 us min (ACK polling)          >= 1.4 us                OK
        tSU:DAT (ESP32)          3.77 us min                       >= 50 ns                 OK
        tHD:DAT (ESP32)          1.22 - 1.26 us                    >= 0 ns                  OK
        tAA (tag)                169 - 212 ns                      <= 450 ns                OK
        tW (write STOP -> ready) 4.39 - 4.63 ms (bracketed by last NACK / first ACK poll)   <= 5 ms   OK (~0.4 ms margin)
        VOL / VOH                90 - 103 mV / 3.21 V              VOL <= 0.4 V             OK
        tR (pull-up), 10-90 %    89 - 94 ns   (30-70 %: 35 - 40 ns; RC ~ 40 ns)     ST recommends < 120 ns   OK
        tF, 10-90 %              16 - 22 ns   (30-70 %: 5 - 10 ns)  see NOTE 1
        Spikes < 50 ns           none
        Crosstalk                steady-HIGH line dips to 2.74 V min (VIH = 2.25 V, margin 0.49 V);
                                 steady-LOW line rises to 0.24 V max (VIL = 0.96 V, margin 0.73 V)
                                 Peaks 1-13 ns after an edge on the other line.     See NOTE 1.
        Overshoot / undershoot   3.47 V max / -0.11 V min (ESP32 abs. max VDD + 0.3 = 3.6 V)
        ACK-release pulses       SDA briefly high while SCL low at tag->ESP32 hand-over (tag releases at ~0.2 us,
                                 ESP32 drives at ~1.25 us). Normal for I2C, harmless because SCL is low.

    NOTE 1: Bandwidth limit (BwL) was ON for C1 and C2. Measured 10-90 % fall times (~17 ns) match the response of a
            20 MHz limit (0.35 / 20 MHz = 17.5 ns), so the real edges are faster than measured and the tag SDA fall time
            (Table 251: 20 - 120 ns) cannot be checked from these captures. Crosstalk peaks are also attenuated.
            Accepted for the proof-of-concept wired prototype (2026-12-14); no further SI analysis planned.
    NOTE 2: .lnb files are 10 - 50 MB each (~170 MB total). Consider Git LFS or keeping them out of git.


# Firmware notes
    - Code structure: st25dv.cpp/.h driver (read, writeByte, presentPassword, waitReady), hmi.cpp/.h (buttons, LEDs), main.cpp (state machine / serial menu).
    - Write path restricted to a whitelist of addresses (EH_MODE only for now).
    - ESP32-S3 supported CPU frequencies: 240/160/80/40/20/10 MHz. The earlier setting board_build.f_cpu = 60 MHz
      was not a valid value and the CPU fell back to 240 MHz. Changed to 80 MHz; confirmed by startup printout (2026-12-10).
    - Startup delay 5 s (2 s was too short to switch from upload to the serial monitor).
    - Serial TX buffer set to 2048 bytes (Serial.setTxBufferSize before begin). Default is 0 = only the 128-byte
      UART FIFO; when full, a print blocks until the FIFO drains to 10 bytes (~118 chars x 86.8 us = ~10 ms at 115200).
      Observed in Phase 3 as inter-transaction gaps of ~1 ms / ~0.75 ms / ~11.8 ms (2026-12-11).
    - Phase 3 verified on prototype 2026-12-11.
    - Phase 4 verified on prototype 2026-12-11 (write EH_MODE = 00h and restore to 01h).
      Measured (HDO4034, room temperature; refined 2026-12-14 from STDV25XXKC-PHASE4.lnb, see Reference captures):
        tW (write STOP -> first ACKed poll)      4.39 - 4.63 ms   (spec <= 5 ms @ 85 degC; ~0.4 ms margin)
        Firmware-reported tW (first poll -> ready) 4164 us, 16 polls (15 NACK + 1 ACK)
        Write STOP -> first poll                  ~0.6 ms   (serial logging between Step 3 and Step 4)
        Poll period / poll duration / idle        ~237 us / ~100 us / ~140 us   (tBUF >= 1.4 us OK)
        EH_CTRL_Dyn after write                   0Bh (EH_EN, EH_ON, VCC_ON)
      NOTE: I2C is unencrypted - the password is visible in clear on the bus (decode row 1).
    - Phase 1 verified on prototype 2026-12-10: probe A6h/AEh OK, EH_MODE = 01h (factory value).
    - Phase 2 verified on prototype 2026-12-10: A7h -> 01 FF 08 00 00 00 00 00 (all factory values, VCC_ON = 1).
      Reserved 2001h reads FFh but does NOT break the sequential read (no dead state; following bytes valid).


# References:
    Ref A: ST25DV04KC-datasheet.pdf (DS13519 Rev 8, covers ST25DV04KC/16KC/64KC), Documents folder
    Device under test: ST25DV64KC.

# Status (2026-12-14)
    Phases 1-4 and EH_MODE restore complete and verified on the prototype (serial log + HDO4034 captures).
    Programmer frozen as-is; further functionality may be added later.
