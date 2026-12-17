#pragma once

#include <stdint.h>
#include <string.h>
#include <Packet.h>

/**
 * \brief  Sliding one-hour transmit airtime counter with soft / hard duty-cycle levels.
 *
 *  Fed with the node's cumulative TX airtime (Dispatcher::getTotalAirTime()). Keeps 60 one-minute
 *  buckets, so the reported duty cycle is the share of the last 60 minutes spent transmitting.
 *
 *  Levels (thresholds in percent, 0 = level disabled):
 *    LEVEL_OK    below 'soft'
 *    LEVEL_SOFT  >= soft            : defer low-value floods (caller decides what that means)
 *    LEVEL_HIGH  >= hard - 1        : forward only DM / ACK / PATH / RESPONSE
 *    LEVEL_HARD  >= hard            : forward nothing, until duty drops below hard - 0.5
 */
class DutyGuard {
public:
  enum Level { LEVEL_OK = 0, LEVEL_SOFT = 1, LEVEL_HIGH = 2, LEVEL_HARD = 3 };

private:
  static const int NUM_BUCKETS = 60;
  static const unsigned long BUCKET_MS = 60000UL;

  uint32_t _buckets[NUM_BUCKETS];   // TX milliseconds per minute
  uint8_t  _cur;
  unsigned long _bucket_start;
  unsigned long _last_total;
  bool _started;
  bool _hard_latched;

  uint32_t sum() const {
    uint32_t s = 0;
    for (int i = 0; i < NUM_BUCKETS; i++) s += _buckets[i];
    return s;
  }

public:
  DutyGuard() { reset(); }

  void reset() {
    memset(_buckets, 0, sizeof(_buckets));
    _cur = 0;
    _bucket_start = 0;
    _last_total = 0;
    _started = false;
    _hard_latched = false;
  }

  /**
   * \param now_ms     current millis()
   * \param total_tx_ms  cumulative transmit airtime since boot
   */
  void update(unsigned long now_ms, unsigned long total_tx_ms) {
    if (!_started) {
      _started = true;
      _bucket_start = now_ms;
      _last_total = total_tx_ms;
      return;
    }
    // advance buckets (cap at a full window, eg. after a long stall)
    int steps = 0;
    while ((unsigned long)(now_ms - _bucket_start) >= BUCKET_MS && steps < NUM_BUCKETS) {
      _bucket_start += BUCKET_MS;
      _cur = (_cur + 1) % NUM_BUCKETS;
      _buckets[_cur] = 0;
      steps++;
    }
    if (steps >= NUM_BUCKETS) _bucket_start = now_ms;

    unsigned long delta = total_tx_ms - _last_total;
    _last_total = total_tx_ms;
    _buckets[_cur] += delta;
  }

  /** \returns  duty cycle of the last 60 minutes, in tenths of a percent (eg. 71 = 7.1 %) */
  uint16_t getDutyPermille() const {
    // sum is ms within 3600000 ms; permille = sum / 3600
    return (uint16_t)(sum() / 3600UL);
  }

  /** \returns  TX milliseconds used in the last 60 minutes */
  uint32_t getTxMillis() const { return sum(); }

  /**
   * \brief  The forwarding policy for each level.
   *   SOFT: don't forward un-scoped REQ / ANON_REQ / ADVERT floods that have already travelled more than 8 hops
   *   HIGH: forward only DM-related traffic: TXT_MSG, ACK, PATH, RESPONSE, MULTIPART (multi-ACK)
   *   HARD: forward nothing
   */
  static bool allowsForward(Level level, const mesh::Packet* packet) {
    uint8_t type = packet->getPayloadType();
    switch (level) {
      case LEVEL_HARD:
        return false;
      case LEVEL_HIGH:
        return type == PAYLOAD_TYPE_TXT_MSG || type == PAYLOAD_TYPE_ACK || type == PAYLOAD_TYPE_PATH
            || type == PAYLOAD_TYPE_RESPONSE || type == PAYLOAD_TYPE_MULTIPART;
      case LEVEL_SOFT:
        return !(packet->getRouteType() == ROUTE_TYPE_FLOOD && packet->getPathHashCount() > 8
                 && (type == PAYLOAD_TYPE_REQ || type == PAYLOAD_TYPE_ANON_REQ || type == PAYLOAD_TYPE_ADVERT));
      default:
        return true;
    }
  }

  /**
   * \param soft_pct  soft threshold in percent (0 = off)
   * \param hard_pct  hard threshold in percent (0 = off)
   */
  Level getLevel(uint8_t soft_pct, uint8_t hard_pct) {
    uint16_t d = getDutyPermille();   // tenths of percent
    if (hard_pct > 0) {
      uint16_t hard = (uint16_t)hard_pct * 10;
      if (_hard_latched) {
        if (d + 5 < hard) _hard_latched = false;      // release below hard - 0.5 %
      } else if (d >= hard) {
        _hard_latched = true;
      }
      if (_hard_latched) return LEVEL_HARD;
      if (hard_pct > 1 && d >= hard - 10) return LEVEL_HIGH;
    } else {
      _hard_latched = false;
    }
    if (soft_pct > 0 && d >= (uint16_t)soft_pct * 10) return LEVEL_SOFT;
    return LEVEL_OK;
  }
};
