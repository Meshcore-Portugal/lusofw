#pragma once

#include <cstdint>
#include <cmath>
#include <cstdio>
#include "Stream.h"

inline uint32_t g_mock_millis = 0;

using std::isnan;

inline uint32_t millis() {
  return g_mock_millis;
}

inline void delay(uint32_t ms) {
  g_mock_millis += ms;
}

#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))

// ponytail: base 10 only, the one base the native sources use. For others, copy test/shims/Arduino.h.
inline char* ltoa(long value, char* str, int) {
  sprintf(str, "%ld", value);
  return str;
}
