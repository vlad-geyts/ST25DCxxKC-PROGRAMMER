// ST25DVxxKC-PROGRAMMER - see "DESIGN NOTES.md".
// Phase 1: random address read of EH_MODE (system memory 0002h) on Button 1.
#include <Arduino.h>
#include <Wire.h>

#include "hmi.h"
#include "st25dv.h"

// ---- Pins (DESIGN NOTES.md: HMI / I2C interface) ----
constexpr uint8_t PIN_BTN_READ  = 14;  // Button 1, active LOW
constexpr uint8_t PIN_BTN_WRITE = 13;  // Button 2, active LOW
constexpr uint8_t PIN_LED_READ  = 11;  // LED 1, active LOW
constexpr uint8_t PIN_LED_WRITE = 12;  // LED 2, active LOW
constexpr uint8_t PIN_LED_SYS   = 38;  // LED 3, active LOW (on-module)
constexpr uint8_t PIN_SDA       = 48;
constexpr uint8_t PIN_SCL       = 47;
constexpr uint8_t PIN_INT       = 21;  // ST25DV GPO, active LOW, open drain (external pull-up)

constexpr uint32_t I2C_FREQ_HZ = 100000;

static st25::ST25DV tag;
static hmi::Button btnRead, btnWrite;
static hmi::Led ledRead, ledWrite, ledSys;

// LED 3 solid ON while a transaction runs (also usable as scope marker).
static void txBegin(hmi::Led &led) {
  led.write(true);
  ledSys.write(true);
}

static void txEnd(hmi::Led &led, bool ok) {
  led.showResult(ok);
  const uint32_t now = millis();
  led.update(now);
  ledSys.update(now);
}

// ---- Phase 1: S AEh 00h 02h Sr AFh <data> NACK P ----
static void phase1ReadEhMode() {
  Serial.println("\n[Phase 1] Random address read: EH_MODE @ 0002h (system memory)");
  txBegin(ledRead);
  uint8_t val = 0xFF;
  const uint8_t rc = tag.readByte(st25::DEV_SYS, st25::REG_EH_MODE, val);
  const bool ok = (rc == st25::OK);
  txEnd(ledRead, ok);

  if (!ok) {
    Serial.printf("  FAIL: rc=%u (%s)\n", rc, st25::statusStr(rc));
    return;
  }
  Serial.printf("  EH_MODE = %02Xh  (b0=%u: %s)\n", val, val & 1,
                (val & 1) ? "EH on demand only" : "EH forced after boot");
  if (val & 0xFE) Serial.println("  WARNING: RFU bits b7-b1 not zero (FFh => read failed / device in dead state?)");
  if (val != 0x01) Serial.println("  NOTE: differs from factory value 01h");
}

static void probeAll(bool verbose) {
  const uint8_t rcU = tag.probe(st25::DEV_USER);
  const uint8_t rcS = tag.probe(st25::DEV_SYS);
  if (verbose || rcU || rcS) {
    Serial.printf("Probe A6h (user/dyn): %s | AEh (system): %s\n", st25::statusStr(rcU), st25::statusStr(rcS));
  }
  ledSys.set((rcU == st25::OK && rcS == st25::OK) ? hmi::LedMode::Heartbeat : hmi::LedMode::FastBlink);
}

static void printHelp() {
  Serial.println("Commands: 1 = Phase 1 (read EH_MODE), p = probe tag, h = help");
  Serial.println("Buttons:  Button 1 = Phase 1, Button 2 = (Phase 4, not implemented yet)");
}

void setup() {
  ledRead.begin(PIN_LED_READ);
  ledWrite.begin(PIN_LED_WRITE);
  ledSys.begin(PIN_LED_SYS);
  btnRead.begin(PIN_BTN_READ);
  btnWrite.begin(PIN_BTN_WRITE);
  pinMode(PIN_INT, INPUT);  // external pull-up; not used before later phases

  Serial.begin(115200);
  delay(2000);  // time to open the monitor

  Serial.println("\n--- ST25DVxxKC-PROGRAMMER ---");
  Serial.printf("Chip: %s, CPU %lu MHz, SDK %s\n", ESP.getChipModel(), (unsigned long)ESP.getCpuFreqMHz(),
                ESP.getSdkVersion());

  if (!tag.begin(Wire, PIN_SDA, PIN_SCL, I2C_FREQ_HZ, &Serial)) {
    Serial.println("Wire.begin FAILED");
  }
  Serial.printf("I2C: SDA=GPIO%u SCL=GPIO%u %lu Hz\n", PIN_SDA, PIN_SCL, (unsigned long)I2C_FREQ_HZ);

  probeAll(true);
  printHelp();
}

void loop() {
  static uint32_t lastSample = 0;
  const uint32_t now = millis();

  if (now - lastSample >= hmi::SAMPLE_MS) {
    lastSample = now;
    if (btnRead.sample()) phase1ReadEhMode();
    if (btnWrite.sample()) {
      Serial.println("\n[Button 2] Phase 4 not implemented yet");
      ledWrite.showResult(false);
    }
  }

  if (Serial.available()) {
    switch (Serial.read()) {
      case '1': phase1ReadEhMode(); break;
      case 'p': probeAll(true); break;
      case 'h': case '?': printHelp(); break;
      default: break;
    }
  }

  const uint32_t t = millis();
  ledRead.update(t);
  ledWrite.update(t);
  ledSys.update(t);
}
