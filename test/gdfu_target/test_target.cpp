// Host test for GdfuTargetCore: g++ -I../../src/helpers/gdfu test_target.cpp ../../src/helpers/gdfu/GdfuTargetCore.cpp ../../src/helpers/gdfu/gdfu_frame.c
#include "GdfuTargetCore.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct MockIO : GdfuTargetIO {
  uint32_t t = 0;
  std::deque<std::vector<uint8_t>> rxq;
  std::vector<gdfu_frame_t> sent;
  std::vector<uint8_t> image;
  uint32_t cap = 0x140000, begun = 0;
  bool ended = false, activated = false, aborted = false, fail_write = false;
  uint8_t power = 0;
  uint32_t nowMs() override { return t; }
  bool radioSend(const uint8_t* b, size_t n) override {
    gdfu_frame_t f; assert(gdfu_frame_decode(b, n, &f)); sent.push_back(f); t += 5; return true;
  }
  bool radioRecv(uint8_t* b, size_t cap_, size_t* n, uint32_t to) override {
    if (rxq.empty()) { t += to; return false; }
    auto v = rxq.front(); rxq.pop_front(); assert(v.size() <= cap_);
    memcpy(b, v.data(), v.size()); *n = v.size(); t += 10; return true;
  }
  bool radioSetTxPower(uint8_t d) override { power = d; return true; }
  uint32_t imageCapacity() override { return cap; }
  bool imageBegin(uint32_t s) override { begun = s; image.clear(); aborted = false; return true; }
  bool imageHeaderOk(const uint8_t* d, size_t) override { return d[0] == 0xE9; }
  bool imageWrite(const uint8_t* d, size_t n) override { if (fail_write) return false; image.insert(image.end(), d, d + n); return true; }
  bool imageEnd() override { ended = true; return image.size() == begun; }
  bool imageActivate() override { activated = true; return true; }
  void imageAbort() override { aborted = true; }
};

static const uint32_t TID = 0xA1B2C3D4;
static std::vector<uint8_t> frame(gdfu_packet_type_t type, uint64_t sess, uint32_t seq, uint32_t off,
                                  const uint8_t* p = nullptr, uint16_t n = 0, uint8_t prof = 2, uint32_t tid = TID) {
  gdfu_frame_t f; memset(&f, 0, sizeof(f));
  f.type = type; f.profile = (gdfu_profile_id_t)prof; f.target_id = tid; f.session_id = sess;
  f.sequence = seq; f.offset = off; f.length = n; if (n) memcpy(f.payload, p, n);
  uint8_t raw[GDFU_MAX_FRAME_SIZE]; size_t len = 0; assert(gdfu_frame_encode(&f, raw, sizeof(raw), &len));
  return std::vector<uint8_t>(raw, raw + len);
}
static std::vector<uint8_t> startPayload(uint32_t app, uint8_t mode = 4) {
  std::vector<uint8_t> p(16, 0); p[0] = mode;
  for (int i = 0; i < 4; i++) p[12 + i] = (app >> (8 * i)) & 0xFF; return p;
}
static std::vector<uint8_t> initPkt(uint16_t crc, uint16_t dev = 0x53) {
  return { (uint8_t)dev, (uint8_t)(dev >> 8), 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0, 0xFE, 0xFF,
           (uint8_t)crc, (uint8_t)(crc >> 8) };
}

// Runs a full proxy-side transfer through handleFrame; returns the last reply.
struct Run {
  MockIO io; GdfuTarget t; uint64_t sess = 0x1122334455667788ULL; uint32_t seq = 0;
  Run() : t(io, GdfuTargetConfig{ TID, 2, 0x80, 10, 180000 }) { t.begin(); }
  gdfu_frame_t send(const std::vector<uint8_t>& raw) {
    gdfu_frame_t f; assert(gdfu_frame_decode(raw.data(), raw.size(), &f));
    size_t before = io.sent.size(); t.handleFrame(f); assert(io.sent.size() > before); return io.sent.back();
  }
};

