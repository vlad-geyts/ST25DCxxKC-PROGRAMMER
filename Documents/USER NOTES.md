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


# Phase 1 is completed
     Phase 1 works on your prototype. Both of the tag's addresses answered, and the trace TX AE 00 02 | RX AF -> 01 matches the expected sequence, with EH_MODE at its factory value 01h.

# Phase 2 is in progress
    I've also added Phase 2 (read the dynamic registers 2000h–2007h) on serial key 2. It builds without warnings but hasn't run on hardware yet. Button 1 still runs Phase 1, so your scope setup doesn't change.

    When you flash it and press 2, you should see something like

    TX A6 20 00 | RX A7 -> 01 FF 08 00 00 00 00 00 | rc=0 (OK)
  2000h GPO_CTRL_Dyn  = 01h  [GPO_EN]
  2002h EH_CTRL_Dyn   = 08h  [VCC_ON]
  ...