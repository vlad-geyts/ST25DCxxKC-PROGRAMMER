#include "hmi.h"

namespace hmi {

void Button::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, INPUT_PULLUP);
  pressed_ = false;
  count_ = 0;
}

bool Button::sample() {
  const bool raw = digitalRead(pin_) == LOW;  // active LOW
  if (raw == pressed_) {
    count_ = 0;
    return false;
  }
  if (++count_ < STABLE_SAMPLES) return false;
  count_ = 0;
  pressed_ = raw;
  return pressed_;  // report only the press edge
}

void Led::begin(uint8_t pin) {
  pin_ = pin;
  pinMode(pin_, OUTPUT);
  write(false);
}

void Led::write(bool on) {
  digitalWrite(pin_, on ? LOW : HIGH);  // active LOW
}

void Led::set(LedMode m) {
  mode_ = m;
  tmpActive_ = false;
}

void Led::showResult(bool ok) {
  tmpMode_ = ok ? LedMode::On : LedMode::FastBlink;
  tmpUntil_ = millis() + (ok ? 1000 : 2000);
  tmpActive_ = true;
}

void Led::update(uint32_t nowMs) {
  if (tmpActive_ && (int32_t)(nowMs - tmpUntil_) >= 0) tmpActive_ = false;
  switch (tmpActive_ ? tmpMode_ : mode_) {
    case LedMode::Off:       write(false); break;
    case LedMode::On:        write(true); break;
    case LedMode::Heartbeat: write((nowMs % 1000) < 500); break;
    case LedMode::FastBlink: write((nowMs % 100) < 50); break;
  }
}

}  // namespace hmi