static std::vector<uint8_t> makeImage(size_t n) {
  std::vector<uint8_t> img(n); img[0] = 0xE9;
  for (size_t i = 1; i < n; i++) img[i] = (uint8_t)(i * 31 + (i >> 7)); return img;
}

static void test_full(size_t n) {
  Run r; auto img = makeImage(n);
  uint16_t crc = GdfuTarget::crc16(img.data(), img.size(), 0xFFFF);
  auto sp = startPayload(n);
  auto a = r.send(frame(GDFU_PKT_START, r.sess, r.seq++, 0, sp.data(), 16));
  CHECK(a.type == GDFU_PKT_ACK && a.offset == 0 && r.io.begun == n);
  uint8_t pw = 20; a = r.send(frame(GDFU_PKT_SET_TX_POWER, r.sess, r.seq++, 0, &pw, 1));
  CHECK(a.type == GDFU_PKT_ACK && r.io.power == 20);
  auto ip = initPkt(crc);
  a = r.send(frame(GDFU_PKT_DATA, r.sess, r.seq++, 0, ip.data(), ip.size()));
  CHECK(a.type == GDFU_PKT_ACK && a.offset == ip.size());
  uint32_t off = ip.size();
  for (size_t i = 0; i < n; i += 192) {
    uint8_t chunk[192]; size_t c = std::min<size_t>(192, n - i); memcpy(chunk, &img[i], c);
    size_t padded = (c + 3) & ~3u; memset(chunk + c, 0xFF, padded - c);
    auto raw = frame(GDFU_PKT_DATA, r.sess, r.seq, off, chunk, padded);
    a = r.send(raw);
    CHECK(a.type == GDFU_PKT_ACK && a.offset == off + padded);
    if (i == 192 * 3) { a = r.send(raw); CHECK(a.type == GDFU_PKT_ACK && a.offset == off + padded); }  // duplicate
    r.seq++; off += padded;
  }
  CHECK(r.io.image == img);
  // FINISH: queue one resent FINISH for the ACK window
  auto fin = frame(GDFU_PKT_FINISH, r.sess, r.seq, 0);
  r.io.rxq.push_back(fin);
  size_t before = r.io.sent.size();
  gdfu_frame_t f; gdfu_frame_decode(fin.data(), fin.size(), &f); r.t.handleFrame(f);
  CHECK(r.io.sent.size() == before + 2 && r.io.sent.back().type == GDFU_PKT_ACK);
  CHECK(r.io.activated && r.t.step() == GdfuTarget::DONE_ACTIVATED);
  printf("full transfer %zu bytes: ok\n", n);
}

