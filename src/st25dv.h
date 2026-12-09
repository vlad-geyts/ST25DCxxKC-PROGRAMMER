// ST25DVxxKC I2C driver (minimal, validation oriented).
// Ref A: ST25DV04KC datasheet DS13519 Rev 8.
#pragma once

#include <Arduino.h>
#include <Wire.h>

namespace st25 {

// 7-bit I2C addresses, factory I2C_CFG (device code 1010b, E0 = 1). Ref A: Table 266.
constexpr uint8_t DEV_USER = 0x53;  // A6h / A7h : user memory, dynamic registers, mailbox
constexpr uint8_t DEV_SYS  = 0x57;  // AEh / AFh : system memory

// System memory (static registers), device DEV_SYS. Ref A: Table 13.
constexpr uint16_t REG_GPO1    = 0x0000;
constexpr uint16_t REG_GPO2    = 0x0001;
constexpr uint16_t REG_EH_MODE = 0x0002;
constexpr uint16_t REG_I2C_CFG = 0x000E;
constexpr uint16_t REG_DSFID   = 0x0012;
constexpr uint16_t REG_AFI     = 0x0013;
constexpr uint16_t REG_IC_REF  = 0x0017;
constexpr uint16_t REG_UID     = 0x0018;  // 8 bytes
constexpr uint16_t REG_IC_REV  = 0x0020;
constexpr uint16_t REG_I2C_PWD = 0x0900;  // 8 bytes, readable only with I2C session open

// Dynamic registers, device DEV_USER. Ref A: Table 14.
constexpr uint16_t DYN_GPO_CTRL = 0x2000;
constexpr uint16_t DYN_EH_CTRL  = 0x2002;
constexpr uint16_t DYN_RF_MNGT  = 0x2003;
constexpr uint16_t DYN_I2C_SSO  = 0x2004;
constexpr uint16_t DYN_IT_STS   = 0x2005;
constexpr uint16_t DYN_MB_CTRL  = 0x2006;
constexpr uint16_t DYN_MB_LEN   = 0x2007;

// Result codes. 0..5 are the Arduino Wire codes; >= 0x10 are driver codes.
enum Status : uint8_t {
  OK               = 0,
  WIRE_TOO_LONG    = 1,     // data too long for Wire buffer
  NACK_ADDR        = 2,     // NACK on device select (probe / polling)
  NACK_DATA        = 3,     // not reported by IDF >= 5.4 driver (kept for completeness)
  BUS_ERROR        = 4,     // other error; with IDF >= 5.4 this includes NACK on address or data byte
  WIRE_TIMEOUT     = 5,
  SHORT_READ       = 0x10,  // fewer bytes received than requested
  NOT_WHITELISTED  = 0x11,  // write to address outside the whitelist refused (no bus traffic)
  READY_TIMEOUT    = 0x12,  // ACK polling timed out
  BAD_ARG          = 0x13,
};

const char *statusStr(uint8_t st);

class ST25DV {
public:
  // log: optional stream for transaction logging (nullptr = silent).
  bool begin(TwoWire &wire, int sda, int scl, uint32_t freqHz, Print *log = nullptr);

  // Random address (sequential) read: S dev|W MSB LSB Sr dev|R d0 A .. dn-1 N P
  uint8_t read(uint8_t dev, uint16_t addr, uint8_t *buf, uint8_t n);
  uint8_t readByte(uint8_t dev, uint16_t addr, uint8_t &val) { return read(dev, addr, &val, 1); }

  // Byte write: S dev|W MSB LSB data P. Only whitelisted addresses are allowed.
  // For EEPROM targets (system memory) call waitReady() afterwards.
  uint8_t writeByte(uint8_t dev, uint16_t addr, uint8_t val);

  // I2C present password: S AEh 09h 00h PWD[8] 09h PWD[8] P (MSB first).
  uint8_t presentPassword(const uint8_t pwd[8]);

  // Single probe: S dev|W P. Returns OK on ACK, NACK_ADDR on NACK.
  uint8_t probe(uint8_t dev);

  // ACK polling after an EEPROM write. Reports number of polls and elapsed time.
  uint8_t waitReady(uint8_t dev, uint32_t timeoutMs, uint32_t *polls = nullptr, uint32_t *elapsedUs = nullptr);

private:
  bool isWritable(uint8_t dev, uint16_t addr) const;
  void logTx(uint8_t dev, bool rd, const uint8_t *bytes, size_t n);

  TwoWire *wire_ = nullptr;
  Print *log_ = nullptr;
};

}  // namespace st25
