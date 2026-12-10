#pragma once

/*
 * Auto interference threshold for lusofw.
 *
 * prefs.interference_threshold keeps its meaning: 0 disables the RSSI-based
 * listen-before-talk, 1..254 is a fixed threshold in dB above the measured
 * noise floor. The reserved sentinel AUTO (255) selects the built-in value.
 *
 * AUTO is a fixed 6 dB. Measured on SX1262 (T114, SF7/SF9/SF12, BW 62.5):
 * the idle RSSI read sits within -2..+1 dB of the ring-median noise floor
 * (RadioLibWrappers.cpp), independent of SF, so the margin needed is set by
 * read jitter, not by the decode limit of the spreading factor. 6 dB keeps
 * false-busy at 0 % and defers on anything about 8 dB over the floor.
 * Lower values (4) also defer on +4 dB but add a transmit delay of up to 4 s
 * (CAD max duration) on busy channels; higher values (upstream default 11
 * and the previous per-SF table) let +8 dB interferers through.
 */
class InterferenceAuto {
public:
  // Sentinel stored in prefs.interference_threshold.
  static inline const uint8_t AUTO = 255;
  static inline const uint8_t AUTO_DB = 6;

  /**
   * \brief  Resolve the RSSI listen-before-talk threshold (dB above the
   *         measured noise floor) from the user pref.
   * \param  pref  prefs.interference_threshold (0, AUTO, or 1..254 dB)
   * \return 0 to disable the check, or the threshold in dB above the floor
   */
  static int resolve(uint8_t pref) {
    return pref == AUTO ? AUTO_DB : pref;
  }
};
