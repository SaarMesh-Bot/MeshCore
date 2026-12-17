#include <gtest/gtest.h>
#include "helpers/FloodGate.h"

static void makeHash(uint8_t* h, uint8_t seed) {
  for (int i = 0; i < MAX_HASH_SIZE; i++) h[i] = seed + i;
}

TEST(FloodGate, WeakOnlyWhenEnabledAndBelowThreshold) {
  EXPECT_FALSE(FloodGate::isWeak(-8.0f, false, -5));
  EXPECT_TRUE(FloodGate::isWeak(-8.0f, true, -5));
  EXPECT_FALSE(FloodGate::isWeak(-5.0f, true, -5));
  EXPECT_FALSE(FloodGate::isWeak(3.0f, true, -5));
}

TEST(FloodGate, HoldIsAirtimeMultiple) {
  EXPECT_EQ(FloodGate::holdMillis(476, 2), 952u);
}

TEST(FloodGate, StrongCopyCancelsHeldPacket) {
  FloodGate g;
  uint8_t h[MAX_HASH_SIZE]; makeHash(h, 1);
  g.add(h, 5000);
  EXPECT_TRUE(g.hasActive(1000));
  EXPECT_TRUE(g.onCopyHeard(h, 2.0f, 0, 1500));
  EXPECT_FALSE(g.onCopyHeard(h, 2.0f, 0, 1600));   // consumed
  EXPECT_FALSE(g.hasActive(1700));
}

TEST(FloodGate, WeakCopyDoesNotCancel) {
  FloodGate g;
  uint8_t h[MAX_HASH_SIZE]; makeHash(h, 1);
  g.add(h, 5000);
  EXPECT_FALSE(g.onCopyHeard(h, -3.0f, 0, 1500));
  EXPECT_TRUE(g.onCopyHeard(h, 0.0f, 0, 1600));
}

TEST(FloodGate, OtherPacketDoesNotCancel) {
  FloodGate g;
  uint8_t h1[MAX_HASH_SIZE]; makeHash(h1, 1);
  uint8_t h2[MAX_HASH_SIZE]; makeHash(h2, 50);
  g.add(h1, 5000);
  EXPECT_FALSE(g.onCopyHeard(h2, 10.0f, 0, 1500));
  EXPECT_TRUE(g.hasActive(1500));
}

TEST(FloodGate, ExpiredEntryIgnored) {
  FloodGate g;
  uint8_t h[MAX_HASH_SIZE]; makeHash(h, 1);
  g.add(h, 5000);
  EXPECT_FALSE(g.onCopyHeard(h, 10.0f, 0, 6000));
  EXPECT_FALSE(g.hasActive(6000));
}

TEST(FloodGate, FullTableOverwritesOldest) {
  FloodGate g;
  uint8_t h[MAX_HASH_SIZE];
  for (int i = 0; i < FloodGate::MAX_ENTRIES + 1; i++) { makeHash(h, 10 * i); g.add(h, 100000); }
  makeHash(h, 0);   // first one was overwritten
  EXPECT_FALSE(g.onCopyHeard(h, 10.0f, 0, 1000));
  makeHash(h, 10 * FloodGate::MAX_ENTRIES);
  EXPECT_TRUE(g.onCopyHeard(h, 10.0f, 0, 1000));
}

TEST(FloodGate, MillisWrapAround) {
  FloodGate g;
  uint8_t h[MAX_HASH_SIZE]; makeHash(h, 1);
  unsigned long near_wrap = (unsigned long)0 - 1000UL;
  g.add(h, near_wrap + 3000);   // expiry after the wrap
  EXPECT_TRUE(g.hasActive(near_wrap + 500));
  EXPECT_TRUE(g.onCopyHeard(h, 5.0f, 0, near_wrap + 1500));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