static void test_errors() {
  { // wrong profile, wrong mode, too big
    Run r; auto sp = startPayload(1000);
    CHECK(r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16, 1)).offset == GDFU_NACK_PROFILE);
    sp = startPayload(1000, 0x02);
    CHECK(r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16)).offset == GDFU_NACK_IMAGE_META);
    sp = startPayload(0x200000);
    CHECK(r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16)).offset == GDFU_NACK_IMAGE_META);
    CHECK(!r.t.receiving());
    // frame for another target: silent
    size_t before = r.io.sent.size(); gdfu_frame_t f; auto raw = frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16, 2, 0x1234);
    gdfu_frame_decode(raw.data(), raw.size(), &f); r.t.handleFrame(f); CHECK(r.io.sent.size() == before);
  }
  { // out of order, busy, wrong session, bad header, nRF image, CRC mismatch
    Run r; auto img = makeImage(1000); auto sp = startPayload(1000);
    r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16));
    CHECK(r.send(frame(GDFU_PKT_START, r.sess + 1, 0, 0, sp.data(), 16)).offset == GDFU_NACK_BUSY);
    CHECK(r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16)).type == GDFU_PKT_ACK);  // retried START
    CHECK(r.send(frame(GDFU_PKT_DATA, r.sess + 1, 1, 0, img.data(), 8)).offset == GDFU_NACK_SESSION);
    CHECK(r.send(frame(GDFU_PKT_DATA, r.sess, 1, 14, img.data(), 8)).offset == GDFU_NACK_SEQUENCE);
    auto ip = initPkt(0x1234);   // wrong CRC on purpose
    CHECK(r.send(frame(GDFU_PKT_DATA, r.sess, 1, 0, ip.data(), ip.size())).type == GDFU_PKT_ACK);
    uint32_t off = 14;
    for (size_t i = 0; i < 1000; i += 192) {
      size_t c = std::min<size_t>(192, 1000 - i);
      r.send(frame(GDFU_PKT_DATA, r.sess, 2 + i, off, &img[i], (c + 3) & ~3u)); off += (c + 3) & ~3u;
    }
    auto a = r.send(frame(GDFU_PKT_FINISH, r.sess, 99, 0));
    CHECK(a.type == GDFU_PKT_NACK && a.offset == GDFU_NACK_IMAGE_CRC && r.io.aborted && !r.io.activated && !r.t.receiving());
  }
  { // non-ESP image (first byte not 0xE9) refused before writing
    Run r; auto sp = startPayload(100);
    r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16));
    auto ip = initPkt(0); r.send(frame(GDFU_PKT_DATA, r.sess, 1, 0, ip.data(), ip.size()));
    uint8_t nrf[64] = { 0x00, 0x00, 0x04, 0x20 };
    CHECK(r.send(frame(GDFU_PKT_DATA, r.sess, 2, 14, nrf, 64)).offset == GDFU_NACK_IMAGE_META);
    CHECK(r.io.image.empty() && !r.t.receiving());
  }
  { // wrong device type in init packet
    Run r; auto sp = startPayload(100);
    r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16));
    auto ip = initPkt(0, 0x0099);
    CHECK(r.send(frame(GDFU_PKT_DATA, r.sess, 1, 0, ip.data(), ip.size())).offset == GDFU_NACK_IMAGE_META);
  }
  { // abort, session timeout, idle timeout, beacons
    Run r; auto sp = startPayload(100);
    r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16));
    CHECK(r.send(frame(GDFU_PKT_ABORT, r.sess, 1, 0)).type == GDFU_PKT_ACK && !r.t.receiving() && r.io.aborted);
    r.send(frame(GDFU_PKT_START, r.sess, 0, 0, sp.data(), 16));
    uint8_t pw = 22; r.send(frame(GDFU_PKT_SET_TX_POWER, r.sess, 1, 0, &pw, 1));
    for (int i = 0; i < 20 && r.t.receiving(); i++) r.t.step();   // silence -> recover after 30 s
    CHECK(!r.t.receiving() && r.io.power == 10);
    size_t beacons = 0; GdfuTarget::Result res;
    while ((res = r.t.step()) == GdfuTarget::RUNNING) {}
    for (auto& f : r.io.sent) beacons += f.type == GDFU_PKT_BEACON;
    CHECK(res == GdfuTarget::LEFT_IDLE && beacons >= 30 && beacons <= 40);
    CHECK(r.io.sent.back().type == GDFU_PKT_BEACON && r.io.sent.back().payload[0] == 0x80 && r.io.sent.back().profile == 2);
  }
  printf("error paths: ok\n");
}

int main() {
  // CRC16 check value of CRC-16/CCITT-FALSE for "123456789" is 0x29B1
  CHECK(GdfuTarget::crc16((const uint8_t*)"123456789", 9, 0xFFFF) == 0x29B1);
  test_full(1000); test_full(192 * 10); test_full(1234567);
  test_errors();
  printf(fails ? "FAILED (%d)\n" : "ALL OK\n", fails);
  return fails ? 1 : 0;
}
