// ST25DVxxKC-PROGRAMMER - see "DESIGN NOTES.md".
// Phase 1: random address read of EH_MODE (system memory 0002h) on Button 1 / serial '1'.
// Phase 2: sequential read of dynamic registers 2000h..2007h on serial '2'.
// Phase 3: sequential reads of selected system registers on serial '3'.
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

// Print register value plus names of the bits that are set (names[i] = bit i, nullptr = RFU).
static void printReg(const char *name, uint16_t addr, uint8_t val, const char *const names[8]) {
  Serial.printf("  %04Xh %-13s = %02Xh ", addr, name, val);
  if (!names) { Serial.println(); return; }
  Serial.print(" [");
  bool any = false;
  for (int b = 7; b >= 0; b--) {
    if (!(val & (1 << b))) continue;
    Serial.printf("%s%s", any ? " " : "", names[b] ? names[b] : "RFU!");
    any = true;
  }
  Serial.println("]");
}

// ---- Phase 2: S A6h 20h 00h Sr A7h d0 A .. d7 N P (dynamic registers 2000h..2007h) ----
static void phase2ReadDynamic() {
  Serial.println("\n[Phase 2] Sequential random read: dynamic registers 2000h..2007h");
  Serial.println("  NOTE: reading IT_STS_Dyn (2005h) clears it.");
  txBegin(ledRead);
  uint8_t d[8];
  memset(d, 0xFF, sizeof(d));
  const uint8_t rc = tag.read(st25::DEV_USER, st25::DYN_GPO_CTRL, d, sizeof(d));
  const bool ok = (rc == st25::OK);
  txEnd(ledRead, ok);

  if (!ok) {
    Serial.printf("  FAIL: rc=%u (%s)\n", rc, st25::statusStr(rc));
    return;
  }
  static const char *const kGpoCtrl[8] = {"GPO_EN"};
  static const char *const kEhCtrl[8]  = {"EH_EN", "EH_ON", "FIELD_ON", "VCC_ON"};
  static const char *const kRfMngt[8]  = {"RF_DISABLE", "RF_SLEEP", "RF_OFF"};
  static const char *const kI2cSso[8]  = {"I2C_SSO"};
  static const char *const kItSts[8]   = {"RF_USER", "RF_ACTIVITY", "RF_INTERRUPT", "FIELD_FALLING",
                                          "FIELD_RISING", "RF_PUT_MSG", "RF_GET_MSG", "RF_WRITE"};
  static const char *const kMbCtrl[8]  = {"MB_EN", "HOST_PUT_MSG", "RF_PUT_MSG", nullptr,
                                          "HOST_MISS_MSG", "RF_MISS_MSG", "HOST_CURRENT_MSG", "RF_CURRENT_MSG"};
  printReg("GPO_CTRL_Dyn", 0x2000, d[0], kGpoCtrl);
  printReg("(reserved)",   0x2001, d[1], nullptr);
  printReg("EH_CTRL_Dyn",  0x2002, d[2], kEhCtrl);
  printReg("RF_MNGT_Dyn",  0x2003, d[3], kRfMngt);
  printReg("I2C_SSO_Dyn",  0x2004, d[4], kI2cSso);
  printReg("IT_STS_Dyn",   0x2005, d[5], kItSts);
  printReg("MB_CTRL_Dyn",  0x2006, d[6], kMbCtrl);
  printReg("MB_LEN_Dyn",   0x2007, d[7], nullptr);
  if (!(d[2] & 0x08)) Serial.println("  WARNING: VCC_ON = 0 (no VCC or LPD high?)");
}

