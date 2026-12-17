#pragma once

#include <stdint.h>
#include <string.h>
#include <Packet.h>

/**
 * \brief  B4a 'implicit hop ACK' (echo) for DIRECT packets.
 *
 *  After this node transmits a DIRECT packet that still has hops left in its path, the next hop is expected to
 *  re-transmit it. Hearing that re-transmission (same packet hash, shorter path) is an implicit ACK for the hop.
 *  If no echo is heard before the deadline, the packet is sent again, up to 'retries' times.
 *
 *  Compatible with unmodified firmware: a next hop that already got the packet drops the repeat as already seen.
 *  Concept as discussed publicly in meshcore-dev/MeshCore#2670.
 *
 *  This class keeps the pending copies; the caller does the radio work.
 */
class EchoTracker {
public:
  static const int MAX_ENTRIES = 4;

  struct Stats {
    uint32_t tracked, echoed, retried, failed;
  };

private:
  struct Entry {
    uint8_t hash[MAX_HASH_SIZE];
    mesh::Packet copy;       // as it was transmitted (our hash already removed from path)
    unsigned long deadline;
    uint8_t retries_left;
    bool active;
    bool retry_pending;     // a repeat has been handed to the send queue, not yet transmitted
  };
  Entry _entries[MAX_ENTRIES];
  uint8_t _next;
  Stats _stats;

  static bool passed(unsigned long now, unsigned long t) { return (long)(now - t) > 0; }

  int find(const uint8_t* hash) const {
    for (int i = 0; i < MAX_ENTRIES; i++) {
      if (_entries[i].active && memcmp(_entries[i].hash, hash, MAX_HASH_SIZE) == 0) return i;
    }
    return -1;
  }

public:
  EchoTracker() { clear(); }

  void clear() {
    for (int i = 0; i < MAX_ENTRIES; i++) {
      _entries[i].active = false;
      _entries[i].retry_pending = false;
    }
    _next = 0;
    memset(&_stats, 0, sizeof(_stats));
  }

  const Stats& getStats() const { return _stats; }

  /**
   * \returns  true if a transmitted packet is one whose next hop should echo it.
   *   DIRECT, at least one hop left (otherwise the receiver is the end node, which does not re-transmit),
   *   and not TRACE / CONTROL / RAW_CUSTOM (special handling or not forwarded).
   */
  static bool isTrackable(const mesh::Packet* pkt) {
    if (!pkt->isRouteDirect() || pkt->getPathHashCount() == 0) return false;
    uint8_t t = pkt->getPayloadType();
    return t != PAYLOAD_TYPE_TRACE && t != PAYLOAD_TYPE_CONTROL && t != PAYLOAD_TYPE_RAW_CUSTOM;
  }

  /**
   * \brief  How long to wait for the echo, from the end of our transmission.
   *   The next hop waits up to 5 * airtime * direct_tx_delay_factor, then transmits for about one airtime.
   *   A margin covers channel-busy (LBT) retries and processing.
   */
  static uint32_t echoTimeout(uint32_t airtime_ms, float direct_tx_delay_factor) {
    return (uint32_t)(airtime_ms * (1.0f + 5.0f * direct_tx_delay_factor)) + 400;
  }

  bool hasActive() const {
    for (int i = 0; i < MAX_ENTRIES; i++) if (_entries[i].active) return true;
    return false;
  }

  /**
   * \brief  A DIRECT packet was transmitted (first time, or a repeat).
   */
  void onSent(const mesh::Packet* pkt, unsigned long deadline, uint8_t retries) {
    uint8_t hash[MAX_HASH_SIZE];
    pkt->calculatePacketHash(hash);
    int i = find(hash);
    if (i >= 0) {            // a repeat of a tracked packet
      _entries[i].deadline = deadline;
      _entries[i].retry_pending = false;
      return;
    }
    if (retries == 0) return;

    for (i = 0; i < MAX_ENTRIES; i++) if (!_entries[i].active) break;
    if (i >= MAX_ENTRIES) {   // full: give up the oldest slot
      i = _next;
      _next = (_next + 1) % MAX_ENTRIES;
    }
    Entry& e = _entries[i];
    memcpy(e.hash, hash, MAX_HASH_SIZE);
    e.copy = *pkt;
    e.deadline = deadline;
    e.retries_left = retries;
    e.retry_pending = false;
    e.active = true;
    _stats.tracked++;
  }

  /**
   * \brief  Any DIRECT packet was heard. If it is the next hop forwarding one of ours, the hop is confirmed.
   * \param next_hop  OUT, the path hash of the confirmed next hop (path_hash_size bytes), may be NULL
   * \returns  true if this was an echo of a pending packet
   */
  bool onHeard(const mesh::Packet* pkt, uint8_t* next_hop = NULL, uint8_t* next_hop_len = NULL) {
    if (!pkt->isRouteDirect()) return false;
    uint8_t hash[MAX_HASH_SIZE];
    pkt->calculatePacketHash(hash);
    int i = find(hash);
    if (i < 0) return false;
    Entry& e = _entries[i];
    // must have travelled further than our copy (a node *before* us re-sending has a longer path)
    if (pkt->getPathHashCount() >= e.copy.getPathHashCount()) return false;

    if (next_hop && next_hop_len) {
      *next_hop_len = e.copy.getPathHashSize();
      memcpy(next_hop, e.copy.path, *next_hop_len);
    }
    e.active = false;
    _stats.echoed++;
    return true;
  }

  /**
   * \brief  Check for a pending packet whose echo is overdue.
   * \param  out  OUT, receives a copy of the packet to send again
   * \param  failed_hop  OUT, if no retries are left: the next hop that never echoed (path_hash_size bytes)
   * \returns  1 = 'out' should be sent again, -1 = given up (failed_hop set), 0 = nothing to do
   */
  int poll(unsigned long now, mesh::Packet* out, uint8_t* failed_hop = NULL, uint8_t* failed_hop_len = NULL) {
    for (int i = 0; i < MAX_ENTRIES; i++) {
      Entry& e = _entries[i];
      if (!e.active || !passed(now, e.deadline)) continue;
      if (e.retry_pending) {     // repeat was queued but never transmitted (eg. duty limit): give up quietly
        e.active = false;
        _stats.failed++;
        continue;
      }

      if (e.retries_left > 0) {
        e.retries_left--;
        e.retry_pending = true;
        e.deadline = now + 30000;   // safety: real deadline is set by onSent() after the repeat is transmitted
        *out = e.copy;
        _stats.retried++;
        return 1;
      }
      if (failed_hop && failed_hop_len) {
        *failed_hop_len = e.copy.getPathHashSize();
        memcpy(failed_hop, e.copy.path, *failed_hop_len);
      }
      e.active = false;
      _stats.failed++;
      return -1;
    }
    return 0;
  }

  /** \brief  stop tracking a packet, eg. the repeat could not be queued */
  void cancel(const mesh::Packet* pkt) {
    uint8_t hash[MAX_HASH_SIZE];
    pkt->calculatePacketHash(hash);
    int i = find(hash);
    if (i >= 0) _entries[i].active = false;
  }
};
