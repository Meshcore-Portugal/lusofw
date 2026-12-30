#pragma once

#if defined(LUSOFW_PACKET_FILTER)

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <Packet.h>

/*
 * Packet filter for lusofw (LUSOFW_PACKET_FILTER), in two halves.
 *
 * Receive side, on every frame (PacketFilter.h + PacketFilter.cpp):
 *
 * The LoRa explicit header is protected only by a 5-bit checksum, so about
 * 1 in 32 damaged headers passes. If the damage clears the header's
 * "CRC present" bit, SX126x/LR11x0/LR2021 skip the payload CRC and RadioLib
 * returns the corrupted payload as valid (only SX127x checks this case). A
 * repeater then forwards it with a fresh, valid CRC and every node downstream
 * accepts it. Two checks stop that:
 *
 *  1. Upstream's RadioLibWrapper::lastRxHadCRC() (always on since v1.19.0)
 *     drops a frame whose received header says "no CRC".
 *  2. isCipherAligned(): drop an encrypted packet whose ciphertext is not a
 *     whole number of AES blocks. Catches damage done upstream, before the
 *     packet reached us (a wrong header length shifts the payload size).
 *     Encrypt-then-MAC always pads to 16 bytes.
 *
 * ponytail: check 2 cannot see a same-length bit flip from an upstream node;
 * only that node's check 1 (or a MAC we can verify) catches it.
 *
 * Forwarding side, per payload type (PacketFilter::Policy), applied in
 * MyMesh::allowPacketForward() to each packet the repeater is about to repeat.
 * A rule has two independent sides:
 *
 *   flood   open, denied, or limited by a hop cap and/or a per-period quota
 *   direct  open or denied
 *
 * Packets addressed to this node never get here: Mesh processes them first and
 * does not repeat them. The CLI refuses to deny direct private messages and
 * their ACKs (directIsProtected()).
 *
 * The quota allows bursts: the first `soft` packets of a period go out at
 * once; packets between soft and hard go out only one per period/(hard-soft);
 * from hard on the type is not repeated until older packets leave the period.
 * The count is a sliding window (16 slots plus the partial current one), so
 * in ANY period of the configured length at most `hard` are repeated.
 *
 * Rules live in NodePrefs, together with the master switch (`set packet.filter
 * on|off`): while off, nothing is checked or counted. The counters are RAM-only
 * and reset on reboot. All time math is unsigned millis deltas, so wrap is safe.
 *
 * Statistics (PacketFilter::stats, RAM-only, shown by `get filter.stats`, reset
 * by `clear stats`): what each half dropped and why, plus the most recent
 * forwarding drop. The repeater also sends a summary as telemetry (channels
 * TELEM_CHANNEL_FILTER.., admin only).
 */

// Cayenne LPP channels of the filter summary in the node's telemetry reply
#define TELEM_CHANNEL_FILTER   64

namespace PacketFilter {

  // ---- statistics ----

  enum class Reason : uint8_t {
    NONE = 0,
    DENY,     // a `deny`, `deny flood` or `deny direct` rule
    HOPS,     // the per-type `hops` cap
    PACE,     // quota: burst spent, faster than period/(hard - soft)
    HARD,     // quota: the hard limit is reached
    HASH1,    // flood.max.hash1
    HASH2,    // flood.max.hash2
    HASH3,    // flood.max.hash3
    UNKNOWN,  // filter.unknown: the last hop is not a known neighbour
  };

  static const char* reasonName(Reason r) {
    switch (r) {
      case Reason::DENY:  return "deny";
      case Reason::HOPS:  return "hops";
      case Reason::PACE:  return "pace";
      case Reason::HARD:  return "hard";
      case Reason::HASH1: return "hash1";
      case Reason::HASH2: return "hash2";
      case Reason::HASH3: return "hash3";
      case Reason::UNKNOWN: return "unknown";
      default:            return "none";
    }
  }

  static const uint8_t NUM_TYPES = 16;   // one rule per PAYLOAD_TYPE (4 bits)

  static const char* typeName(uint8_t type) {
    static const char* const names[NUM_TYPES] = {
      "req", "resp", "txt", "ack", "advert", "grp_txt", "grp_data", "anon_req",
      "path", "trace", "multipart", "control", NULL, NULL, NULL, "raw",
    };
    return (type < NUM_TYPES) ? names[type] : NULL;
  }

