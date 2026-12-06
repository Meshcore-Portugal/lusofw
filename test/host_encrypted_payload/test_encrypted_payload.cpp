#include <Mesh.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

using namespace mesh;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); std::exit(1); \
} } while (0)

// No cryptographic correctness is claimed here. Any attempt to authenticate,
// sign or derive a secret is unexpected in these transit/early-rejection tests.
namespace mesh {
Identity::Identity() { memset(pub_key, 0x42, sizeof(pub_key)); }
LocalIdentity::LocalIdentity() : Identity() {}
bool Identity::verify(const uint8_t*, const uint8_t*, int) const { CHECK(false); return false; }
void LocalIdentity::sign(uint8_t*, const uint8_t*, int) const { CHECK(false); }
void LocalIdentity::calcSharedSecret(uint8_t*, const uint8_t*) const { CHECK(false); }
}

struct Clock : MillisecondClock, RTCClock {
  unsigned long getMillis() override { return 100; }
  uint32_t getCurrentTime() override { return 100; }
  void setCurrentTime(uint32_t) override {}
};
struct Random : RNG {
  void random(uint8_t* dest, size_t size) override { memset(dest, 0, size); }
};
struct TestRadio : Radio {
  int recvRaw(uint8_t*, int) override { return 0; }
  uint32_t getEstAirtimeFor(int) override { return 1; }
  float packetScore(float, int) override { return 1; }
  bool startSendRaw(const uint8_t*, int) override { CHECK(false); return false; }
  bool isSendComplete() override { return true; }
  void onSendFinished() override {}
  bool isInRecvMode() const override { return true; }
};
struct Manager : PacketManager {
  Packet* allocNew() override { return nullptr; }
  void free(Packet*) override {}
  void queueOutbound(Packet*, uint8_t, uint32_t) override { CHECK(false); }
  Packet* getNextOutbound(uint32_t) override { return nullptr; }
  int getOutboundCount(uint32_t) const override { return 0; }
  int getOutboundTotal() const override { return 0; }
  int getFreeCount() const override { return 0; }
  Packet* getOutboundByIdx(int) override { return nullptr; }
  Packet* removeOutboundByIdx(int) override { return nullptr; }
  void queueInbound(Packet*, uint32_t) override { CHECK(false); }
  Packet* getNextInbound(uint32_t) override { return nullptr; }
};
struct Tables : MeshTables {
  int lookups = 0, marks = 0;
  bool wasSeen(const Packet*) override { ++lookups; return false; }
  void markSeen(const Packet*) override { ++marks; }
  void clear(const Packet*) override {}
};
struct TestMesh : Mesh {
  int forwards = 0, filters = 0, peers = 0, channels = 0;
  TestMesh(TestRadio& r, Clock& c, Random& rng, Manager& mgr, Tables& t)
    : Mesh(r, c, rng, c, mgr, t) {}
  using Mesh::onRecvPacket;
  bool allowPacketForward(const Packet*) override { ++forwards; return true; }
  bool filterRecvFloodPacket(Packet*) override { ++filters; return false; }
  int searchPeersByHash(const uint8_t*) override { ++peers; return 0; }
  int searchChannelsByHash(const uint8_t*, GroupChannel[], int) override { ++channels; return 0; }
};
struct Fixture {
  TestRadio radio;
  Clock clock;
  Random rng;
  Manager manager;
  Tables tables;
  TestMesh mesh{radio, clock, rng, manager, tables};
};

static Packet packet(uint8_t type, uint8_t route, int length, uint8_t hash_size = 1) {
  Packet p;
  p.header = (type << PH_TYPE_SHIFT) | route;
  p.payload_len = length;
  p.setPathHashSizeAndCount(hash_size, 1);
  memset(p.path, 0x42, sizeof(p.path));  // this node is the direct next hop
  memset(p.payload, 0x11, sizeof(p.payload));  // a different final recipient
  p._snr = 0;
  return p;
}

