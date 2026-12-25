/*
 * GDFU target state machine. See GdfuTargetCore.h.
 * Session and NACK rules follow the GDFU bootloader (MIT, Copyright (c) 2026 Joao Brazio).
 */
#include "GdfuTargetCore.h"

#include <string.h>

#define GDFU_T_BEACON_MS      5000u
#define GDFU_T_DATA_RX_MS     2000u
#define GDFU_T_SESSION_MS     30000u
#define GDFU_T_FINISH_WIN_MS  12000u

// Nordic crc16_compute (CRC-16/CCITT-FALSE), as the init packet's CRC16 is made.
uint16_t GdfuTarget::crc16(const uint8_t* p, size_t n, uint16_t crc) {
  for (size_t i = 0; i < n; i++) {
    crc = (uint16_t)((uint8_t)(crc >> 8) | (crc << 8));
    crc ^= p[i];
    crc ^= (uint8_t)(crc & 0xFF) >> 4;
    crc ^= (uint16_t)((crc << 8) << 4);
    crc ^= (uint16_t)(((crc & 0xFF) << 4) << 1);
  }
  return crc;
}

void GdfuTarget::begin() {
  _io.radioSetTxPower(_cfg.default_tx_dbm);
  _receiving = false;
  _activated = false;
  _idle_since = _io.nowMs();
  _beacon_due = true;
  _io.onState("ADV");
}

void GdfuTarget::sendReply(const gdfu_frame_t& rx, gdfu_packet_type_t type, uint32_t offset) {
  gdfu_frame_t tx;
  memset(&tx, 0, sizeof(tx));
  tx.type = type;
  tx.profile = (gdfu_profile_id_t)_cfg.profile;
  tx.target_id = rx.target_id;
  tx.session_id = rx.session_id;
  tx.sequence = rx.sequence;
  tx.offset = offset;
  uint8_t raw[GDFU_MAX_FRAME_SIZE];
  size_t len = 0;
  if (gdfu_frame_encode(&tx, raw, sizeof(raw), &len)) _io.radioSend(raw, len);
}

void GdfuTarget::sendBeacon() {
  gdfu_frame_t tx;
  memset(&tx, 0, sizeof(tx));
  tx.type = GDFU_PKT_BEACON;
  tx.profile = (gdfu_profile_id_t)_cfg.profile;
  tx.target_id = _cfg.target_id;
  tx.length = 1;
  tx.payload[0] = _cfg.board_id;
  uint8_t raw[GDFU_MAX_FRAME_SIZE];
  size_t len = 0;
  if (gdfu_frame_encode(&tx, raw, sizeof(raw), &len)) _io.radioSend(raw, len);
  _last_beacon = _io.nowMs();
  _beacon_due = false;
}

void GdfuTarget::recover() {
  if (_receiving) _io.imageAbort();
  _receiving = false;
  _session = 0;
  _confirmed = _init_len = 0;
  _last_seq = _last_off = 0;
  _has_last = false;
  _app_size = _written = 0;
  _crc = 0xFFFF;
  _io.radioSetTxPower(_cfg.default_tx_dbm);   // session power is volatile
  _idle_since = _io.nowMs();
  _beacon_due = true;
  _io.onState("ADV");
}

GdfuTarget::Result GdfuTarget::step() {
  if (_activated) return DONE_ACTIVATED;
  uint32_t const now = _io.nowMs();

  if (!_receiving) {
    if (now - _idle_since >= _cfg.idle_timeout_ms) return LEFT_IDLE;
    if (_beacon_due || now - _last_beacon >= GDFU_T_BEACON_MS) sendBeacon();
  } else if (now - _last_session_rx >= GDFU_T_SESSION_MS) {
    recover();
    return RUNNING;
  }

  uint32_t timeout = GDFU_T_DATA_RX_MS;
  if (!_receiving) {
    uint32_t const since = _io.nowMs() - _last_beacon;
    timeout = since < GDFU_T_BEACON_MS ? GDFU_T_BEACON_MS - since : 1;
  }
  uint8_t raw[GDFU_MAX_FRAME_SIZE + 4];
  size_t len = 0;
  if (!_io.radioRecv(raw, sizeof(raw), &len, timeout) || len == 0) return _activated ? DONE_ACTIVATED : RUNNING;

  gdfu_frame_t f;
  if (gdfu_frame_decode(raw, len, &f) && f.target_id == _cfg.target_id && f.type != GDFU_PKT_BEACON) {
    handleFrame(f);
  }
  return _activated ? DONE_ACTIVATED : RUNNING;
}

void GdfuTarget::handleFrame(const gdfu_frame_t& f) {
  if (f.target_id != _cfg.target_id) return;   // never answer for another target

  if (f.type == GDFU_PKT_START) { onStart(f); return; }

  if (!_receiving || f.session_id != _session || _session == 0) {
    nack(f, GDFU_NACK_SESSION);
    return;
  }
  _last_session_rx = _io.nowMs();

  switch (f.type) {
    case GDFU_PKT_SET_TX_POWER:
      if (f.length != 1 || f.payload[0] < 10 || f.payload[0] > 22) { nack(f, GDFU_NACK_MALFORMED); return; }
      if (!_io.radioSetTxPower(f.payload[0])) { nack(f, GDFU_NACK_RADIO); return; }
      ack(f, _confirmed);
      return;
    case GDFU_PKT_DATA:   onData(f); return;
    case GDFU_PKT_FINISH: onFinish(f); return;
    case GDFU_PKT_ABORT:  ack(f, 0); recover(); return;
    default: return;      // ACK/NACK/reserved types from a sender: ignore
  }
}

