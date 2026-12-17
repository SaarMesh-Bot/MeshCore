#pragma once

#include <stdint.h>
#include <string.h>
#include <Packet.h>

namespace mesh {

/**
 * \brief  Reverse an encoded path (hash entries keep their size; the size bits of path_len are kept).
 *   The path a flood took from A to B, reversed, is a candidate DIRECT route from B to A.
 * \returns  the encoded path_len for 'dest'
 */
inline uint8_t reversePath(uint8_t* dest, const uint8_t* src, uint8_t path_len) {
  uint8_t sz = (path_len >> 6) + 1;
  uint8_t n = path_len & 63;
  for (uint8_t i = 0; i < n; i++) {
    memcpy(&dest[i * sz], &src[(n - 1 - i) * sz], sz);
  }
  return path_len;
}

/**
 * \brief  Remembers the last few received direct messages (sender + sender timestamp), so a repeat of the same
 *   message can be recognised. A repeat means the sender never got our ACK, ie. our way back to it is broken.
 */
class RecentMsgCache {
public:
  static const int NUM_SLOTS = 8;

private:
  struct Slot {
    uint8_t key_prefix[4];
    uint32_t timestamp;
    bool used;
  };
  Slot _slots[NUM_SLOTS];
  uint8_t _next;

public:
  RecentMsgCache() { clear(); }

  void clear() { memset(_slots, 0, sizeof(_slots)); _next = 0; }

  /**
   * \returns  true if this (sender, timestamp) was seen before; otherwise remembers it and returns false
   */
  bool checkAndAdd(const uint8_t* sender_pub_key, uint32_t sender_timestamp) {
    for (int i = 0; i < NUM_SLOTS; i++) {
      if (_slots[i].used && _slots[i].timestamp == sender_timestamp
          && memcmp(_slots[i].key_prefix, sender_pub_key, 4) == 0) {
        return true;
      }
    }
    Slot& s = _slots[_next];
    memcpy(s.key_prefix, sender_pub_key, 4);
    s.timestamp = sender_timestamp;
    s.used = true;
    _next = (_next + 1) % NUM_SLOTS;
    return false;
  }
};

}
