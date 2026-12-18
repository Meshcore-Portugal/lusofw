/*
 * Image stream for the ESP32 GDFU target. See GdfuImageStream.h.
 */
#if defined(ESP32) || defined(GDFU_HOST_TEST)   // inflate: ESP32 ROM (or a PC test)

#include "GdfuImageStream.h"

#include <string.h>

bool GdfuImageStream::espHeaderOk(const uint8_t* d, size_t n, uint16_t chip_id) {
  // esp_image_header_t: magic 0xE9 at 0, chip_id (u16 LE) at 12.
  return n >= 24 && d[0] == 0xE9 && (uint16_t)(d[12] | (d[13] << 8)) == chip_id;
}

void GdfuImageStream::begin(uint32_t capacity, uint16_t chip_id) {
  _mode = MODE_NONE;
  _cap = capacity;
  _chip = chip_id;
  _expected = _out = _in = 0;
  _done = _failed = false;
  _dict_ofs = 0;
}

bool GdfuImageStream::header(const uint8_t* d, size_t n) {
  if (n >= 24 && memcmp(d, "GDZ1", 4) == 0) {
    uint32_t const plain = d[8] | (d[9] << 8) | (d[10] << 16) | ((uint32_t)d[11] << 24);
    if (d[4] != 1 || plain < 24 || plain > _cap) return false;
    _mode = MODE_GDZ;
    _expected = plain;
    tinfl_init(&_inf);
    return true;
  }
  if (espHeaderOk(d, n, _chip)) { _mode = MODE_RAW; return true; }
  return false;
}

// Plain bytes out. The first 24 are held back until the ESP image header can be checked,
// so a compressed image of a wrong firmware never reaches flash.
bool GdfuImageStream::emit(const uint8_t* d, size_t n, GdfuImageWriter& w) {
  if (_out + n > _cap || (_mode == MODE_GDZ && _out + n > _expected)) return false;
  if (_out < sizeof(_hdr)) {
    size_t const take = (n < sizeof(_hdr) - _out) ? n : sizeof(_hdr) - _out;
    memcpy(_hdr + _out, d, take);
    _out += take; d += take; n -= take;
    if (_out < sizeof(_hdr)) return true;
    if (!espHeaderOk(_hdr, sizeof(_hdr), _chip) || !w.write(_hdr, sizeof(_hdr))) return false;
  }
  if (n == 0) return true;
  if (!w.write(d, n)) return false;
  _out += n;
  return true;
}

bool GdfuImageStream::write(const uint8_t* d, size_t n, GdfuImageWriter& w) {
  if (_failed) return false;
  if (_mode == MODE_RAW) {
    _in += n;
    if (!emit(d, n, w)) { _failed = true; return false; }
    return true;
  }
  if (_mode != MODE_GDZ) { _failed = true; return false; }

  if (_in < HEADER_SIZE) {   // skip the GDZ1 header (always inside the first chunk)
    size_t const skip = (n < HEADER_SIZE - _in) ? n : HEADER_SIZE - _in;
    _in += skip; d += skip; n -= skip;
  }
  _in += n;
  while (n > 0 || !_done) {
    if (_done) { _failed = true; return false; }   // data after the end of the stream
    size_t in_sz = n;
    size_t const ofs = _dict_ofs;
    size_t out_sz = TINFL_LZ_DICT_SIZE - ofs;
    tinfl_status const st = tinfl_decompress(&_inf, d, &in_sz, _dict, _dict + ofs, &out_sz,
                                             TINFL_FLAG_HAS_MORE_INPUT);
    d += in_sz; n -= in_sz;
    if (out_sz && !emit(_dict + ofs, out_sz, w)) { _failed = true; return false; }
    _dict_ofs = (ofs + out_sz) & (TINFL_LZ_DICT_SIZE - 1);
    if (st == TINFL_STATUS_DONE) { _done = true; break; }
    if (st < 0) { _failed = true; return false; }
    if (st == TINFL_STATUS_NEEDS_MORE_INPUT && n == 0) break;
    if (in_sz == 0 && out_sz == 0 && st != TINFL_STATUS_HAS_MORE_OUTPUT) break;
  }
  return true;
}

bool GdfuImageStream::finish() const {
  if (_failed) return false;
  if (_mode == MODE_RAW) return _out >= 24;
  return _mode == MODE_GDZ && _done && _out == _expected;
}

#endif
