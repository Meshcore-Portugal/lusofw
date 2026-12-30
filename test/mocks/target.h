#pragma once

#include <cstdint>

// Host stand-in for the variant's target.h: the radio calls CommonRadioPrefs makes.
struct MockRadioDriver {
  bool setRxBoostedGainMode(bool) { return true; }
  void setTxPower(int8_t) { }
};

inline MockRadioDriver radio_driver;
