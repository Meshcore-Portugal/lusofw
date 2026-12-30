// PacketFilter (src/lusofw/PacketFilter.{h,cpp}) — host tests against the REAL
// sources: the RX checks (frames from a field log of damaged packets) and the
// per-type forwarding policy.
#include <gtest/gtest.h>

#include <cstring>

#include <Packet.h>
#include <helpers/RoutingPolicy.h>
#include <lusofw/AdvertProtection.h>
#include <lusofw/PacketFilter.h>

namespace {

mesh::Packet make(uint8_t type, int payload_len) {
  mesh::Packet p;
  p.header = ROUTE_TYPE_FLOOD | (type << PH_TYPE_SHIFT);
  p.payload_len = payload_len;
  memset(p.payload, 0xA5, sizeof(p.payload));
  return p;
}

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

  // ---- forwarding side: per-type policy (PacketFilter::Policy) ----
  // Host tests against the REAL header: per-type deny, hop cap, and the sliding
  // soft/hard quota that allows bursts.

const uint16_t MIN = 60;  // period, seconds

mesh::Packet makeHop(uint8_t type, uint8_t hops, uint8_t hash_size = 2, uint8_t route = ROUTE_TYPE_TRANSPORT_FLOOD) {
  mesh::Packet p;
  p.header = route | (type << PH_TYPE_SHIFT);
  p.setPathHashSizeAndCount(hash_size, hops);
  p.payload_len = 1;
  return p;
}

bool allows(PacketFilter::Policy& f, const PacketFilter::Rule* rules, uint32_t now, uint8_t type, uint8_t hops,
            uint8_t hash_size = 2, uint8_t route = ROUTE_TYPE_TRANSPORT_FLOOD) {
  auto pkt = makeHop(type, hops, hash_size, route);
  return f.allow(rules, true, MIN, &pkt, now);
}

struct Rules {
  PacketFilter::Rule r[16];
  PacketFilter::Rule& operator[](uint8_t t) { return r[t]; }
};

// flood.max.hash1..3: a cap on floods per path hash size (1-byte hashes are the
// collision-prone mode still sent by older nodes), independent of flood.max and of the type
bool hashCapped(uint8_t hops, uint8_t hash_size, const uint8_t max[3]) {
  auto pkt = makeHop(PAYLOAD_TYPE_GRP_TXT, hops, hash_size);
  return mesh::isHashSizeHopLimitExceeded(&pkt, max);
}

TEST(PacketFilterHashSize, EachHashSizeHasItsOwnCap) {
  const uint8_t max[3] = {3, 10, 5};   // hash1, hash2, hash3
  EXPECT_FALSE(hashCapped(2, 1, max));
  EXPECT_TRUE(hashCapped(3, 1, max));
  EXPECT_FALSE(hashCapped(9, 2, max));
  EXPECT_TRUE(hashCapped(10, 2, max));
  EXPECT_FALSE(hashCapped(4, 3, max));
  EXPECT_TRUE(hashCapped(5, 3, max));
}

TEST(PacketFilterHashSize, ZeroDropsThatHashSizeAtHopZero) {
  const uint8_t max[3] = {64, 0, 64};
  EXPECT_FALSE(hashCapped(0, 1, max));
  EXPECT_TRUE(hashCapped(0, 2, max));
  EXPECT_FALSE(hashCapped(0, 3, max));
}

// The "no cap" defaults are the most hops a path can hold for each hash size.
TEST(PacketFilterHashSize, MaxHopsPerHashSizeFillsThePath) {
  EXPECT_EQ(64, mesh::MAX_HOPS_PER_HASH_SIZE[0]);
  EXPECT_EQ(32, mesh::MAX_HOPS_PER_HASH_SIZE[1]);
  EXPECT_EQ(21, mesh::MAX_HOPS_PER_HASH_SIZE[2]);
  const uint8_t* max = mesh::MAX_HOPS_PER_HASH_SIZE;
  EXPECT_FALSE(hashCapped(31, 2, max));
  EXPECT_FALSE(hashCapped(20, 3, max));
}

TEST(PacketFilter, EveryTypeIsUnfilteredByDefault) {
  Rules rules;
  PacketFilter::Policy f;
  for (uint8_t t = 0; t < 16; t++) {
    auto pkt = makeHop(t, 7);
    EXPECT_TRUE(f.allow(rules.r, true, MIN, &pkt, 0)) << "type=" << (int)t;
  }
}

// `set packet.filter off`: the master switch. Rules are kept but neither applied nor counted,
// so switching it back on starts with the quota counters as they were.
TEST(PacketFilter, MasterSwitchOffDisablesEveryRule) {
  Rules rules;
  rules[PAYLOAD_TYPE_GRP_DATA] = {PacketFilter::DENY_ALL, PacketFilter::NO_HOP_CAP, 0, 0};
  rules[PAYLOAD_TYPE_TRACE] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 1, 1};
  PacketFilter::Policy f;
  auto denied = makeHop(PAYLOAD_TYPE_GRP_DATA, 7);
  auto quota = makeHop(PAYLOAD_TYPE_TRACE, 5);
  for (int i = 0; i < 10; i++) {
    EXPECT_TRUE(f.allow(rules.r, false, MIN, &denied, i));
    EXPECT_TRUE(f.allow(rules.r, false, MIN, &quota, i));   // not counted while off
  }
  EXPECT_FALSE(f.allow(rules.r, true, MIN, &denied, 100));  // deny applies again
  EXPECT_TRUE(f.allow(rules.r, true, MIN, &quota, 100));    // quota untouched: first one passes
  EXPECT_FALSE(f.allow(rules.r, true, MIN, &quota, 100));
}

