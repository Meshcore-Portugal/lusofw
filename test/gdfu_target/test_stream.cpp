// Host test for GdfuImageStream with esptool's miniz (same tinfl as the ESP32-S3 ROM):
// g++ -DGDFU_HOST_TEST -I../../src/helpers/gdfu -I<esptool>/flasher_stub/include test_stream.cpp ../../src/helpers/gdfu/GdfuImageStream.cpp <esptool>/flasher_stub/miniz.c
#include "GdfuImageStream.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
static std::vector<uint8_t> rd(const char* p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
struct W : GdfuImageWriter { std::vector<uint8_t> out; bool write(const uint8_t* d, size_t n) override { out.insert(out.end(), d, d + n); return true; } };
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static GdfuImageStream s;   // 43 KB: keep it off the stack, as on the ESP32
static bool feed(const std::vector<uint8_t>& img, size_t chunk, W& w, uint16_t chip = 9, uint32_t cap = 0x330000) {
  s.begin(cap, chip);
  if (!s.header(img.data(), std::min(img.size(), chunk))) return false;
  for (size_t i = 0; i < img.size(); i += chunk)
    if (!s.write(&img[i], std::min(chunk, img.size() - i), w)) return false;
  return s.finish();
}
int main(int argc, char** argv) {
  auto plain = rd(argv[1]), gdz = rd(argv[2]);
  for (size_t ch : {192u, 64u, 25u, 4096u}) {
    W w; CHECK(feed(gdz, ch, w)); CHECK(w.out == plain); CHECK(s.compressed());
  }
  { W w; CHECK(feed(plain, 192, w)); CHECK(w.out == plain); CHECK(!s.compressed()); }
  { W w; CHECK(!feed(plain, 192, w, 5)); CHECK(w.out.empty()); }          // wrong chip, plain
  { W w; CHECK(!feed(gdz, 192, w, 5)); CHECK(w.out.empty()); }            // wrong chip, compressed: nothing written
  { W w; auto t = gdz; t.resize(t.size() / 2); CHECK(!feed(t, 192, w)); } // truncated: not finished
  { W w; auto c = gdz; c[5000] ^= 0x55; bool ok = feed(c, 192, w); CHECK(!ok || w.out != plain); }  // corrupted
  { W w; auto c = gdz; c[8] = 1; c[9] = 0; c[10] = 0; c[11] = 0; CHECK(!feed(c, 192, w)); }       // bad size
  { W w; CHECK(!feed(gdz, 192, w, 9, 1000000)); }                          // too big for the slot
  printf(fails ? "FAILED (%d)\n" : "stream: ALL OK\n", fails);
  return fails != 0;
}
