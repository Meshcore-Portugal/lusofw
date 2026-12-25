/*
 * GDFU target (receiver) state machine for boards without a GDFU bootloader (ESP32).
 *
 * Implements the target side of the GDFU v1 RF protocol (gdfu-bootloader
 * docs/PROTOCOL_DFU_GFSK.md): BEACON, START, DATA (init packet at offset 0), SET_TX_POWER,
 * FINISH, ABORT, ACK/NACK. Follows the session rules of the GDFU bootloader's
 * dfu_transport_radio.c / gdfu_state.c (MIT License, Copyright (c) 2026 Joao Brazio; see
 * LICENSE-GDFU-MIT.txt), so the same proxy and app can update it.
 *
 * Portable: radio, clock and flash are reached through GdfuTargetIO, so the logic can be
 * tested on a PC (tests in test/gdfu_target). The image goes to an IO-provided sink (on
 * ESP32: the inactive OTA app partition), never over the running firmware.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "gdfu_frame.h"

// Device types accepted in the init packet: 0x52 (Nordic, what nrfutil writes by default)
// and 0x53 (lusoFW ESP32 packages, which an nRF52 GDFU bootloader refuses).
#define GDFU_TARGET_DEV_TYPE_NRF   0x0052u
#define GDFU_TARGET_DEV_TYPE_ESP32 0x0053u

class GdfuTargetIO {
public:
  virtual ~GdfuTargetIO() {}
  virtual uint32_t nowMs() = 0;
  virtual bool radioSend(const uint8_t* buf, size_t len) = 0;
  virtual bool radioRecv(uint8_t* buf, size_t cap, size_t* out_len, uint32_t timeout_ms) = 0;
  virtual bool radioSetTxPower(uint8_t dbm) = 0;
  // Image sink. begin() gets the exact image size; return false if it cannot take it.
  virtual uint32_t imageCapacity() = 0;
  virtual bool imageBegin(uint32_t size) = 0;
  // Validates the first bytes of the image (format/chip) before anything is written.
  virtual bool imageHeaderOk(const uint8_t* data, size_t len) = 0;
  virtual bool imageWrite(const uint8_t* data, size_t len) = 0;
  virtual bool imageEnd() = 0;        // full image written: verify it (format, hash)
  virtual bool imageActivate() = 0;   // boot it next time
  virtual void imageAbort() = 0;
  virtual void onProgress(uint32_t done, uint32_t total) { (void)done; (void)total; }
  virtual void onState(const char* s) { (void)s; }
};

struct GdfuTargetConfig {
  uint32_t target_id;
  uint8_t profile;          // 1 = 433, 2 = 868, 3 = 915
  uint8_t board_id;         // BEACON payload
  uint8_t default_tx_dbm;   // 10..22
  uint32_t idle_timeout_ms; // no START for this long while advertising -> leave
};

class GdfuTarget {
public:
  enum Result { RUNNING, DONE_ACTIVATED, LEFT_IDLE };

  GdfuTarget(GdfuTargetIO& io, const GdfuTargetConfig& cfg) : _io(io), _cfg(cfg) {}

  void begin();
  // One beacon/receive round. Returns RUNNING until an image was activated or the idle
  // timeout expired.
  Result step();
  // Handles one decoded frame (public for tests).
  void handleFrame(const gdfu_frame_t& f);

  bool receiving() const { return _receiving; }
  uint32_t confirmedOffset() const { return _confirmed; }
  uint32_t imageSize() const { return _app_size; }

  static uint16_t crc16(const uint8_t* p, size_t n, uint16_t crc);

private:
  GdfuTargetIO& _io;
  GdfuTargetConfig _cfg;

  bool _receiving = false;
  bool _activated = false;
  uint64_t _session = 0;
  uint32_t _confirmed = 0;    // includes the init packet bytes
  uint32_t _init_len = 0;
  uint32_t _last_seq = 0, _last_off = 0;
  bool _has_last = false;
  uint32_t _app_size = 0, _written = 0;
  uint16_t _crc_expected = 0, _crc = 0xFFFF;
  uint32_t _idle_since = 0;       // last START-less advertising start / last session frame
  uint32_t _last_session_rx = 0;  // last frame of the active session
  uint32_t _last_beacon = 0;
  bool _beacon_due = true;

  void sendReply(const gdfu_frame_t& rx, gdfu_packet_type_t type, uint32_t offset);
  void ack(const gdfu_frame_t& rx, uint32_t off) { sendReply(rx, GDFU_PKT_ACK, off); }
  void nack(const gdfu_frame_t& rx, gdfu_nack_code_t c) { sendReply(rx, GDFU_PKT_NACK, (uint32_t)c); }
  void recover();
  void sendBeacon();
  void finishAckWindow(const gdfu_frame_t& finish);

  void onStart(const gdfu_frame_t& f);
  void onData(const gdfu_frame_t& f);
  void onFinish(const gdfu_frame_t& f);
  bool parseInit(const uint8_t* p, uint16_t len);
};
