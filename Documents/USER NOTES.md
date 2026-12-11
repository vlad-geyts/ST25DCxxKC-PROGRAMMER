`Where to type the commands: in the serial monitor, not the Debug Console`.` The Debug Console is only for the hardware debugger. Typing in the serial monitor sends the keys over COM15 to the ESP32.

 1. Click inside the terminal panel that shows the serial monitor output (---    Terminal on COM15 ...) so it has keyboard focus.
 2. Type a single lowercase letter or digit, with no dash: `p`, `h`, `1` or `2`.
 3. You don't need to press Enter. The monitor sends each key as soon as you type it.

 KEY        ACTION
 `1`        Phase 1: read EH_MODE   
 `2`        Phase 2: read the dynamic registers
 `p`        Check that the tag (ST25DVxxKC) answers at A6h and AEh
 `h` or `?` Show the command list again

 # Things that may confuse you at first:
   `Typed keys aren't shown`. You only see the firmware's reply. To see what you type, add monitor_echo = yes under [env:esp32-s3-devkit-lipo] in [platformio.ini].
   `Ctrl+T is the monitor's own menu`. It is not sent to the board; Ctrl+C quits the monitor.

# To avoid missing the boot messages:
   `Use "Upload and Monitor"` (PlatformIO sidebar → Project Tasks → General), or run <pio run -t upload -t monitor>. The monitor opens automatically right after flashing, so a shorter delay would be enough.


# Tag probe on boot up
--- ST25DVxxKC-PROGRAMMER ---
Chip: ESP32-S3, CPU 80 MHz, SDK v5.5.5
I2C: SDA=GPIO48 SCL=GPIO47 100000 Hz
Probe A6h (user/dyn): OK | AEh (system): OK
Commands: 1 = Phase 1 (read EH_MODE), 2 = Phase 2 (read dynamic regs), 3 = Phase 3 (read system regs), p = probe tag, h = help
Buttons:  Button 1 = Phase 1, Button 2 = (Phase 4, not implemented yet)


# Phase 1
1
[Phase 1] Random address read: EH_MODE @ 0002h (system memory)
TX AE 00 02 | RX AF -> 01 | rc=0 (OK)
  EH_MODE = 01h  (b0=1: EH on demand only)


# Phase 2
 2
[Phase 2] Sequential random read: dynamic registers 2000h..2007h
  NOTE: reading IT_STS_Dyn (2005h) clears it.
TX A6 20 00 | RX A7 -> 01 FF 08 00 00 00 00 00 | rc=0 (OK)
  2000h GPO_CTRL_Dyn  = 01h  [GPO_EN]
  2001h (reserved)    = FFh 
  2002h EH_CTRL_Dyn   = 08h  [VCC_ON]
  2003h RF_MNGT_Dyn   = 00h  []
  2004h I2C_SSO_Dyn   = 00h  []
  2005h IT_STS_Dyn    = 00h  []
  2006h MB_CTRL_Dyn   = 00h  []
  2007h MB_LEN_Dyn    = 00h 


# Phase 3
3
[Phase 3] Sequential random reads: system memory (4 blocks)
TX AE 00 00 | RX AF -> 11 0C 01 | rc=0 (OK)
TX AE 00 0E | RX AF -> 1A | rc=0 (OK)
TX AE 00 12 | RX AF -> 00 00 | rc=0 (OK)
TX AE 00 17 | RX AF -> 51 FA 3D DC 65 67 51 02 E0 13 | rc=0 (OK)
  0000h GPO1          = 11h  [FIELD_CHANGE_EN GPO_EN]
  0001h GPO2          = 0Ch  [IT_TIME=3 -> pulse 188.1 us]
  0002h EH_MODE       = 01h  [EH on demand only]
  000Eh I2C_CFG       = 1Ah  [device code Ah, E0=1, RF_SWITCHOFF_EN=0]
  0012h DSFID         = 00h
  0013h AFI           = 00h
  0017h IC_REF        = 51h  [ST25DV16KC / ST25DV64KC]
  0018h UID (MSB..LSB) = E0 02 51 67 65 DC 3D FA
  0020h IC_REV        = 13h
  I2C_PWD (0900h) not read: requires open I2C security session (Phase 4).


# Phase 4