  // Reads exactly `count` blank-separated numbers (0-65535) from a CLI argument. Anything
  // else (text, signs, missing or extra arguments) sets them all to -1 and returns false.
  static bool parseNumbers(const char* s, int* out, int count) {
    for (int i = 0; i < count; i++) out[i] = -1;
    long v[4];
    int n = 0;
    while (*s == ' ') s++;
    while (*s) {
      if (n == count || n == 4) return false;
      v[n] = 0;
      for (; *s && *s != ' '; s++) {
        if (*s < '0' || *s > '9') return false;
        v[n] = v[n] * 10 + (*s - '0');
        if (v[n] > 65535) return false;
      }
      n++;
      while (*s == ' ') s++;
    }
    if (n != count) return false;
    for (int i = 0; i < count; i++) out[i] = (int)v[i];
    return true;
  }

  // -1 if unknown
  static int typeFromName(const char* name) {
    for (uint8_t t = 0; t < NUM_TYPES; t++) {
      const char* n = typeName(t);
      if (n != NULL && strcmp(n, name) == 0) return t;
    }
    return -1;
  }


  // Direct private messages (and remote CLI) must always get through, with their ACKs:
  // without the ACK the sender sees a failure and sends again. `multipart` only carries ACKs.
  static bool directIsProtected(uint8_t type) {
    return type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_ACK || type == PAYLOAD_TYPE_MULTIPART;
  }

  // Mesh::onRecvPacket() relays these as direct packets only
  static bool isNeverFlooded(uint8_t type) {
    return type == PAYLOAD_TYPE_TRACE || type == PAYLOAD_TYPE_MULTIPART || type == PAYLOAD_TYPE_CONTROL
        || type == PAYLOAD_TYPE_RAW_CUSTOM;
  }

  struct Stats {
    uint32_t rx_nocrc = 0;       // frames whose LoRa header said "no CRC"
    uint32_t rx_misaligned = 0;  // encrypted packets whose ciphertext is not block-aligned
    uint32_t passed = 0;         // type-filter evaluations that let the packet through
    uint32_t deny = 0, hops = 0, pace = 0, hard = 0;   // type-filter drops, by rule
    uint32_t hash[3] = {};       // flood.max.hash1..3 drops
    uint32_t unk_passed = 0, unk_dropped = 0;   // filter.unknown decisions
    uint32_t type_passed[NUM_TYPES] = {};
    uint32_t type_dropped[NUM_TYPES] = {};
    // the most recent forwarding drop: what, why, how many hops, when (millis)
    bool has_last = false;
    uint8_t last_type = 0;
    Reason last_reason = Reason::NONE;
    uint8_t last_hops = 0;
    uint32_t last_at = 0;

    void reset() { *this = Stats(); }

    void notePass(uint8_t type) {
      passed++;
      type_passed[type]++;
    }

    void noteDrop(uint8_t type, Reason reason, uint8_t hops_, uint32_t now) {
      switch (reason) {
        case Reason::DENY:  deny++;  type_dropped[type]++; break;
        case Reason::HOPS:  hops++;  type_dropped[type]++; break;
        case Reason::PACE:  pace++;  type_dropped[type]++; break;
        case Reason::HARD:  hard++;  type_dropped[type]++; break;
        case Reason::HASH1: hash[0]++; break;
        case Reason::HASH2: hash[1]++; break;
        case Reason::HASH3: hash[2]++; break;
        case Reason::UNKNOWN: unk_dropped++; break;
        default: return;
      }
      has_last = true;
      last_type = type;
      last_reason = reason;
      last_hops = hops_;
      last_at = now;
    }

    // a flood dropped by flood.max.hash<its path hash size>
    void noteHashDrop(const mesh::Packet* pkt, uint32_t now) {
      uint8_t size = pkt->getPathHashSize();
      if (size < 1 || size > 3) return;
      noteDrop(pkt->getPayloadType(), (Reason)((int)Reason::HASH1 + size - 1), pkt->getPathHashCount(), now);
    }

    uint32_t dropped() const { return deny + hops + pace + hard; }   // type-filter drops
    uint32_t quota() const { return pace + hard; }
    uint32_t hashDropped() const { return hash[0] + hash[1] + hash[2]; }