int main() {
  const uint8_t routes[] = {ROUTE_TYPE_DIRECT, ROUTE_TYPE_FLOOD,
    ROUTE_TYPE_TRANSPORT_DIRECT, ROUTE_TYPE_TRANSPORT_FLOOD};
  // Wire-format prefix lengths deliberately independent of implementation constants.
  const struct { uint8_t type; int prefix; } formats[] = {
    {PAYLOAD_TYPE_REQ, 4}, {PAYLOAD_TYPE_RESPONSE, 4}, {PAYLOAD_TYPE_TXT_MSG, 4},
    {PAYLOAD_TYPE_PATH, 4}, {PAYLOAD_TYPE_ANON_REQ, 35},
    {PAYLOAD_TYPE_GRP_TXT, 3}, {PAYLOAD_TYPE_GRP_DATA, 3}
  };
  unsigned cases = 0;
  for (auto format : formats) for (auto route : routes) {
    for (uint8_t hash_size = 1; hash_size <= 3; ++hash_size) {
      for (int length = 0; length <= MAX_PACKET_PAYLOAD; ++length) {
        bool valid = false;
        for (int blocks = 1; blocks <= 11; ++blocks)
          if (length == format.prefix + blocks * 16) valid = true;
        Fixture f;
        auto p = packet(format.type, route, length, hash_size);
        CHECK(p.hasValidEncryptedPayloadLength() == valid);
        auto action = f.mesh.onRecvPacket(&p);
        if (valid) {
          CHECK(action != ACTION_RELEASE);
          CHECK(f.tables.marks == 1);
          CHECK(f.mesh.forwards == 1);
          CHECK(p.getPathHashCount() == (p.isRouteDirect() ? 0 : 2));
        } else {
          CHECK(action == ACTION_RELEASE);
          CHECK(f.tables.lookups == 0 && f.tables.marks == 0);
          CHECK(f.mesh.forwards == 0 && f.mesh.filters == 0);
          CHECK(f.mesh.peers == 0 && f.mesh.channels == 0);
          CHECK(p.getPathHashCount() == 1);
          // Also reject packets addressed locally before any crypto lookup.
          p.payload[0] = 0x42;
          p.setPathHashCount(0);
          CHECK(f.mesh.onRecvPacket(&p) == ACTION_RELEASE);
          CHECK(f.mesh.peers == 0 && f.mesh.channels == 0);
        }
        ++cases;
      }
    }
  }
  // Non-encrypted/custom/unknown formats must not acquire an AES restriction.
  for (uint8_t type : {uint8_t(PAYLOAD_TYPE_ACK), uint8_t(PAYLOAD_TYPE_ADVERT),
       uint8_t(PAYLOAD_TYPE_TRACE), uint8_t(PAYLOAD_TYPE_MULTIPART),
       uint8_t(PAYLOAD_TYPE_CONTROL), uint8_t(PAYLOAD_TYPE_RAW_CUSTOM), uint8_t(12)}) {
    for (auto route : routes) for (int length = 0; length <= MAX_PACKET_PAYLOAD; ++length)
      CHECK(packet(type, route, length).hasValidEncryptedPayloadLength());
  }
  for (auto route : routes) {
    Fixture f;
    auto ack = packet(PAYLOAD_TYPE_ACK, route, 4);
    CHECK(f.mesh.onRecvPacket(&ack) != ACTION_RELEASE || ack.isRouteDirect());
    CHECK(f.tables.marks == 1);
  }
  // Future versions are not interpreted using V1 offsets; Dispatcher rejects
  // unsupported versions separately, before invoking Mesh.
  auto future = packet(PAYLOAD_TYPE_TXT_MSG, ROUTE_TYPE_DIRECT, 5);
  future.header |= PAYLOAD_VER_2 << PH_VER_SHIFT;
  CHECK(future.hasValidEncryptedPayloadLength());
  std::printf("PASS: %u encrypted routing cases, plus unaffected formats/versions\n", cases);
}