TEST(PacketFilter, DenyDropsEveryHopCountAndRoute) {
  Rules rules;
  rules[PAYLOAD_TYPE_GRP_DATA].deny = PacketFilter::DENY_ALL;
  PacketFilter::Policy f;
  for (uint8_t hops : {0, 1, 5}) {
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, hops));
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, hops, 1, ROUTE_TYPE_DIRECT));
  }
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_PATH, 5));  // other types untouched
}

const uint8_t FLOODS[] = {ROUTE_TYPE_FLOOD, ROUTE_TYPE_TRANSPORT_FLOOD};
const uint8_t DIRECTS[] = {ROUTE_TYPE_DIRECT, ROUTE_TYPE_TRANSPORT_DIRECT};

TEST(PacketFilter, DenyFloodAndDenyDirectAreIndependent) {
  Rules rules;
  rules[PAYLOAD_TYPE_REQ].deny = PacketFilter::DENY_FLOOD;
  rules[PAYLOAD_TYPE_PATH].deny = PacketFilter::DENY_DIRECT;
  PacketFilter::Policy f;
  for (uint8_t route : FLOODS) {
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_REQ, 0, 1, route));
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_PATH, 0, 1, route));
  }
  for (uint8_t route : DIRECTS) {
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_REQ, 1, 1, route));
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_PATH, 1, 1, route));
  }
}

TEST(PacketFilter, HopsAndRateApplyToFloodsOnly) {
  Rules rules;
  rules[PAYLOAD_TYPE_GRP_DATA] = {PacketFilter::DENY_NONE, 2, 1, 1};
  rules[PAYLOAD_TYPE_GRP_TXT] = {PacketFilter::DENY_DIRECT, 2, 0, 0};   // both sides at once
  PacketFilter::Policy f;
  for (uint8_t route : DIRECTS) {
    for (int i = 0; i < 5; i++) EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 9, 1, route));
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_TXT, 1, 1, route));
  }
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 1));   // direct packets spent no quota
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 1));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 2));
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_TXT, 1));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_TXT, 2));
}

TEST(PacketFilter, HopCapForwardsBelowAndDropsAtCap) {
  Rules rules;
  rules[PAYLOAD_TYPE_TRACE] = {PacketFilter::DENY_NONE, 3, 0, 0};
  PacketFilter::Policy f;
  for (uint8_t hops = 0; hops < 3; hops++) {
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_TRACE, hops)) << "hops=" << (int)hops;
  }
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_TRACE, 3));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_TRACE, 12));
}

