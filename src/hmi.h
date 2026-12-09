// HMI: debounced active-LOW buttons and active-LOW LEDs with simple patterns.
#pragma once

#include <Arduino.h>

namespace hmi {

constexpr uint32_t SAMPLE_MS = 5;       // button sample period
constexpr uint8_t  STABLE_SAMPLES = 5;  // 5 x 5 ms = 25 ms stable to register press/release

class Button {
public:
  void begin(uint8_t pin);
  // Call every SAMPLE_MS. Returns true once per registered press (press edge).
  bool sample();

private:
  uint8_t pin_ = 0;
  bool pressed_ = false;  // debounced state
  uint8_t count_ = 0;     // consecutive samples differing from debounced state
};

enum class LedMode : uint8_t {
  Off,
  On,
  Heartbeat,  // 1 Hz, 50 %
  FastBlink,  // 10 Hz, continuous
};

class Led {
public:
  void begin(uint8_t pin);
  void set(LedMode m);                  // persistent mode
  void showResult(bool ok);             // ok: ON 1 s; fail: 10 Hz blink 2 s; then back to persistent mode
  void update(uint32_t nowMs);          // call from loop
  void write(bool on);                  // immediate, bypasses patterns (used during transactions)

private:
  uint8_t pin_ = 0;
  LedMode mode_ = LedMode::Off;
  LedMode tmpMode_ = LedMode::Off;
  uint32_t tmpUntil_ = 0;
  bool tmpActive_ = false;
};

}  // namespace hmi
