/*
 * GDFU radio update target for ESP32 (lusoFW). "start gdfu" reboots into this mode: the
 * node beacons on the GDFU GFSK channel and a GDFU proxy (lusoFW proxy or the GDFU
 * Companion Bootloader) sends it new firmware. The image is written to the inactive OTA
 * partition while the current firmware stays intact; it boots only after the full image
 * passed the GDFU CRC16 and the ESP-IDF image check. With app rollback, a new firmware that
 * resets before running for a minute goes back to the previous one.
 */
#pragma once

#if defined(ESP32) && defined(LUSOFW_GDFU_TARGET)

#include <Arduino.h>

class DisplayDriver;

struct GdfuTargetBoardConfig {
  int8_t cs, reset, busy, dio1, rxen;
  uint16_t reset_delay_ms;
  int8_t sck, miso, mosi;
  uint8_t profile;     // 1 = 433, 2 = 868, 3 = 915
  uint8_t board_id;    // BEACON payload
  int8_t led;          // -1 if none
};

uint32_t gdfuTargetId();            // ID in the beacon (low 32 bits of the base MAC)
void gdfuTargetArm();               // next software reset enters the target mode
bool gdfuTargetRequested();         // true once after a reset armed by gdfuTargetArm()
void gdfuTargetRun(const GdfuTargetBoardConfig& cfg, DisplayDriver* disp);   // never returns
// Confirms a firmware that came by radio (cancels rollback). Call from loop(); it acts once,
// after the firmware has been running for GDFU_TARGET_CONFIRM_MS.
void gdfuTargetConfirmLoop();
void gdfuTargetConfirmNow();        // confirm the running firmware now, if it is pending
// One line: running/other OTA partition and state, and how the last radio update ended.
void gdfuTargetStatus(char* out, size_t cap);

#endif