TEST(PacketFilter, HopCapZeroDeniesAndNoCapForwards) {
  Rules rules;
  rules[PAYLOAD_TYPE_ADVERT] = {PacketFilter::DENY_NONE, 0, 0, 0};
  rules[PAYLOAD_TYPE_ACK] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 0, 0};
  PacketFilter::Policy f;
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_ADVERT, 0));
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_ACK, 30));
}

// The hash-size cap itself lives in isFloodHopLimitExceeded() (test_routing_policy);
// here only the hop count matters, whatever the hash size.
TEST(PacketFilter, HopCapCountsOneBytePathsTheSameWay) {
  Rules rules;
  rules[PAYLOAD_TYPE_GRP_DATA] = {PacketFilter::DENY_NONE, 2, 0, 0};
  PacketFilter::Policy f;
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 1, 1));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 2, 1));
}

// A burst of `soft` at once, then one per period/(hard-soft): soft=5 hard=20 over
// 60 s gives 5 now, then one every 4 s.
TEST(PacketFilterWindow, BurstThenPaced) {
  PacketFilter::Window w;
  w.reset(0);
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 20, MIN, 0)) << "burst " << i;
  EXPECT_FALSE(w.admit(5, 20, MIN, 1));        // burst spent
  EXPECT_FALSE(w.admit(5, 20, MIN, 3999));
  EXPECT_TRUE(w.admit(5, 20, MIN, 4000));      // first paced slot
  EXPECT_FALSE(w.admit(5, 20, MIN, 7999));
  EXPECT_TRUE(w.admit(5, 20, MIN, 8000));
}

TEST(PacketFilterWindow, HardLimitThenSustainedPacedRate) {
  PacketFilter::Window w;
  w.reset(0);
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 20, MIN, 0));
  for (uint32_t t = 4000; t <= 56000; t += 4000) EXPECT_TRUE(w.admit(5, 20, MIN, t)) << t;   // 19
  EXPECT_TRUE(w.admit(5, 20, MIN, 60000));     // 20th paced slot
  EXPECT_FALSE(w.admit(5, 20, MIN, 60001));    // hard limit: 20 in the window
  EXPECT_FALSE(w.admit(5, 20, MIN, 63749));    // the burst slot counts for 16 slots + partial: still 20
  EXPECT_FALSE(w.admit(5, 20, MIN, 63750));    // burst slot gone (count 15), but pacing says not yet
  EXPECT_TRUE(w.admit(5, 20, MIN, 64000));     // so a flood settles at (hard-soft)/period, not at hard
  EXPECT_TRUE(w.admit(5, 20, MIN, 68000));
}

// The point of soft: after a quiet spell the window drains and a burst is allowed again.
TEST(PacketFilterWindow, BurstReturnsAfterIdleLongerThanTheWindow) {
  PacketFilter::Window w;
  w.reset(0);
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 20, MIN, 0));
  EXPECT_TRUE(w.admit(5, 20, MIN, 4000));
  EXPECT_FALSE(w.admit(5, 20, MIN, 6000));
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 20, MIN, 70000)) << "new burst " << i;
  EXPECT_FALSE(w.admit(5, 20, MIN, 70000));
}

// Sliding window (16 slots + partial): under a sustained flood, no 60 s window
// ever carries more than `hard` admits, whichever ms it starts on.
TEST(PacketFilterWindow, SustainedFloodNeverExceedsHardInAnyPeriod) {
  const uint32_t period_ms = MIN * 1000;
  PacketFilter::Window w;
  w.reset(0);
  std::vector<uint32_t> tx;
  for (uint32_t now = 0; now < 4 * period_ms; now++) {
    if (w.admit(5, 20, MIN, now)) tx.push_back(now);
  }
  EXPECT_GE(tx.size(), 50u);    // still uses most of the allowance (80 would be 20 x 4)
  EXPECT_LE(tx.size(), 80u);
  for (size_t i = 0; i < tx.size(); i++) {
    size_t n = 0;
    for (size_t j = i; j < tx.size() && tx[j] < tx[i] + period_ms; j++) n++;
    EXPECT_LE(n, 20u) << "window starting at " << tx[i];
  }
}

