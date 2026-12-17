#include <gtest/gtest.h>
#include "helpers/DutyGuard.h"

using namespace mesh;

static const unsigned long MIN = 60000UL;

static Packet makePkt(uint8_t route_type, uint8_t payload_type, uint8_t hops) {
  Packet p;
  p.header = route_type | (payload_type << PH_TYPE_SHIFT);
  p.setPathHashSizeAndCount(1, hops);
  p.payload_len = 1;
  return p;
}

TEST(DutyGuard, StartsAtZero) {
  DutyGuard g;
  g.update(1000, 0);
  EXPECT_EQ(g.getDutyPermille(), 0);
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_OK);
}

TEST(DutyGuard, CountsAirtimeOverOneHour) {
  DutyGuard g;
  unsigned long now = 5000, tx = 0;
  g.update(now, tx);
  // 3 s of TX every minute for 60 minutes = 180 s / 3600 s = 5.0 %
  for (int m = 0; m < 60; m++) {
    now += MIN; tx += 3000;
    g.update(now, tx);
  }
  EXPECT_NEAR(g.getDutyPermille(), 50, 1);
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_OK);
  EXPECT_EQ(g.getLevel(5, 10), DutyGuard::LEVEL_SOFT);
}

TEST(DutyGuard, OldAirtimeSlidesOut) {
  DutyGuard g;
  unsigned long now = 0, tx = 0;
  g.update(now, tx);
  now += 1000; tx += 360000;       // 6 minutes of TX in one burst = 10 %
  g.update(now, tx);
  EXPECT_EQ(g.getDutyPermille(), 100);
  for (int m = 0; m < 61; m++) { now += MIN; g.update(now, tx); }
  EXPECT_EQ(g.getDutyPermille(), 0);
}

TEST(DutyGuard, LongStallClearsWindow) {
  DutyGuard g;
  g.update(0, 0);
  g.update(1000, 100000);
  g.update(1000 + 10 * 3600000UL, 100000);
  EXPECT_EQ(g.getDutyPermille(), 0);
}

TEST(DutyGuard, HardLevelHasHysteresis) {
  DutyGuard g;
  unsigned long now = 0, tx = 0;
  g.update(now, tx);
  now += 1000; tx += 15000; g.update(now, tx);          // minute 0: 15 s
  for (int m = 0; m < 5; m++) { now += MIN; g.update(now, tx); }
  tx += 345000; g.update(now, tx);                        // minute 5: 345 s -> 10.0 %
  EXPECT_EQ(g.getDutyPermille(), 100);
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_HARD);
  for (int m = 5; m < 60; m++) { now += MIN; g.update(now, tx); }   // minute-0 bucket slides out
  EXPECT_EQ(g.getDutyPermille(), 95);                     // 9.5 %: not yet below 9.5 -> still latched
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_HARD);
  for (int m = 0; m < 6; m++) { now += MIN; g.update(now, tx); }
  EXPECT_EQ(g.getDutyPermille(), 0);
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_OK);
}

TEST(DutyGuard, HighLevelBelowHard) {
  DutyGuard g;
  g.update(0, 0);
  g.update(1000, 330000);           // 9.1 %
  EXPECT_EQ(g.getLevel(6, 10), DutyGuard::LEVEL_HIGH);
  EXPECT_EQ(g.getLevel(0, 10), DutyGuard::LEVEL_HIGH);
  EXPECT_EQ(g.getLevel(6, 0), DutyGuard::LEVEL_SOFT);
  EXPECT_EQ(g.getLevel(0, 0), DutyGuard::LEVEL_OK);
}

TEST(DutyGuardPolicy, OkForwardsEverything) {
  auto p = makePkt(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_ADVERT, 20);
  EXPECT_TRUE(DutyGuard::allowsForward(DutyGuard::LEVEL_OK, &p));
}

TEST(DutyGuardPolicy, SoftDropsFarUnscopedAdvertsAndRequests) {
  auto far_adv = makePkt(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_ADVERT, 9);
  auto near_adv = makePkt(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_ADVERT, 8);
  auto far_req = makePkt(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_ANON_REQ, 12);
  auto scoped = makePkt(ROUTE_TYPE_TRANSPORT_FLOOD, PAYLOAD_TYPE_REQ, 12);
  auto far_dm = makePkt(ROUTE_TYPE_FLOOD, PAYLOAD_TYPE_TXT_MSG, 12);
  EXPECT_FALSE(DutyGuard::allowsForward(DutyGuard::LEVEL_SOFT, &far_adv));
  EXPECT_TRUE(DutyGuard::allowsForward(DutyGuard::LEVEL_SOFT, &near_adv));
  EXPECT_FALSE(DutyGuard::allowsForward(DutyGuard::LEVEL_SOFT, &far_req));
  EXPECT_TRUE(DutyGuard::allowsForward(DutyGuard::LEVEL_SOFT, &scoped));
  EXPECT_TRUE(DutyGuard::allowsForward(DutyGuard::LEVEL_SOFT, &far_dm));
}

TEST(DutyGuardPolicy, HighKeepsOnlyDmTraffic) {
  uint8_t keep[] = { PAYLOAD_TYPE_TXT_MSG, PAYLOAD_TYPE_ACK, PAYLOAD_TYPE_PATH, PAYLOAD_TYPE_RESPONSE, PAYLOAD_TYPE_MULTIPART };
  uint8_t drop[] = { PAYLOAD_TYPE_ADVERT, PAYLOAD_TYPE_GRP_TXT, PAYLOAD_TYPE_REQ, PAYLOAD_TYPE_ANON_REQ, PAYLOAD_TYPE_TRACE };
  for (auto t : keep) { auto p = makePkt(ROUTE_TYPE_DIRECT, t, 2); EXPECT_TRUE(DutyGuard::allowsForward(DutyGuard::LEVEL_HIGH, &p)) << (int)t; }
  for (auto t : drop) { auto p = makePkt(ROUTE_TYPE_FLOOD, t, 1); EXPECT_FALSE(DutyGuard::allowsForward(DutyGuard::LEVEL_HIGH, &p)) << (int)t; }
}

TEST(DutyGuardPolicy, HardDropsEverything) {
  auto p = makePkt(ROUTE_TYPE_DIRECT, PAYLOAD_TYPE_ACK, 1);
  EXPECT_FALSE(DutyGuard::allowsForward(DutyGuard::LEVEL_HARD, &p));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
