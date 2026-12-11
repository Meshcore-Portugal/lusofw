// PacketFilter (src/lusofw/PacketFilter.{h,cpp}) — host tests against the REAL
// sources. Frames are taken from a field log of damaged packets.
#include <gtest/gtest.h>

#include <cstring>

#include <Packet.h>
#include <lusofw/PacketFilter.h>

namespace {

mesh::Packet make(uint8_t type, int payload_len) {
  mesh::Packet p;
  p.header = ROUTE_TYPE_FLOOD | (type << PH_TYPE_SHIFT);
  p.payload_len = payload_len;
  memset(p.payload, 0xA5, sizeof(p.payload));
  return p;
}

struct FakeRadio {
  bool crc; int16_t rc;
  int16_t getLoRaRxHeaderInfo(uint8_t*, bool* hasCRC) {
    *hasCRC = crc;  // a failing driver may still have written the out-param
    return rc;
  }
};

TEST(PacketFilter, AlignedCiphertextPasses) {
  // prefix + MAC(2) + 16*n
  mesh::Packet a = make(PAYLOAD_TYPE_GRP_TXT, 1 + 2 + 32), b = make(PAYLOAD_TYPE_TXT_MSG, 2 + 2 + 16),
               c = make(PAYLOAD_TYPE_PATH, 2 + 2 + 48), d = make(PAYLOAD_TYPE_ANON_REQ, 33 + 2 + 16);
  EXPECT_TRUE(PacketFilter::isCipherAligned(&a));
  EXPECT_TRUE(PacketFilter::isCipherAligned(&b));
  EXPECT_TRUE(PacketFilter::isCipherAligned(&c));
  EXPECT_TRUE(PacketFilter::isCipherAligned(&d));
}

TEST(PacketFilter, MisalignedCiphertextDropped) {
  struct { uint8_t type; int prefix; } cases[] = {
    {PAYLOAD_TYPE_REQ, 2}, {PAYLOAD_TYPE_RESPONSE, 2}, {PAYLOAD_TYPE_TXT_MSG, 2}, {PAYLOAD_TYPE_PATH, 2},
    {PAYLOAD_TYPE_ANON_REQ, 33}, {PAYLOAD_TYPE_GRP_TXT, 1}, {PAYLOAD_TYPE_GRP_DATA, 1}};
  for (auto c : cases) {
    uint8_t t = c.type;
    for (int extra : {1, 7, 15}) {
      mesh::Packet p = make(t, c.prefix + 2 + 32 + extra);
      EXPECT_FALSE(PacketFilter::isCipherAligned(&p)) << "type=" << (int)t << " extra=" << extra;
    }
  }
}

TEST(PacketFilter, EmptyCiphertextDropped) {
  mesh::Packet p = make(PAYLOAD_TYPE_GRP_TXT, 1 + 2);
  EXPECT_FALSE(PacketFilter::isCipherAligned(&p));
}

TEST(PacketFilter, OnlyPayloadVersion1Checked) {
  mesh::Packet p = make(PAYLOAD_TYPE_TXT_MSG, 5);   // misaligned under V1 rules
  EXPECT_FALSE(PacketFilter::isCipherAligned(&p));
  p.header |= (1 << PH_VER_SHIFT);                  // unknown layout: pass through
  EXPECT_TRUE(PacketFilter::isCipherAligned(&p));
}

TEST(PacketFilter, UnencryptedTypesPass) {
  for (uint8_t t : {PAYLOAD_TYPE_ACK, PAYLOAD_TYPE_ADVERT, PAYLOAD_TYPE_TRACE, PAYLOAD_TYPE_MULTIPART,
                    PAYLOAD_TYPE_CONTROL, PAYLOAD_TYPE_RAW_CUSTOM}) {
    mesh::Packet p = make(t, 7);
    EXPECT_TRUE(PacketFilter::isCipherAligned(&p)) << "type=" << (int)t;
  }
}

// Field log, 2026-11-28 11:36:05: GRP_TXT relayed by AA55, cipher_len=22.
TEST(PacketFilter, FieldLogFrameDropped) {
  mesh::Packet p = make(PAYLOAD_TYPE_GRP_TXT, 0);
  const char* hex = "5F58680DAB3CED4C6C95537B5DDEACD267AB61D9654E0376B5";   // payload after the 4-hop path
  p.payload_len = strlen(hex) / 2;
  for (int i = 0; i < p.payload_len; i++) sscanf(hex + 2 * i, "%2hhx", &p.payload[i]);
  EXPECT_FALSE(PacketFilter::isCipherAligned(&p));
}

TEST(PacketFilter, HeaderCRCFlag) {
  FakeRadio on{true, 0}, off{false, 0}, err{true, -20};
  EXPECT_TRUE(PacketFilter::headerHasCRC(&on));
  EXPECT_FALSE(PacketFilter::headerHasCRC(&off));
  EXPECT_FALSE(PacketFilter::headerHasCRC(&err));  // error wins even if crc was set
}

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