How to run it:
   - Button 2 or serial key 4 writes EH_MODE = 00h (energy harvesting forced on after boot).
   - Serial key r writes EH_MODE back to the factory value 01h, using the same sequence.
   - The I²C password is in kI2cPassword and set to the factory value, all zeros.

Sequence:
  1. Present the password.
  2. Check that I2C_SSO_Dyn reads 01h, meaning the session is open.
  3. Write EH_MODE.
  4. Poll for ACK until the write finishes, with a 10 ms timeout.
  5. Read EH_MODE back.
  6. Read EH_CTRL_Dyn. After writing 00h, EH_EN must be 1.
  7. Close the session by presenting a deliberately wrong password, then check that I2C_SSO_Dyn reads 00h.

Step 7 runs even when an earlier step fails, so the session never stays open. The password bytes are never printed. If any step fails, LED 2 blinks fast and the log ends with `RESULT: FAIL`.

After `r`, EH_EN stays at 1 until the next power cycle. The datasheet specifies this (Table 43), so the restore doesn't treat it as a failure.


--- ST25DVxxKC-PROGRAMMER ---
Chip: ESP32-S3, CPU 80 MHz, SDK v5.5.5
I2C: SDA=GPIO48 SCL=GPIO47 100000 Hz
Probe A6h (user/dyn): OK | AEh (system): OK
Commands: 1 = Phase 1 (read EH_MODE)
          2 = Phase 2 (read dynamic regs)
          3 = Phase 3 (read system regs)
          4 = Phase 4 (write EH_MODE = 00h, EH forced after boot)
          r = restore EH_MODE to factory value 01h
          p = probe tag, h = help
Buttons:  Button 1 = Phase 1, Button 2 = Phase 4

4
[Phase 4] Write EH_MODE @ 0002h = 00h (EH forced after boot)
  Step 1: present I2C password
TX AE 09 00 <pwd x8> 09 <pwd x8> | rc=0 (OK)
  Step 2: verify I2C_SSO_Dyn = 01h
TX A6 20 04 | RX A7 -> 01 | rc=0 (OK)
  Step 3: byte write EH_MODE
TX AE 00 02 00 | rc=0 (OK)
  Step 4: ACK polling (tW <= 5 ms, timeout 10 ms)
POLL AE: 16 polls, 4185 us | ready
  Step 5: read back EH_MODE
TX AE 00 02 | RX AF -> 00 | rc=0 (OK)
  Step 6: read EH_CTRL_Dyn
TX A6 20 02 | RX A7 -> 0B | rc=0 (OK)
  Step 7: close I2C security session (present wrong password)
TX AE 09 00 <pwd x8> 09 <pwd x8> | rc=0 (OK)
TX A6 20 04 | RX A7 -> 00 | rc=0 (OK)
          I2C_SSO_Dyn = 00h -> closed
  PASS: EH_MODE = 00h, tW = 4185 us (16 polls), EH_CTRL_Dyn = 0Bh [EH_EN=1 EH_ON=1]

  r
[Phase 4] Write EH_MODE @ 0002h = 01h (restore factory: EH on demand only)
  Step 1: present I2C password
TX AE 09 00 <pwd x8> 09 <pwd x8> | rc=0 (OK)
  Step 2: verify I2C_SSO_Dyn = 01h
TX A6 20 04 | RX A7 -> 01 | rc=0 (OK)
  Step 3: byte write EH_MODE
TX AE 00 02 01 | rc=0 (OK)
  Step 4: ACK polling (tW <= 5 ms, timeout 10 ms)
POLL AE: 16 polls, 4183 us | ready
  Step 5: read back EH_MODE
TX AE 00 02 | RX AF -> 01 | rc=0 (OK)
  Step 6: read EH_CTRL_Dyn
TX A6 20 02 | RX A7 -> 0B | rc=0 (OK)
  Step 7: close I2C security session (present wrong password)
TX AE 09 00 <pwd x8> 09 <pwd x8> | rc=0 (OK)
TX A6 20 04 | RX A7 -> 00 | rc=0 (OK)
          I2C_SSO_Dyn = 00h -> closed
  PASS: EH_MODE = 01h, tW = 4183 us (16 polls), EH_CTRL_Dyn = 0Bh [EH_EN=1 EH_ON=1]
  NOTE: writing 1 does not clear EH_EN until next power cycle (Ref A: Table 43).

  