void GdfuTarget::onStart(const gdfu_frame_t& f) {
  if (_receiving) {
    // Retried START of the open session (our ACK was lost): re-ACK, keep the transfer.
    if (f.session_id == _session) { _last_session_rx = _io.nowMs(); ack(f, _confirmed); }
    else nack(f, GDFU_NACK_BUSY);
    return;
  }
  if (f.profile != _cfg.profile || f.session_id == 0) { nack(f, GDFU_NACK_PROFILE); return; }

  // Nordic dfu_start_packet_t: [mode:1][pad:3][sd_size:4 LE][bl_size:4 LE][app_size:4 LE].
  if (f.length != 16) { nack(f, GDFU_NACK_IMAGE_META); return; }
  const uint8_t* p = f.payload;
  uint32_t const sd = p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24);
  uint32_t const bl = p[8] | (p[9] << 8) | (p[10] << 16) | ((uint32_t)p[11] << 24);
  uint32_t const app = p[12] | (p[13] << 8) | (p[14] << 16) | ((uint32_t)p[15] << 24);
  // Application images only: no SoftDevice or bootloader on this target.
  if (p[0] != 0x04 || sd != 0 || bl != 0 || app == 0 || app > _io.imageCapacity()) {
    nack(f, GDFU_NACK_IMAGE_META);
    return;
  }
  if (!_io.imageBegin(app)) { nack(f, GDFU_NACK_FLASH); return; }

  _receiving = true;
  _session = f.session_id;
  _app_size = app;
  _written = _confirmed = _init_len = 0;
  _has_last = false;
  _crc = 0xFFFF;
  _last_session_rx = _io.nowMs();
  _io.onState("RX");
  _io.onProgress(0, _app_size);
  ack(f, 0);
}

bool GdfuTarget::parseInit(const uint8_t* p, uint16_t len) {
  // device_type u16, device_rev u16, app_version u32, sd_req count u16, sd_req[n] u16, crc16 u16
  if (len < 12) return false;
  uint16_t const dev_type = p[0] | (p[1] << 8);
  if (dev_type != GDFU_TARGET_DEV_TYPE_NRF && dev_type != GDFU_TARGET_DEV_TYPE_ESP32) return false;
  uint16_t const n = p[8] | (p[9] << 8);
  uint32_t const crc_off = 10u + 2u * n;
  if (n > 16 || crc_off + 2u > len) return false;
  _crc_expected = p[crc_off] | (p[crc_off + 1] << 8);
  return true;
}

void GdfuTarget::onData(const gdfu_frame_t& f) {
  if (f.length == 0 || f.length > GDFU_MAX_PAYLOAD) { nack(f, GDFU_NACK_SEQUENCE); return; }
  if (_has_last && f.sequence == _last_seq && f.offset == _last_off) { ack(f, _confirmed); return; }   // duplicate
  if (f.offset != _confirmed) { nack(f, GDFU_NACK_SEQUENCE); return; }

  if (_confirmed == 0) {
    // Offset 0: the Nordic init packet (device type, ..., final image CRC16).
    if (!parseInit(f.payload, f.length)) { nack(f, GDFU_NACK_IMAGE_META); recover(); return; }
    _init_len = f.length;
  } else {
    uint32_t n = f.length;
    if (_written + n > _app_size) n = _app_size - _written;   // final chunk: drop the 0xFF padding
    if (n == 0) { nack(f, GDFU_NACK_IMAGE_META); recover(); return; }   // data past the image
    if (_written == 0 && !_io.imageHeaderOk(f.payload, n)) { nack(f, GDFU_NACK_IMAGE_META); recover(); return; }
    if (!_io.imageWrite(f.payload, n)) { nack(f, GDFU_NACK_FLASH); recover(); return; }
    _crc = crc16(f.payload, n, _crc);
    _written += n;
    _io.onProgress(_written, _app_size);
  }
  _confirmed += f.length;
  _last_seq = f.sequence;
  _last_off = f.offset;
  _has_last = true;
  ack(f, _confirmed);
}

void GdfuTarget::onFinish(const gdfu_frame_t& f) {
  _io.onState("CHECK");
  bool ok = _init_len > 0 && _written == _app_size && _crc == _crc_expected;
  if (ok) ok = _io.imageEnd();
  if (ok) ok = _io.imageActivate();
  if (!ok) {
    nack(f, GDFU_NACK_IMAGE_CRC);
    _io.onState("CRC ERR");
    recover();
    return;
  }
  _receiving = false;   // image is complete and set to boot; nothing to abort any more
  _io.onState("OK");
  ack(f, _confirmed);
  finishAckWindow(f);
  _activated = true;
}

// The proxy may miss our FINISH ACK and resend FINISH: keep re-ACKing it for a while.
void GdfuTarget::finishAckWindow(const gdfu_frame_t& finish) {
  uint32_t const t0 = _io.nowMs();
  while (_io.nowMs() - t0 < GDFU_T_FINISH_WIN_MS) {
    uint32_t const left = GDFU_T_FINISH_WIN_MS - (_io.nowMs() - t0);
    uint8_t raw[GDFU_MAX_FRAME_SIZE + 4];
    size_t len = 0;
    if (!_io.radioRecv(raw, sizeof(raw), &len, left) || len == 0) continue;
    gdfu_frame_t r;
    if (gdfu_frame_decode(raw, len, &r) && r.type == GDFU_PKT_FINISH && r.target_id == finish.target_id &&
        r.session_id == finish.session_id && r.sequence == finish.sequence) {
      ack(r, _confirmed);
    }
  }
}
