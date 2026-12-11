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
 *  1. headerHasCRC(): drop a frame whose received header says "no CRC".
 *     MeshCore always transmits with CRC on, so no valid frame is lost.
 *  2. isCipherAligned(): drop an encrypted packet whose ciphertext is not a
 *     whole number of AES blocks. Catches damage done upstream, before the
 *     packet reached us (a wrong header length shifts the payload size).
 *     Encrypt-then-MAC always pads to 16 bytes.
 *
 * ponytail: check 2 cannot see a same-length bit flip from an upstream node;
 * only that node's check 1 (or a MAC we can verify) catches it.
 */
namespace PacketFilter {
  // RadioLib's getLoRaRxHeaderInfo() lives on each chip class, not on
  // PhysicalLayer, so each wrapper calls this with its concrete radio type.
  // Fail closed: a frame is accepted only when the driver reports success
  // (RADIOLIB_ERR_NONE == 0) and the header carries the CRC flag. MeshCore
  // always runs explicit headers, so RADIOLIB_ERR_WRONG_MODEM never fires.
  template <class R> bool headerHasCRC(R* radio) {
    bool crc = false;
    return radio->getLoRaRxHeaderInfo(nullptr, &crc) == 0 && crc;
  }

  // true for non-encrypted payload types and for block-aligned ciphertext.
  bool isCipherAligned(const mesh::Packet* pkt);
}

#endif // LUSOFW_PACKET_FILTER
