#include "st25dv.h"

namespace st25 {

namespace {
// Addresses the driver is allowed to write. Anything else is refused before touching the bus.
// NEVER add I2C_CFG (000Eh): a wrong value changes the device select and the tag stops answering.
struct WriteEntry { uint8_t dev; uint16_t addr; };
constexpr WriteEntry kWriteWhitelist[] = {
  {DEV_SYS, REG_EH_MODE},
};
}  // namespace

const char *statusStr(uint8_t st) {
  switch (st) {
    case OK:              return "OK";
    case WIRE_TOO_LONG:   return "data too long";
    case NACK_ADDR:       return "NACK on address";
    case NACK_DATA:       return "NACK on data";
    case BUS_ERROR:       return "bus error / NACK";
    case WIRE_TIMEOUT:    return "Wire timeout";
    case SHORT_READ:      return "short read";
    case NOT_WHITELISTED: return "write refused (not whitelisted)";
    case READY_TIMEOUT:   return "ready timeout";
    case BAD_ARG:         return "bad argument";
    default:              return "unknown";
  }
}

bool ST25DV::begin(TwoWire &wire, int sda, int scl, uint32_t freqHz, Print *log) {
  wire_ = &wire;
  log_ = log;
  return wire_->begin(sda, scl, freqHz);
}

void ST25DV::logTx(uint8_t dev, bool rd, const uint8_t *bytes, size_t n) {
  if (!log_) return;
  log_->printf("%s %02X", rd ? "RX" : "TX", (dev << 1) | (rd ? 1 : 0));
  if (rd) log_->print(" ->");
  for (size_t i = 0; i < n; i++) log_->printf(" %02X", bytes[i]);
}

uint8_t ST25DV::read(uint8_t dev, uint16_t addr, uint8_t *buf, uint8_t n) {
  if (!wire_ || !buf || n == 0) return BAD_ARG;

  const uint8_t a[2] = {uint8_t(addr >> 8), uint8_t(addr & 0xFF)};
  wire_->beginTransmission(dev);
  wire_->write(a, 2);
  // false = no STOP: the core keeps the bytes and issues them together with the read
  // as one transaction with a repeated START (i2c_master_transmit_receive).
  uint8_t rc = wire_->endTransmission(false);
  if (rc != 0) {
    logTx(dev, false, a, 2);
    if (log_) log_->printf(" | rc=%u (%s)\n", rc, statusStr(rc));
    return rc;
  }

  size_t got = wire_->requestFrom(dev, size_t(n), true);
  for (size_t i = 0; i < got && i < n; i++) buf[i] = wire_->read();

  // The bus error of a combined transaction is only visible as got == 0.
  rc = (got == n) ? OK : (got == 0 ? BUS_ERROR : SHORT_READ);

  logTx(dev, false, a, 2);
  if (log_) log_->print(" | ");
  logTx(dev, true, buf, got);
  if (log_) log_->printf(" | rc=%u (%s)\n", rc, statusStr(rc));
  return rc;
}

bool ST25DV::isWritable(uint8_t dev, uint16_t addr) const {
  for (const auto &e : kWriteWhitelist)
    if (e.dev == dev && e.addr == addr) return true;
  return false;
}

uint8_t ST25DV::writeByte(uint8_t dev, uint16_t addr, uint8_t val) {
  if (!wire_) return BAD_ARG;
  const uint8_t b[3] = {uint8_t(addr >> 8), uint8_t(addr & 0xFF), val};
  if (!isWritable(dev, addr)) {
    if (log_) log_->printf("WR %02X %04X refused: not whitelisted\n", dev << 1, addr);
    return NOT_WHITELISTED;
  }
  wire_->beginTransmission(dev);
  wire_->write(b, 3);
  uint8_t rc = wire_->endTransmission(true);
  logTx(dev, false, b, 3);
  if (log_) log_->printf(" | rc=%u (%s)\n", rc, statusStr(rc));
  return rc;
}

uint8_t ST25DV::presentPassword(const uint8_t pwd[8]) {
  if (!wire_ || !pwd) return BAD_ARG;
  uint8_t b[19];
  b[0] = 0x09;  // password address MSB
  b[1] = 0x00;  // password address LSB
  memcpy(&b[2], pwd, 8);
  b[10] = 0x09;  // validation code (present password)
  memcpy(&b[11], pwd, 8);

  wire_->beginTransmission(DEV_SYS);
  wire_->write(b, sizeof(b));
  uint8_t rc = wire_->endTransmission(true);
  // Do not log the password bytes themselves.
  if (log_) log_->printf("TX %02X 09 00 <pwd x8> 09 <pwd x8> | rc=%u (%s)\n", DEV_SYS << 1, rc, statusStr(rc));
  return rc;
}

uint8_t ST25DV::probe(uint8_t dev) {
  if (!wire_) return BAD_ARG;
  wire_->beginTransmission(dev);
  return wire_->endTransmission(true);  // zero length -> i2c_master_probe: S dev|W P
}

uint8_t ST25DV::waitReady(uint8_t dev, uint32_t timeoutMs, uint32_t *polls, uint32_t *elapsedUs) {
  if (!wire_) return BAD_ARG;
  const uint32_t t0 = micros();
  uint32_t n = 0;
  uint8_t rc;
  do {
    n++;
    rc = probe(dev);
    if (rc == OK) break;
  } while (micros() - t0 < timeoutMs * 1000UL);
  const uint32_t dt = micros() - t0;
  if (polls) *polls = n;
  if (elapsedUs) *elapsedUs = dt;
  if (log_) log_->printf("POLL %02X: %lu polls, %lu us | %s\n", dev << 1, (unsigned long)n, (unsigned long)dt,
                         rc == OK ? "ready" : "timeout");
  return rc == OK ? OK : READY_TIMEOUT;
}

}  // namespace st25
