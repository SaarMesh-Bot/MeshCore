#include <gtest/gtest.h>
#include "helpers/EchoTracker.h"

using namespace mesh;

// a DIRECT TXT_MSG with the given remaining path (1-byte hashes)
static Packet makeDirect(const uint8_t* path, uint8_t n, uint8_t type = PAYLOAD_TYPE_TXT_MSG, uint8_t seed = 7) {
  Packet p;
  p.header = ROUTE_TYPE_DIRECT | (type << PH_TYPE_SHIFT);
  p.setPathHashSizeAndCount(1, n);
  memcpy(p.path, path, n);
  p.payload_len = 20;
  for (int i = 0; i < 20; i++) p.payload[i] = seed + i;
  p._snr = 0;
  return p;
}

static Packet forwardedBy(const Packet& sent) {   // what the next hop transmits: own hash removed
  Packet f = sent;
  uint8_t n = sent.getPathHashCount();
  memmove(f.path, &f.path[1], n - 1);
  f.setPathHashCount(n - 1);
  return f;
}

TEST(EchoTracker, Trackable) {
  uint8_t path[] = { 0xA1, 0xB2 };
  auto dm = makeDirect(path, 2);
  auto last = makeDirect(path, 0);
  auto trace = makeDirect(path, 2, PAYLOAD_TYPE_TRACE);
  Packet flood = dm; flood.header = ROUTE_TYPE_FLOOD | (PAYLOAD_TYPE_TXT_MSG << PH_TYPE_SHIFT);
  EXPECT_TRUE(EchoTracker::isTrackable(&dm));
  EXPECT_FALSE(EchoTracker::isTrackable(&last));    // receiver is the end node
  EXPECT_FALSE(EchoTracker::isTrackable(&trace));
  EXPECT_FALSE(EchoTracker::isTrackable(&flood));
}

TEST(EchoTracker, TimeoutCoversNextHopDelay) {
  // SF8/BW62.5, 40 B ~ 476 ms; default direct tx delay factor 0.3
  EXPECT_EQ(EchoTracker::echoTimeout(476, 0.3f), (uint32_t)(476 * 2.5f) + 400);
}

TEST(EchoTracker, EchoConfirmsHop) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 2);
  EXPECT_TRUE(t.hasActive());
  uint8_t hop[4]; uint8_t hop_len = 0;
  auto echo = forwardedBy(sent);
  EXPECT_TRUE(t.onHeard(&echo, hop, &hop_len));
  EXPECT_EQ(hop_len, 1);
  EXPECT_EQ(hop[0], 0xA1);
  EXPECT_FALSE(t.hasActive());
  Packet out;
  EXPECT_EQ(t.poll(5000, &out), 0);
  EXPECT_EQ(t.getStats().echoed, 1u);
}

TEST(EchoTracker, UpstreamRepeatIsNotAnEcho) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 2);
  uint8_t longer[] = { 0x99, 0xA1, 0xB2 };   // the node before us re-sending
  auto upstream = makeDirect(longer, 3);
  EXPECT_FALSE(t.onHeard(&upstream));
  EXPECT_TRUE(t.hasActive());
}

TEST(EchoTracker, DifferentPacketIsNotAnEcho) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 2);
  auto other = forwardedBy(makeDirect(path, 2, PAYLOAD_TYPE_TXT_MSG, 99));
  EXPECT_FALSE(t.onHeard(&other));
}

TEST(EchoTracker, RetriesThenGivesUp) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 2);
  Packet out;
  EXPECT_EQ(t.poll(1000, &out), 0);         // not yet due
  EXPECT_EQ(t.poll(2001, &out), 1);         // retry 1
  EXPECT_EQ(out.getPathHashCount(), 2);
  EXPECT_EQ(out.path[0], 0xA1);
  EXPECT_EQ(t.poll(2002, &out), 0);         // retry pending, nothing more
  t.onSent(&out, 4000, 2);                  // repeat transmitted
  EXPECT_EQ(t.poll(4001, &out), 1);         // retry 2
  t.onSent(&out, 6000, 2);
  uint8_t hop[4]; uint8_t hop_len = 0;
  EXPECT_EQ(t.poll(6001, &out, hop, &hop_len), -1);   // gave up
  EXPECT_EQ(hop[0], 0xA1);
  EXPECT_FALSE(t.hasActive());
  EXPECT_EQ(t.getStats().retried, 2u);
  EXPECT_EQ(t.getStats().failed, 1u);
}

TEST(EchoTracker, EchoAfterRetryStopsTracking) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 2);
  Packet out;
  EXPECT_EQ(t.poll(2001, &out), 1);
  t.onSent(&out, 4000, 2);
  auto echo = forwardedBy(sent);
  EXPECT_TRUE(t.onHeard(&echo));
  EXPECT_EQ(t.poll(9000, &out), 0);
}

TEST(EchoTracker, RepeatNeverTransmittedIsDropped) {
  EchoTracker t;
  uint8_t path[] = { 0xA1, 0xB2 };
  auto sent = makeDirect(path, 2);
  t.onSent(&sent, 2000, 1);
  Packet out;
  EXPECT_EQ(t.poll(2001, &out), 1);
  EXPECT_EQ(t.poll(2001 + 30001, &out), 0);   // safety deadline: dropped quietly
  EXPECT_FALSE(t.hasActive());
}

TEST(EchoTracker, OffMeansNothingTracked) {
  EchoTracker t;
  uint8_t path[] = { 0xA1 };
  auto sent = makeDirect(path, 1);
  t.onSent(&sent, 2000, 0);
  EXPECT_FALSE(t.hasActive());
}

TEST(EchoTracker, LastRelayEchoHasEmptyPath) {
  EchoTracker t;
  uint8_t path[] = { 0xA1 };
  auto sent = makeDirect(path, 1);
  t.onSent(&sent, 2000, 2);
  auto echo = forwardedBy(sent);    // A1 delivers to the end node with an empty path
  EXPECT_EQ(echo.getPathHashCount(), 0);
  EXPECT_TRUE(t.onHeard(&echo));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