TEST(PacketFilterWindow, SoftEqualsHardIsAPlainCap) {
  PacketFilter::Window w;
  w.reset(0);
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 5, MIN, i));
  EXPECT_FALSE(w.admit(5, 5, MIN, 1000));
  EXPECT_FALSE(w.admit(5, 5, MIN, 63749));     // the 5 (t=0..4) are counted for 16 slots + partial
  EXPECT_TRUE(w.admit(5, 5, MIN, 63750));      // ...and then the window is empty
  for (int i = 0; i < 4; i++) EXPECT_TRUE(w.admit(5, 5, MIN, 63750));
  EXPECT_FALSE(w.admit(5, 5, MIN, 63750));
}

TEST(PacketFilterWindow, ZeroSoftPacesEverything) {
  PacketFilter::Window w;
  w.reset(0);
  EXPECT_TRUE(w.admit(0, 3, MIN, 0));          // nothing to pace against yet
  EXPECT_FALSE(w.admit(0, 3, MIN, 19999));
  EXPECT_TRUE(w.admit(0, 3, MIN, 20000));
  EXPECT_TRUE(w.admit(0, 3, MIN, 40000));
  EXPECT_FALSE(w.admit(0, 3, MIN, 41000));
  EXPECT_FALSE(w.admit(0, 3, MIN, 60000));     // hard: all three are still inside 16 slots + partial
  EXPECT_TRUE(w.admit(0, 3, MIN, 63750));      // the first one expired; pacing satisfied
}

TEST(PacketFilterWindow, IdleLongerThanPeriodClearsAll) {
  PacketFilter::Window w;
  w.reset(0);
  EXPECT_TRUE(w.admit(1, 1, MIN, 0));
  EXPECT_FALSE(w.admit(1, 1, MIN, 1000));
  EXPECT_FALSE(w.admit(1, 1, MIN, 60000));     // 16 slots: the partial slot still counts
  EXPECT_TRUE(w.admit(1, 1, MIN, 5 * 60 * 1000));
}

TEST(PacketFilterWindow, ShortPeriodUsesItsOwnSpacing) {
  PacketFilter::Window w;
  w.reset(0);
  EXPECT_TRUE(w.admit(0, 10, 10, 0));          // period 10 s: spacing = 1000 ms
  EXPECT_FALSE(w.admit(0, 10, 10, 999));
  EXPECT_TRUE(w.admit(0, 10, 10, 1000));
  EXPECT_FALSE(w.admit(0, 10, 10, 1999));
  EXPECT_TRUE(w.admit(0, 10, 10, 2000));
}

TEST(PacketFilterWindow, MillisWrap) {
  uint32_t t0 = 0xFFFFFFFFu - 10 * 1000;      // 10 s before wrap
  PacketFilter::Window w;
  w.reset(t0);
  for (int i = 0; i < 5; i++) EXPECT_TRUE(w.admit(5, 20, MIN, t0 + i));
  EXPECT_FALSE(w.admit(5, 20, MIN, t0 + 4000));   // 3996 ms after the last burst packet
  EXPECT_TRUE(w.admit(5, 20, MIN, t0 + 20000));   // wraps past 0
  EXPECT_FALSE(w.admit(5, 20, MIN, t0 + 21000));
}

TEST(PacketFilter, QuotaIsPerType) {
  Rules rules;
  rules[PAYLOAD_TYPE_ANON_REQ] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 2, 2};
  rules[PAYLOAD_TYPE_GRP_DATA] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 2, 2};
  PacketFilter::Policy f;
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_ANON_REQ, 0));
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_ANON_REQ, 0));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_ANON_REQ, 0));
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 0));    // separate counter
  for (int i = 0; i < 100; i++) {
    EXPECT_TRUE(allows(f, rules.r, i, PAYLOAD_TYPE_TXT_MSG, 0));  // no rule: no quota
  }
}

