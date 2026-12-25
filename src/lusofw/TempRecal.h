#pragma once

#include <math.h>
#include <stdint.h>

// Decides when a board temperature change calls for a radio recalibration.
// Idea and thresholds from ZephCore (liquidraver/ZephCore).
class TempRecal {
  static const uint32_t POLL_MS = 3600000;     // routine reading
  static const uint32_t CONFIRM_MS = 15000;    // second reading, or retry after a busy radio
  static constexpr float DELTA_C = 5.0f;

  uint32_t _last = 0, _wait = 0;
  float _base = NAN;
  bool _confirming = false;

public:
  bool isDue(uint32_t now) const { return now - _last >= _wait; }

  // true: recalibrate now, then call done() if the radio did it
  bool update(uint32_t now, float temp) {
    _last = now;
    _wait = POLL_MS;
    if (isnan(temp)) return false;   // no sensor
    if (isnan(_base)) _base = temp;  // first reading, close to the boot calibration
    if (fabsf(temp - _base) < DELTA_C) {
      _confirming = false;
      return false;
    }
    _wait = CONFIRM_MS;
    if (!_confirming) {
      _confirming = true;
      return false;
    }
    return true;
  }

  void done(float temp) {
    _base = temp;
    _confirming = false;
    _wait = POLL_MS;
  }
};
