#pragma once

#include <stdint.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

/**
 * \brief  B1 link quality per neighbour and direction, from traffic the node hears anyway (no new packets).
 *
 *   in  (neighbour -> me): EWMA of the SNR of floods whose last hop was the neighbour, and the time last heard.
 *   out (me -> neighbour): EWMA of the echo ratio, ie. how often the neighbour was heard forwarding a DIRECT
 *                          packet we sent it (from B4a EchoTracker). Needs 'direct.echo' to be on.
 *   bidirectional: both directions have data from the last hour.
 *
 *   cost = 1 / (prr_in * prr_out), prr_in from SNR margin over the SF8 demodulation floor (-10 dB).
 *
 *  Neighbours are identified by their path hash (1..3 bytes, as seen in packets), so two neighbours whose
 *  hashes share the stored prefix can collide; the table is a diagnostic and a soft input, never authoritative.
 */
class LinkTable {
public:
  static const int MAX_LINKS = 16;
  static const unsigned long WINDOW_MS = 3600000UL;   // 1 hour

  struct Link {
    uint8_t hash[3];
    uint8_t hash_len;
    bool used;
    float snr_in;              // EWMA, dB
    uint16_t n_in;             // packets heard (saturating)
    unsigned long last_in;     // millis
    float echo_out;            // EWMA of echo success, 0..1
    uint16_t n_out;            // echo attempts (saturating)
    unsigned long last_out;    // millis
  };

private:
  Link _links[MAX_LINKS];
  float _alpha;

  static bool within(unsigned long now, unsigned long t, unsigned long window) {
    return t != 0 && (unsigned long)(now - t) < window;
  }

  int find(const uint8_t* hash, uint8_t len) const {
    if (len == 0) return -1;
    if (len > 3) len = 3;
    for (int i = 0; i < MAX_LINKS; i++) {
      const Link& l = _links[i];
      if (!l.used) continue;
      uint8_t n = l.hash_len < len ? l.hash_len : len;
      if (memcmp(l.hash, hash, n) == 0) return i;
    }
    return -1;
  }

  int findOrAdd(const uint8_t* hash, uint8_t len, unsigned long now) {
    int i = find(hash, len);
    if (i >= 0) {
      if (len > _links[i].hash_len && len <= 3) {   // learn a longer prefix
        memcpy(_links[i].hash, hash, len);
        _links[i].hash_len = len;
      }
      return i;
    }
    // free slot, else evict the least recently active
    int victim = 0;
    unsigned long oldest_age = 0;
    for (i = 0; i < MAX_LINKS; i++) {
      if (!_links[i].used) { victim = i; break; }
      unsigned long last = _links[i].last_in > _links[i].last_out ? _links[i].last_in : _links[i].last_out;
      unsigned long age = now - last;
      if (age >= oldest_age) { oldest_age = age; victim = i; }
    }
    Link& l = _links[victim];
    memset(&l, 0, sizeof(l));
    if (len > 3) len = 3;
    memcpy(l.hash, hash, len);
    l.hash_len = len;
    l.used = true;
    l.echo_out = -1.0f;    // unknown
    return victim;
  }

public:
  LinkTable(float alpha = 0.2f) : _alpha(alpha) { clear(); }

  void clear() { memset(_links, 0, sizeof(_links)); }

  /** \brief  a flood was received whose last hop is 'hash' */
  void onHeard(const uint8_t* hash, uint8_t len, float snr, unsigned long now) {
    if (now == 0) now = 1;   // 0 means 'never'
    Link& l = _links[findOrAdd(hash, len, now)];
    if (l.n_in == 0 || !within(now, l.last_in, WINDOW_MS)) {
      l.snr_in = snr;
    } else {
      l.snr_in += _alpha * (snr - l.snr_in);
    }
    if (l.n_in < 0xFFFF) l.n_in++;
    l.last_in = now;
  }

