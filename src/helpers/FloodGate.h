#pragma once

#include <stdint.h>
#include <string.h>
#include <MeshCore.h>

/**
 * \brief  B2 'weak-link gate' bookkeeping.
 *
 *  A repeater that received a flood only weakly (SNR below a threshold) holds its retransmission back for a few
 *  extra airtimes. If, while waiting, it hears the same flood re-broadcast by another node with a good SNR, the
 *  area is evidently covered, and the held retransmission is cancelled.
 *
 *  This class only keeps the list of held packet hashes; the caller owns the outbound queue.
 */
class FloodGate {
public:
  static const int MAX_ENTRIES = 8;

private:
  struct Entry {
    uint8_t hash[MAX_HASH_SIZE];
    unsigned long expiry;
    bool active;
  };
  Entry _entries[MAX_ENTRIES];
  uint8_t _next;

  static bool expired(unsigned long now, unsigned long expiry) {
    return (long)(now - expiry) > 0;
  }

public:
  FloodGate() { clear(); }

  void clear() {
    memset(_entries, 0, sizeof(_entries));
    _next = 0;
  }

  /**
   * \returns  true if the gate should hold this flood back, given its receive SNR.
   */
  static bool isWeak(float snr, bool enabled, int8_t threshold_db) {
    return enabled && snr < (float)threshold_db;
  }

  /**
   * \returns  the extra hold time, in ms, for a packet of the given airtime.
   */
  static uint32_t holdMillis(uint32_t airtime_ms, uint8_t wait_airtimes) {
    return airtime_ms * (uint32_t)wait_airtimes;
  }

  /** \brief  remember a held packet. Oldest entry is overwritten when full. */
  void add(const uint8_t* hash, unsigned long expiry) {
    // re-use an expired slot if possible
    int slot = -1;
    for (int i = 0; i < MAX_ENTRIES; i++) {
      if (!_entries[i].active) { slot = i; break; }
    }
    if (slot < 0) {
      slot = _next;
      _next = (_next + 1) % MAX_ENTRIES;
    }
    memcpy(_entries[slot].hash, hash, MAX_HASH_SIZE);
    _entries[slot].expiry = expiry;
    _entries[slot].active = true;
  }

  /** \returns  true if anything is currently held (lets the caller skip hashing) */
  bool hasActive(unsigned long now) {
    bool any = false;
    for (int i = 0; i < MAX_ENTRIES; i++) {
      if (_entries[i].active) {
        if (expired(now, _entries[i].expiry)) {
          _entries[i].active = false;
        } else {
          any = true;
        }
      }
    }
    return any;
  }

  /**
   * \brief  A copy of a flood was heard. If it matches a held packet, the entry is consumed.
   * \returns  true if the caller should now cancel its queued retransmission of this packet.
   */
  bool onCopyHeard(const uint8_t* hash, float snr, int8_t heard_threshold_db, unsigned long now) {
    if (snr < (float)heard_threshold_db) return false;
    for (int i = 0; i < MAX_ENTRIES; i++) {
      if (_entries[i].active && !expired(now, _entries[i].expiry)
          && memcmp(_entries[i].hash, hash, MAX_HASH_SIZE) == 0) {
        _entries[i].active = false;
        return true;
      }
    }
    return false;
  }

  /** \brief  forget a held packet (eg. it was transmitted) */
  void remove(const uint8_t* hash) {
    for (int i = 0; i < MAX_ENTRIES; i++) {
      if (_entries[i].active && memcmp(_entries[i].hash, hash, MAX_HASH_SIZE) == 0) {
        _entries[i].active = false;
      }
    }
  }
};
