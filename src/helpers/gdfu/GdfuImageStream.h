/*
 * Image stream for the ESP32 GDFU target: takes the bytes of a GDFU application image,
 * plain or compressed, and hands the plain ESP32 firmware to a writer (the OTA partition).
 *
 * Plain image: an ESP-IDF app image, first byte 0xE9.
 * Compressed image ("GDZ1"), 16-byte header then a raw DEFLATE stream:
 *   [0..3] "GDZ1"  [4] algorithm, 1 = raw DEFLATE  [5..7] 0
 *   [8..11] plain size, u32 LE  [12..15] 0
 * The GDFU CRC16 and the sizes in START cover the bytes sent (the compressed ones); the
 * plain image is checked by the writer (esp_ota_end: format, SHA-256) and by finish().
 *
 * Portable: inflates with miniz tinfl (in the ESP32-S3 ROM; esptool's miniz.c on a PC).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(ESP32)
  #include <rom/miniz.h>
#elif defined(GDFU_HOST_TEST)
  #include "miniz.h"
#else
  #error "GdfuImageStream needs miniz tinfl (ESP32 ROM)"
#endif

class GdfuImageWriter {
public:
  virtual ~GdfuImageWriter() {}
  virtual bool write(const uint8_t* d, size_t n) = 0;
};

class GdfuImageStream {
public:
  static const uint32_t HEADER_SIZE = 16;

  // capacity: room for the plain image; chip_id: ESP-IDF chip ID the image must target.
  void begin(uint32_t capacity, uint16_t chip_id);
  // First bytes of the image (>= 24): plain ESP image for this chip, or a GDZ1 header.
  bool header(const uint8_t* d, size_t n);
  bool write(const uint8_t* d, size_t n, GdfuImageWriter& w);
  // All bytes received: true if a compressed stream ended exactly at its plain size.
  bool finish() const;

  bool compressed() const { return _mode == MODE_GDZ; }
  uint32_t plainSize() const { return _out; }

  static bool espHeaderOk(const uint8_t* d, size_t n, uint16_t chip_id);

private:
  enum Mode { MODE_NONE, MODE_RAW, MODE_GDZ } _mode = MODE_NONE;
  uint32_t _cap = 0, _expected = 0, _out = 0, _in = 0;
  uint16_t _chip = 0;
  bool _done = false, _failed = false;
  uint8_t _hdr[24];           // first plain bytes, held until the ESP header can be checked
  uint32_t _dict_ofs = 0;
  tinfl_decompressor _inf;
  uint8_t _dict[TINFL_LZ_DICT_SIZE];

  bool emit(const uint8_t* d, size_t n, GdfuImageWriter& w);
};