// ---- Phase 3: sequential random reads of selected system registers (4 blocks, AEh/AFh) ----
static void phase3ReadSystem() {
  Serial.println("\n[Phase 3] Sequential random reads: system memory (4 blocks)");
  txBegin(ledRead);
  uint8_t a[3], b[1], c[2], d[10];
  memset(a, 0xFF, sizeof(a)); memset(b, 0xFF, sizeof(b)); memset(c, 0xFF, sizeof(c)); memset(d, 0xFF, sizeof(d));
  const uint8_t rcA = tag.read(st25::DEV_SYS, st25::REG_GPO1, a, sizeof(a));     // GPO1, GPO2, EH_MODE
  const uint8_t rcB = tag.read(st25::DEV_SYS, st25::REG_I2C_CFG, b, sizeof(b));  // I2C_CFG
  const uint8_t rcC = tag.read(st25::DEV_SYS, st25::REG_DSFID, c, sizeof(c));    // DSFID, AFI
  const uint8_t rcD = tag.read(st25::DEV_SYS, st25::REG_IC_REF, d, sizeof(d));   // IC_REF, UID[8], IC_REV
  const bool ok = !rcA && !rcB && !rcC && !rcD;
  txEnd(ledRead, ok);

  if (!ok) {
    Serial.printf("  FAIL: rcA=%u rcB=%u rcC=%u rcD=%u\n", rcA, rcB, rcC, rcD);
    return;
  }
  static const char *const kGpo1[8] = {"GPO_EN", "RF_USER_EN", "RF_ACTIVITY_EN", "RF_INTERRUPT_EN",
                                       "FIELD_CHANGE_EN", "RF_PUT_MSG_EN", "RF_GET_MSG_EN", "RF_WRITE_EN"};
  printReg("GPO1", 0x0000, a[0], kGpo1);
  const uint8_t itTime = (a[1] >> 2) & 0x07;
  Serial.printf("  0001h %-13s = %02Xh  [%s%sIT_TIME=%u -> pulse %.1f us]\n", "GPO2", a[1],
                (a[1] & 0x01) ? "I2C_WRITE_EN " : "", (a[1] & 0x02) ? "I2C_RF_OFF_EN " : "", itTime,
                301.0 - itTime * 37.65);
  Serial.printf("  0002h %-13s = %02Xh  [%s]\n", "EH_MODE", a[2], (a[2] & 1) ? "EH on demand only" : "EH forced after boot");
  Serial.printf("  000Eh %-13s = %02Xh  [device code %Xh, E0=%u, RF_SWITCHOFF_EN=%u]\n", "I2C_CFG", b[0],
                b[0] & 0x0F, (b[0] >> 4) & 1, (b[0] >> 5) & 1);
  Serial.printf("  0012h %-13s = %02Xh\n", "DSFID", c[0]);
  Serial.printf("  0013h %-13s = %02Xh\n", "AFI", c[1]);
  Serial.printf("  0017h %-13s = %02Xh  [%s]\n", "IC_REF", d[0],
                d[0] == 0x50 ? "ST25DV04KC" : d[0] == 0x51 ? "ST25DV16KC / ST25DV64KC" : "unexpected");
  Serial.printf("  0018h %-13s = ", "UID (MSB..LSB)");
  for (int i = 8; i >= 1; i--) Serial.printf("%02X%s", d[i], i > 1 ? " " : "\n");
  Serial.printf("  0020h %-13s = %02Xh\n", "IC_REV", d[9]);

  // Sanity checks against datasheet / factory values
  if (b[0] != 0x1A) Serial.println("  NOTE: I2C_CFG differs from factory value 1Ah");
  if (d[8] != 0xE0 || d[7] != 0x02) Serial.println("  WARNING: UID MSBs are not E0h 02h (ISO15693 / ST)");
  Serial.println("  I2C_PWD (0900h) not read: requires open I2C security session (Phase 4).");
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
  Serial.println("Commands: 1 = Phase 1 (read EH_MODE), 2 = Phase 2 (read dynamic regs), 3 = Phase 3 (read system regs), p = probe tag, h = help");
  Serial.println("Buttons:  Button 1 = Phase 1, Button 2 = (Phase 4, not implemented yet)");
}

void setup() {
  ledRead.begin(PIN_LED_READ);
  ledWrite.begin(PIN_LED_WRITE);
  ledSys.begin(PIN_LED_SYS);
  btnRead.begin(PIN_BTN_READ);
  btnWrite.begin(PIN_BTN_WRITE);
  pinMode(PIN_INT, INPUT);  // external pull-up; not used before later phases

  // Default TX buffer is 0 (only the 128-byte UART FIFO): once full, every print blocks ~10 ms
  // until the FIFO drains to 10 bytes, which shows up as irregular gaps between I2C transactions.
  Serial.setTxBufferSize(2048);  // must be called before begin()
  Serial.begin(115200);
  delay(5000);  // time to open the monitor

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
      case '2': phase2ReadDynamic(); break;
      case '3': phase3ReadSystem(); break;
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
