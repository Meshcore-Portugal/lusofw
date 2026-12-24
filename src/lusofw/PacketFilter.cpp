#if defined(LUSOFW_PACKET_FILTER)

#include "PacketFilter.h"

namespace PacketFilter {
  Stats stats;
}

bool PacketFilter::isCipherAligned(const mesh::Packet* pkt) {
  if (pkt->getPayloadVer() != PAYLOAD_VER_1) return true;   // only V1 layouts are known here
  int prefix;   // plaintext bytes before MAC + ciphertext (see Mesh::create*Datagram)
  switch (pkt->getPayloadType()) {
    case PAYLOAD_TYPE_REQ:
    case PAYLOAD_TYPE_RESPONSE:
    case PAYLOAD_TYPE_TXT_MSG:
    case PAYLOAD_TYPE_PATH:     prefix = 2 * PATH_HASH_SIZE; break;            // dest + src hash
    case PAYLOAD_TYPE_ANON_REQ: prefix = PATH_HASH_SIZE + PUB_KEY_SIZE; break; // dest hash + sender key
    case PAYLOAD_TYPE_GRP_TXT:
    case PAYLOAD_TYPE_GRP_DATA: prefix = PATH_HASH_SIZE; break;                // channel hash
    default: return true;
  }
  int enc_len = (int)pkt->payload_len - prefix - CIPHER_MAC_SIZE;
  bool ok = enc_len > 0 && enc_len % CIPHER_BLOCK_SIZE == 0;
  if (!ok) stats.rx_misaligned++;
  return ok;
}

#endif // LUSOFW_PACKET_FILTER
