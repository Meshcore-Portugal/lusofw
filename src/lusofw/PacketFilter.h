#pragma once

#if defined(LUSOFW_PACKET_FILTER)

#include <Packet.h>

/*
 * Receive-side packet filter for lusofw (LUSOFW_PACKET_FILTER).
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
 */
namespace PacketFilter {
  // true for non-encrypted payload types and for block-aligned ciphertext.
  bool isCipherAligned(const mesh::Packet* pkt);
}

#endif // LUSOFW_PACKET_FILTER