  /** \brief  outcome of a DIRECT packet sent to next hop 'hash' (from B4a) */
  void onEchoResult(const uint8_t* hash, uint8_t len, bool echoed, unsigned long now) {
    if (now == 0) now = 1;
    Link& l = _links[findOrAdd(hash, len, now)];
    float v = echoed ? 1.0f : 0.0f;
    if (l.echo_out < 0.0f || !within(now, l.last_out, WINDOW_MS)) {
      l.echo_out = v;
    } else {
      l.echo_out += _alpha * (v - l.echo_out);
    }
    if (l.n_out < 0xFFFF) l.n_out++;
    l.last_out = now;
  }

  static float prrFromSnr(float snr) {
    // logistic around the SF8 floor (-10 dB), ~2 dB slope; same shape as the Phase-2 simulator
    return 1.0f / (1.0f + expf(-(snr + 10.0f) / 2.0f));
  }

  const Link* get(const uint8_t* hash, uint8_t len) const {
    int i = find(hash, len);
    return i >= 0 ? &_links[i] : NULL;
  }

  bool isBidirectional(const Link* l, unsigned long now) const {
    return l && within(now, l->last_in, WINDOW_MS) && within(now, l->last_out, WINDOW_MS) && l->echo_out > 0.0f;
  }

  /** \returns  link cost, or a negative value if not enough data (no recent in, or no echo data) */
  float cost(const Link* l, unsigned long now) const {
    if (!l || !within(now, l->last_in, WINDOW_MS) || l->echo_out < 0.0f) return -1.0f;
    float p = prrFromSnr(l->snr_in) * (l->echo_out < 0.05f ? 0.05f : l->echo_out);
    return 1.0f / p;
  }

  /**
   * \returns  true if 'hash' is a recently confirmed bidirectional neighbour with in-SNR >= min_snr.
   *   Used by B2 (weak-link gate) to only stand down for neighbours known to be well connected.
   */
  bool isStrongBidirectional(const uint8_t* hash, uint8_t len, float min_snr, unsigned long now) const {
    const Link* l = get(hash, len);
    return isBidirectional(l, now) && l->snr_in >= min_snr && l->echo_out >= 0.5f;
  }

  int count() const {
    int n = 0;
    for (int i = 0; i < MAX_LINKS; i++) if (_links[i].used) n++;
    return n;
  }

  const Link* getByIdx(int i) const { return (i >= 0 && i < MAX_LINKS && _links[i].used) ? &_links[i] : NULL; }

  /**
   * \brief  compact text listing, one link per line: "hash snr n_in echo n_out flag cost"
   *   flag: B = bidirectional, I = in only, O = out only, - = stale
   * \returns  number of chars written (excl. null)
   */
  int format(char* buf, int max_len, unsigned long now) const {
    int len = 0;
    buf[0] = 0;
    for (int i = 0; i < MAX_LINKS; i++) {
      const Link& l = _links[i];
      if (!l.used) continue;
      char hex[7];
      for (int k = 0; k < l.hash_len; k++) sprintf(&hex[k * 2], "%02X", l.hash[k]);
      hex[l.hash_len * 2] = 0;
      bool in = within(now, l.last_in, WINDOW_MS), out = within(now, l.last_out, WINDOW_MS);
      char flag = (in && out) ? 'B' : in ? 'I' : out ? 'O' : '-';
      char line[64];
      float c = cost(&l, now);
      int n;
      if (l.echo_out < 0.0f) {
        n = snprintf(line, sizeof(line), "%s %d %u - 0 %c -\n", hex, (int)lroundf(l.snr_in), (uint32_t)l.n_in, flag);
      } else if (c < 0.0f) {
        n = snprintf(line, sizeof(line), "%s %d %u %d%% %u %c -\n", hex, (int)lroundf(l.snr_in), (uint32_t)l.n_in,
                     (int)lroundf(l.echo_out * 100), (uint32_t)l.n_out, flag);
      } else {
        n = snprintf(line, sizeof(line), "%s %d %u %d%% %u %c %d.%d\n", hex, (int)lroundf(l.snr_in), (uint32_t)l.n_in,
                     (int)lroundf(l.echo_out * 100), (uint32_t)l.n_out, flag, (int)c, (int)(c * 10) % 10);
      }
      if (n <= 0 || len + n >= max_len) break;
      memcpy(&buf[len], line, n + 1);
      len += n;
    }
    if (len > 0 && buf[len - 1] == '\n') buf[--len] = 0;
    return len;
  }
};