    // one line for `get filter.stats`
    int format(char* out, size_t len, uint32_t now) const {
      int n = snprintf(out, len, "rx %lu/%lu pass %lu deny %lu hops %lu pace %lu hard %lu hash %lu/%lu/%lu last: ",
                       (unsigned long)rx_nocrc, (unsigned long)rx_misaligned, (unsigned long)passed,
                       (unsigned long)deny, (unsigned long)hops, (unsigned long)pace, (unsigned long)hard,
                       (unsigned long)hash[0], (unsigned long)hash[1], (unsigned long)hash[2]);
      if (n < 0 || (size_t)n >= len) return n;
      if (!has_last) return n + snprintf(&out[n], len - n, "none");
      const char* name = (last_type < NUM_TYPES) ? typeName(last_type) : NULL;
      return n + snprintf(&out[n], len - n, "%s %s hops=%u %lus ago", name ? name : "?",
                          reasonName(last_reason), last_hops, (unsigned long)((now - last_at) / 1000UL));
    }
  };

  // The single instance: filled from the radio wrappers, Mesh and the repeater.
  extern Stats stats;

  // ---- receive side ----

  // true for non-encrypted payload types and for block-aligned ciphertext.
  bool isCipherAligned(const mesh::Packet* pkt);

  // ---- forwarding side ----

  enum Deny : uint8_t {   // bits of Rule::deny
    DENY_NONE = 0,
    DENY_FLOOD = 1,
    DENY_DIRECT = 2,
    DENY_ALL = DENY_FLOOD | DENY_DIRECT,
  };

  static const uint8_t NO_HOP_CAP = 255;

  struct Rule {
    uint8_t deny = DENY_NONE;  // Deny bits, kept as uint8_t so ConfigSerializer can def() it
    uint8_t max_hops = NO_HOP_CAP;  // floods: forward only while getPathHashCount() < max_hops
    uint8_t soft = 0;  // floods per period repeated at once (the burst)
    uint8_t hard = 0;  // max floods per period; 0 = no quota
  };

  // ---- unknown neighbours (`set filter.unknown`) ----
  // The rule is a Rule that uses only deny, soft and hard.

  static bool isActive(const Rule& rule) { return rule.deny != DENY_NONE || rule.hard > 0; }

  // Parses "off", "deny" or "rate <soft> <hard>" ("rate 0 0" = off).
  // \returns  false on anything else, with `rule` unchanged
  static bool parseUnknown(const char* args, Rule& rule) {
    Rule r;
    if (strcmp(args, "deny") == 0) {
      r.deny = DENY_ALL;
    } else if (strncmp(args, "rate ", 5) == 0) {
      int limits[2];
      if (!parseNumbers(&args[5], limits, 2) || limits[0] > limits[1] || limits[1] > 255) return false;
      r.soft = limits[0];
      r.hard = limits[1];
    } else if (strcmp(args, "off") != 0) {
      return false;
    }
    rule = r;
    return true;
  }

  // The path hash (getPathHashSize() bytes) of the repeater that transmitted this flood to us.
  // NULL when the packet does not say: an empty path (heard from its sender), or a direct
  // packet, whose path lists only the hops ahead.
  static const uint8_t* lastHop(const mesh::Packet* pkt) {
    const uint8_t n = pkt->getPathHashCount();
    if (!pkt->isRouteFlood() || n == 0) return NULL;
    return &pkt->path[(n - 1) * pkt->getPathHashSize()];
  }

  class Window {
  public:
    static const int SLOTS = 17;  // current partial slot + 16 full ones
    static const uint16_t MIN_PERIOD_S = 10;
    static const uint16_t MAX_PERIOD_S = 3600;
    static const uint16_t DEFAULT_PERIOD_S = 60;

  private:
    uint8_t slot_count[SLOTS] = {};
    uint16_t count = 0;
    uint32_t slot_start = 0;
    uint32_t last_tx = 0;
    uint8_t cur = 0;
    bool paced = false;  // a packet was admitted since reset: last_tx is a valid pacing reference

  public:
    // zero-initialised on construction (an empty window at millis 0); reset() re-arms it at `now`
    void reset(uint32_t now) {
      memset(slot_count, 0, sizeof(slot_count));
      count = 0;
      slot_start = now;
      cur = 0;
      paced = false;
    }