TEST(PacketFilter, HopCapAndQuotaCombine) {
  Rules rules;
  rules[PAYLOAD_TYPE_MULTIPART] = {PacketFilter::DENY_NONE, 2, 1, 1};
  PacketFilter::Policy f;
  EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_MULTIPART, 1));
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_MULTIPART, 1));  // quota spent
  EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_MULTIPART, 2));  // too far: not counted
  EXPECT_FALSE(allows(f, rules.r, 60000, PAYLOAD_TYPE_MULTIPART, 1)); // slot still counted
  EXPECT_TRUE(allows(f, rules.r, 63750, PAYLOAD_TYPE_MULTIPART, 1));
}

TEST(PacketFilter, TypeNames) {
  EXPECT_STREQ("grp_txt", PacketFilter::typeName(PAYLOAD_TYPE_GRP_TXT));
  EXPECT_STREQ("raw", PacketFilter::typeName(PAYLOAD_TYPE_RAW_CUSTOM));
  EXPECT_EQ(PAYLOAD_TYPE_ADVERT, PacketFilter::typeFromName("advert"));
  EXPECT_EQ(PAYLOAD_TYPE_REQ, PacketFilter::typeFromName("req"));
  EXPECT_EQ(-1, PacketFilter::typeFromName("nope"));
  EXPECT_EQ(-1, PacketFilter::typeFromName(""));
  EXPECT_EQ(NULL, PacketFilter::typeName(12));   // undefined types have no name
  for (uint8_t t = 0; t < 16; t++) {
    const char* n = PacketFilter::typeName(t);
    if (n != NULL) EXPECT_EQ((int)t, PacketFilter::typeFromName(n));
  }
}
  // ---- statistics: what each half dropped and why ----

  PacketFilter::Stats& st = PacketFilter::stats;

  void hashDrop(uint8_t hops, uint8_t hash_size, uint32_t now) {
    auto pkt = makeHop(PAYLOAD_TYPE_ADVERT, hops, hash_size);
    PacketFilter::stats.noteHashDrop(&pkt, now);
  }

  TEST(PacketFilterStats, RuleDropsAreCountedByReasonAndType) {
    PacketFilter::stats.reset();
    Rules rules;
    rules[PAYLOAD_TYPE_GRP_DATA] = {PacketFilter::DENY_ALL, PacketFilter::NO_HOP_CAP, 0, 0};
    rules[PAYLOAD_TYPE_TRACE] = {PacketFilter::DENY_NONE, 2, 0, 0};
    PacketFilter::Policy f;
    EXPECT_FALSE(allows(f, rules.r, 1000, PAYLOAD_TYPE_GRP_DATA, 3));
    EXPECT_FALSE(allows(f, rules.r, 2000, PAYLOAD_TYPE_TRACE, 5));
    EXPECT_EQ(1u, st.deny);
    EXPECT_EQ(1u, st.hops);
    EXPECT_EQ(2u, st.dropped());
    EXPECT_EQ(1u, st.type_dropped[PAYLOAD_TYPE_GRP_DATA]);
    EXPECT_EQ(1u, st.type_dropped[PAYLOAD_TYPE_TRACE]);
    EXPECT_EQ(0u, st.passed);
    EXPECT_TRUE(st.has_last);
    EXPECT_EQ(PAYLOAD_TYPE_TRACE, st.last_type);
    EXPECT_EQ(PacketFilter::Reason::HOPS, st.last_reason);
    EXPECT_EQ(5, st.last_hops);
    EXPECT_EQ(2000u, st.last_at);
  }

  TEST(PacketFilterStats, PassesAreCountedPerType) {
    PacketFilter::stats.reset();
    Rules rules;
    rules[PAYLOAD_TYPE_TRACE] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 0, 0};  // on, nothing to enforce
    PacketFilter::Policy f;
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_TRACE, 4));          // ruled
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_GRP_DATA, 4));       // off: still a pass
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_TXT_MSG, 4));   // no rule: passes
    auto off_switch = makeHop(PAYLOAD_TYPE_GRP_DATA, 4);
    EXPECT_TRUE(f.allow(rules.r, false, MIN, &off_switch, 0));  // switch off: not counted
    EXPECT_EQ(3u, st.passed);
    EXPECT_EQ(1u, st.type_passed[PAYLOAD_TYPE_TRACE]);
    EXPECT_EQ(1u, st.type_passed[PAYLOAD_TYPE_GRP_DATA]);
    EXPECT_EQ(1u, st.type_passed[PAYLOAD_TYPE_TXT_MSG]);
    EXPECT_FALSE(st.has_last);
  }

  // the tuning signal: pace >> hard means `soft` is too small for the traffic pattern
  TEST(PacketFilterStats, QuotaDropsTellPaceFromHard) {
    PacketFilter::stats.reset();
    Rules rules;
    rules[PAYLOAD_TYPE_ANON_REQ] = {PacketFilter::DENY_NONE, PacketFilter::NO_HOP_CAP, 1, 2};
    PacketFilter::Policy f;
    EXPECT_TRUE(allows(f, rules.r, 0, PAYLOAD_TYPE_ANON_REQ, 0));     // burst
    EXPECT_FALSE(allows(f, rules.r, 0, PAYLOAD_TYPE_ANON_REQ, 0));    // too soon
    EXPECT_FALSE(allows(f, rules.r, 30000, PAYLOAD_TYPE_ANON_REQ, 0)); // still before one spacing (60 s)
    EXPECT_TRUE(allows(f, rules.r, 60000, PAYLOAD_TYPE_ANON_REQ, 0)); // one spacing later
    EXPECT_FALSE(allows(f, rules.r, 60000, PAYLOAD_TYPE_ANON_REQ, 0)); // now full
    EXPECT_EQ(2u, st.passed);
    EXPECT_EQ(2u, st.pace);
    EXPECT_EQ(1u, st.hard);
    EXPECT_EQ(3u, st.quota());
    EXPECT_EQ(3u, st.dropped());
    EXPECT_EQ(PacketFilter::Reason::HARD, st.last_reason);
  }

  TEST(PacketFilterStats, HashDropsAreCountedByHashSize) {
    PacketFilter::stats.reset();
    hashDrop(0, 1, 10);
    hashDrop(16, 2, 20);
    auto three = makeHop(PAYLOAD_TYPE_GRP_DATA, 16, 3);
    st.noteHashDrop(&three, 30);
    EXPECT_EQ(1u, st.hash[0]);
    EXPECT_EQ(1u, st.hash[1]);
    EXPECT_EQ(1u, st.hash[2]);
    EXPECT_EQ(3u, st.hashDropped());
    EXPECT_EQ(0u, st.dropped());          // the hash caps are not the type filter
    EXPECT_EQ(0u, st.type_dropped[PAYLOAD_TYPE_ADVERT]);
    EXPECT_EQ(PacketFilter::Reason::HASH3, st.last_reason);
    EXPECT_EQ(16, st.last_hops);
  }

  TEST(PacketFilterStats, RxCounters) {
    PacketFilter::stats.reset();
    auto bad = make(PAYLOAD_TYPE_GRP_TXT, 1 + 2 + 5);   // misaligned ciphertext
    auto good = make(PAYLOAD_TYPE_GRP_TXT, 1 + 2 + 32);
    EXPECT_FALSE(PacketFilter::isCipherAligned(&bad));
    EXPECT_TRUE(PacketFilter::isCipherAligned(&good));
    EXPECT_EQ(1u, st.rx_misaligned);
  }

  TEST(PacketFilterStats, ResetClearsEverything) {
    PacketFilter::stats.reset();
    st.noteDrop(PAYLOAD_TYPE_PATH, PacketFilter::Reason::DENY, 2, 5000);
    st.notePass(PAYLOAD_TYPE_PATH);
    st.rx_nocrc = 7;
    PacketFilter::stats.reset();
    EXPECT_EQ(0u, st.passed);
    EXPECT_EQ(0u, st.dropped());
    EXPECT_EQ(0u, st.hashDropped());
    EXPECT_EQ(0u, st.rx_nocrc);
    EXPECT_EQ(0u, st.type_dropped[PAYLOAD_TYPE_PATH]);
    EXPECT_FALSE(st.has_last);
  }

  TEST(PacketFilterStats, FormatLine) {
    PacketFilter::stats.reset();
    char line[176];
    st.format(line, sizeof(line), 0);
    EXPECT_STREQ("rx 0/0 pass 0 deny 0 hops 0 pace 0 hard 0 hash 0/0/0 last: none", line);
    st.notePass(PAYLOAD_TYPE_PATH);
    st.noteDrop(PAYLOAD_TYPE_GRP_DATA, PacketFilter::Reason::HARD, 4, 9000);
    hashDrop(0, 1, 9500);
    st.rx_nocrc = 3; st.rx_misaligned = 1;
    st.format(line, sizeof(line), 14000);
    EXPECT_STREQ("rx 3/1 pass 1 deny 0 hops 0 pace 0 hard 1 hash 1/0/0 last: advert hash1 hops=0 4s ago", line);
    EXPECT_LT((int)strlen(line), 158);   // fits the CLI reply
  }

  TEST(PacketFilterStats, ReasonNames) {
    EXPECT_STREQ("deny", PacketFilter::reasonName(PacketFilter::Reason::DENY));
    EXPECT_STREQ("pace", PacketFilter::reasonName(PacketFilter::Reason::PACE));
    EXPECT_STREQ("hash3", PacketFilter::reasonName(PacketFilter::Reason::HASH3));
    EXPECT_STREQ("none", PacketFilter::reasonName(PacketFilter::Reason::NONE));
  }

  TEST(PacketFilterUnknown, LastHopReadsTheLastEntryForEachHashSize) {
    for (uint8_t size = 1; size <= 3; size++) {
      auto p = makeHop(PAYLOAD_TYPE_GRP_TXT, 3, size);
      EXPECT_EQ(PacketFilter::lastHop(&p), &p.path[2 * size]);
    }
  }

  TEST(PacketFilterUnknown, NoLastHopForEmptyPathOrDirect) {
    auto empty = makeHop(PAYLOAD_TYPE_GRP_TXT, 0);
    auto direct = makeHop(PAYLOAD_TYPE_TXT_MSG, 3, 2, ROUTE_TYPE_DIRECT);
    EXPECT_EQ(PacketFilter::lastHop(&empty), nullptr);
    EXPECT_EQ(PacketFilter::lastHop(&direct), nullptr);
  }

  TEST(PacketFilterUnknown, ParseKeepsTheRuleOnError) {
    PacketFilter::Rule r;
    EXPECT_TRUE(PacketFilter::parseUnknown("rate 5 20", r));
    for (const char* bad : {"", "rate", "rate 5", "rate 20 5", "rate 5 256", "rate 5 20 1", "denyx"}) {
      EXPECT_FALSE(PacketFilter::parseUnknown(bad, r)) << bad;
      EXPECT_EQ(r.soft, 5);
      EXPECT_EQ(r.hard, 20);
      EXPECT_EQ(r.deny, PacketFilter::DENY_NONE);
    }
    EXPECT_TRUE(PacketFilter::parseUnknown("deny", r));
    EXPECT_EQ(r.deny, PacketFilter::DENY_ALL); EXPECT_EQ(r.hard, 0);
    EXPECT_TRUE(PacketFilter::parseUnknown("rate 0 0", r));
    EXPECT_FALSE(PacketFilter::isActive(r));
  }

  TEST(PacketFilterUnknown, DenyAndSharedQuotaAreCounted) {
    PacketFilter::stats.reset();
    PacketFilter::Policy f;
    PacketFilter::Rule r;
    Rules open;
    auto grp = makeHop(PAYLOAD_TYPE_GRP_TXT, 2), adv = makeHop(PAYLOAD_TYPE_ADVERT, 2);
    EXPECT_TRUE(f.allowUnknown(r, open.r, MIN, &grp, 1000));   // off: not counted
    PacketFilter::parseUnknown("rate 1 1", r);
    EXPECT_TRUE(f.allowUnknown(r, open.r, MIN, &grp, 1000));
    EXPECT_FALSE(f.allowUnknown(r, open.r, MIN, &adv, 2000));  // one quota for all types
    PacketFilter::parseUnknown("deny", r);
    EXPECT_FALSE(f.allowUnknown(r, open.r, MIN, &grp, 200000));
    EXPECT_EQ(PacketFilter::stats.unk_passed, 1u);
    EXPECT_EQ(PacketFilter::stats.unk_dropped, 2u);
    EXPECT_EQ(PacketFilter::stats.dropped(), 0u);      // type counters unchanged
    EXPECT_EQ(PacketFilter::stats.last_reason, PacketFilter::Reason::UNKNOWN);
  }

  // A packet its type rule drops anyway must not use up the unknown-neighbour quota.
  TEST(PacketFilterUnknown, TypeDenyAndHopCapDoNotSpendTheQuota) {
    PacketFilter::stats.reset();
    PacketFilter::Policy f;
    Rules types;
    types[PAYLOAD_TYPE_GRP_DATA].deny = PacketFilter::DENY_FLOOD;
    types[PAYLOAD_TYPE_ADVERT].max_hops = 2;
    PacketFilter::Rule r;
    PacketFilter::parseUnknown("rate 1 1", r);
    auto data = makeHop(PAYLOAD_TYPE_GRP_DATA, 1), adv = makeHop(PAYLOAD_TYPE_ADVERT, 2);
    auto txt = makeHop(PAYLOAD_TYPE_TXT_MSG, 1);
    EXPECT_TRUE(f.allowUnknown(r, types.r, MIN, &data, 1000));   // left to the type rule
    EXPECT_TRUE(f.allowUnknown(r, types.r, MIN, &adv, 1000));
    EXPECT_EQ(PacketFilter::stats.unk_passed, 0u);
    EXPECT_TRUE(f.allowUnknown(r, types.r, MIN, &txt, 1000));
    EXPECT_FALSE(f.allowUnknown(r, types.r, MIN, &txt, 1001));
  }

  TEST(AdvertProtection, ForgetReopensTheWindow) {
    mesh::Identity id;
    memset(id.pub_key, 0x5A, PUB_KEY_SIZE);
    EXPECT_TRUE(AdvertProtection::allowRepeaterAdvertRepeat(id, 1000));
    EXPECT_FALSE(AdvertProtection::allowRepeaterAdvertRepeat(id, 1001));
    AdvertProtection::forget(id.pub_key);
    EXPECT_TRUE(AdvertProtection::allowRepeaterAdvertRepeat(id, 1002));
  }

  TEST(PacketFilterCli, ParseNumbersIsStrict) {
    int v[2];
    EXPECT_TRUE(PacketFilter::parseNumbers("5 20", v, 2));
    EXPECT_EQ(5, v[0]); EXPECT_EQ(20, v[1]);
    EXPECT_TRUE(PacketFilter::parseNumbers(" 0   255  ", v, 2));
    EXPECT_EQ(0, v[0]); EXPECT_EQ(255, v[1]);
    EXPECT_TRUE(PacketFilter::parseNumbers("3600", v, 1));
    EXPECT_EQ(3600, v[0]);
    for (const char* bad : {"", " ", "abc", "5", "5 ", "5 abc", "5 20x", "5x 20", "-1 5", "5 -1", "5 20 30",
                            "5 4294967301"}) {
      EXPECT_FALSE(PacketFilter::parseNumbers(bad, v, 2)) << bad;
      EXPECT_EQ(-1, v[0]) << bad;   // callers reject on the range check alone
      EXPECT_EQ(-1, v[1]) << bad;
    }
  }
}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
