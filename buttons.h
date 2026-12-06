#pragma once

#include <Arduino.h>
#include "config.h"

enum ButtonEvent : uint8_t {
  BTN_NONE       = 0,
  BTN1_SHORT     = 1,
  BTN1_LONG      = 2,
  BTN2_SHORT     = 3,
  BTN2_LONG      = 4
};

class DebouncedButton {
public:
  explicit DebouncedButton(uint8_t pin, ButtonEvent shortEvt, ButtonEvent longEvt)
    : _pin(pin), _shortEvt(shortEvt), _longEvt(longEvt) {}

  void begin() {
    pinMode(_pin, INPUT_PULLUP);
    _lastReading = digitalRead(_pin);
    _stableState = _lastReading;
  }

  ButtonEvent poll(uint32_t nowMs) {
    int reading = digitalRead(_pin);
    if (reading != _lastReading) {
      _lastDebounceMs = nowMs;
      _lastReading = reading;
    }

    if ((nowMs - _lastDebounceMs) >= DEBOUNCE_MS) {
      if (reading != _stableState) {
        _stableState = reading;
        if (_stableState == LOW) {
          _pressStartMs = nowMs;
          _longFired = false;
        } else {
          if (!_longFired && _pressStartMs > 0) {
            return _shortEvt;
          }
        }
      }
    }

    if (_stableState == LOW && !_longFired && _pressStartMs > 0) {
      if ((nowMs - _pressStartMs) >= LONG_PRESS_MS) {
        _longFired = true;
        return _longEvt;
      }
    }

    return BTN_NONE;
  }

private:
  static constexpr uint32_t DEBOUNCE_MS   = 35;
  static constexpr uint32_t LONG_PRESS_MS = 1400;

  uint8_t     _pin;
  ButtonEvent _shortEvt;
  ButtonEvent _longEvt;
  int         _lastReading    = HIGH;
  int         _stableState    = HIGH;
  uint32_t    _lastDebounceMs = 0;
  uint32_t    _pressStartMs   = 0;
  bool        _longFired      = false;
};

class ButtonManager {
public:
  ButtonManager()
    : _btnLeft(PIN_BTN_LEFT, BTN1_SHORT, BTN1_LONG),
      _btnRight(PIN_BTN_RIGHT, BTN2_SHORT, BTN2_LONG) {}

  void begin() {
    _btnLeft.begin();
    _btnRight.begin();
  }

  ButtonEvent poll() {
    uint32_t now = millis();
    ButtonEvent e1 = _btnLeft.poll(now);
    if (e1 != BTN_NONE) return e1;
    return _btnRight.poll(now);
  }

private:
  DebouncedButton _btnLeft;
  DebouncedButton _btnRight;
};