    /**
     * \brief  Test a packet against the quota and record it when admitted.
     * \param  soft  burst size (0..hard)
     * \param  hard  max packets per period (> 0)
     * \param  period_s  period length in seconds
     * \returns  true if the packet may be repeated now
     */
    bool admit(uint8_t soft, uint8_t hard, uint16_t period_s, uint32_t now) {
      const uint32_t slot_ms = (period_s * 1000UL) / (SLOTS - 1);
      if (now - slot_start >= SLOTS * slot_ms) {   // idle longer than the period: all expired
        reset(now);
      } else {
        while (now - slot_start >= slot_ms) {
          slot_start += slot_ms;
          cur = (cur + 1) % SLOTS;
          count -= slot_count[cur];
          slot_count[cur] = 0;
        }
      }
      if (count >= hard) return false;
      if (count >= soft && hard > soft) {
        uint32_t spacing = (period_s * 1000UL) / (hard - soft);
        if (paced && now - last_tx < spacing) return false;   // burst spent: pace the rest
      }
      slot_count[cur]++;
      count++;
      last_tx = now;
      paced = true;
      return true;
    }

    // why admit() refused: true when the hard limit is reached, false when only pacing did
    bool full(uint8_t hard) const { return count >= hard; }
  };

  // The per-type policy. Rules and the switch come from NodePrefs; the counters are RAM-only.
  class Policy {
    Window _win[NUM_TYPES];
    Window _unknown;   // one quota shared by all unknown neighbours

    // the part of a rule that does not depend on the quota
    static Reason fixedDrop(const Rule& r, const mesh::Packet* pkt) {
      if (pkt->isRouteDirect()) return (r.deny & DENY_DIRECT) ? Reason::DENY : Reason::NONE;
      if (r.deny & DENY_FLOOD) return Reason::DENY;
      if (r.max_hops != NO_HOP_CAP && pkt->getPathHashCount() >= r.max_hops) return Reason::HOPS;
      return Reason::NONE;
    }

    Reason evaluate(const Rule* rules, uint8_t type, uint16_t period_s, const mesh::Packet* pkt, uint32_t now) {
      const Rule& r = rules[type];
      Reason drop = fixedDrop(r, pkt);
      if (drop != Reason::NONE || pkt->isRouteDirect() || r.hard == 0) return drop;
      Window& w = _win[type];
      if (w.admit(r.soft, r.hard, period_s, now)) return Reason::NONE;
      return w.full(r.hard) ? Reason::HARD : Reason::PACE;
    }

  public:
    /**
     * \brief  Decide whether a packet may be repeated by this node now, and count it.
     * \param  rules  one Rule per PAYLOAD_TYPE (16 entries, from NodePrefs)
     * \param  enabled  the master switch (`set packet.filter on|off`); while off nothing is counted
     * \param  period_s  quota period in seconds
     * \param  now  millis()
     */
    bool allow(const Rule* rules, bool enabled, uint16_t period_s, const mesh::Packet* pkt, uint32_t now) {
      if (!enabled) return true;
      uint8_t type = pkt->getPayloadType();   // 4 bits
      Reason drop = evaluate(rules, type, period_s, pkt, now);
      if (drop == Reason::NONE) {
        stats.notePass(type);
        return true;
      }
      stats.noteDrop(type, drop, pkt->getPathHashCount(), now);
      return false;
    }

    // Decide whether a flood whose last hop is not a known neighbour may be repeated, and count it.
    // A packet that `deny` or `hops` of its type drops anyway is left to allow(), so it uses no quota here.
    bool allowUnknown(const Rule& rule, const Rule* type_rules, uint16_t period_s, const mesh::Packet* pkt, uint32_t now) {
      if (!isActive(rule) || fixedDrop(type_rules[pkt->getPayloadType()], pkt) != Reason::NONE) return true;
      if (rule.deny == DENY_NONE && _unknown.admit(rule.soft, rule.hard, period_s, now)) {
        stats.unk_passed++;
        return true;
      }
      stats.noteDrop(pkt->getPayloadType(), Reason::UNKNOWN, pkt->getPathHashCount(), now);
      return false;
    }
  };
}

#endif // LUSOFW_PACKET_FILTER
