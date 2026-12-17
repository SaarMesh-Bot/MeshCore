#include <gtest/gtest.h>
#include "helpers/ChatRouting.h"

using namespace mesh;

TEST(ReversePath, OneByteHashes) {
  uint8_t src[] = { 0x11, 0x22, 0x33 };
  uint8_t dst[3];
  uint8_t len = reversePath(dst, src, 3);
  EXPECT_EQ(len, 3);
  EXPECT_EQ(dst[0], 0x33);
  EXPECT_EQ(dst[1], 0x22);
  EXPECT_EQ(dst[2], 0x11);
}

TEST(ReversePath, TwoByteHashesKeepEntriesIntact) {
  uint8_t src[] = { 0x11, 0x12, 0x21, 0x22 };
  uint8_t dst[4];
  uint8_t enc = (1 << 6) | 2;      // 2-byte hashes, 2 entries
  EXPECT_EQ(reversePath(dst, src, enc), enc);
  uint8_t want[] = { 0x21, 0x22, 0x11, 0x12 };
  EXPECT_EQ(memcmp(dst, want, 4), 0);
}

TEST(ReversePath, EmptyPath) {
  uint8_t src[1] = { 0 }, dst[1] = { 0xEE };
  EXPECT_EQ(reversePath(dst, src, 0), 0);
  EXPECT_EQ(dst[0], 0xEE);
}

TEST(RecentMsgCache, DetectsRepeat) {
  RecentMsgCache c;
  uint8_t a[32] = { 1, 2, 3, 4 }, b[32] = { 9, 9, 9, 9 };
  EXPECT_FALSE(c.checkAndAdd(a, 1000));
  EXPECT_TRUE(c.checkAndAdd(a, 1000));
  EXPECT_FALSE(c.checkAndAdd(a, 1001));   // other message
  EXPECT_FALSE(c.checkAndAdd(b, 1000));   // other sender
}

TEST(RecentMsgCache, ForgetsOldest) {
  RecentMsgCache c;
  uint8_t a[32] = { 1, 2, 3, 4 };
  for (uint32_t t = 0; t < RecentMsgCache::NUM_SLOTS + 1; t++) c.checkAndAdd(a, t);
  EXPECT_FALSE(c.checkAndAdd(a, 0));   // pushed out
  EXPECT_TRUE(c.checkAndAdd(a, RecentMsgCache::NUM_SLOTS));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
