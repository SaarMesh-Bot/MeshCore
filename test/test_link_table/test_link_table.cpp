#include <gtest/gtest.h>
#include "helpers/LinkTable.h"

static const unsigned long H = 3600000UL;

TEST(LinkTable, InOnlyIsNotBidirectional) {
  LinkTable t;
  uint8_t a[] = { 0xA1 };
  t.onHeard(a, 1, -3.0f, 1000);
  auto l = t.get(a, 1);
  ASSERT_NE(l, nullptr);
  EXPECT_FLOAT_EQ(l->snr_in, -3.0f);
  EXPECT_FALSE(t.isBidirectional(l, 2000));
  EXPECT_LT(t.cost(l, 2000), 0.0f);
}

TEST(LinkTable, EchoMakesBidirectionalAndCost) {
  LinkTable t;
  uint8_t a[] = { 0xA1 };
  t.onHeard(a, 1, 0.0f, 1000);
  t.onEchoResult(a, 1, true, 1500);
  auto l = t.get(a, 1);
  EXPECT_TRUE(t.isBidirectional(l, 2000));
  float c = t.cost(l, 2000);
  EXPECT_GT(c, 1.0f);
  EXPECT_LT(c, 1.1f);                 // 0 dB: ~99 % in, 100 % echo
  EXPECT_TRUE(t.isStrongBidirectional(a, 1, 0.0f, 2000));
  EXPECT_FALSE(t.isStrongBidirectional(a, 1, 3.0f, 2000));
}

TEST(LinkTable, EwmaSmoothsSnrAndEcho) {
  LinkTable t(0.5f);
  uint8_t a[] = { 0x10 };
  t.onHeard(a, 1, 0.0f, 1000);
  t.onHeard(a, 1, -10.0f, 2000);
  EXPECT_FLOAT_EQ(t.get(a, 1)->snr_in, -5.0f);
  t.onEchoResult(a, 1, true, 1000);
  t.onEchoResult(a, 1, false, 2000);
  EXPECT_FLOAT_EQ(t.get(a, 1)->echo_out, 0.5f);
}

TEST(LinkTable, StaleAfterOneHour) {
  LinkTable t;
  uint8_t a[] = { 0xA1 };
  t.onHeard(a, 1, 0.0f, 1000);
  t.onEchoResult(a, 1, true, 1000);
  EXPECT_FALSE(t.isBidirectional(t.get(a, 1), 1000 + H));
  t.onHeard(a, 1, -8.0f, 1000 + H + 1);   // stale EWMA restarts from the new value
  EXPECT_FLOAT_EQ(t.get(a, 1)->snr_in, -8.0f);
}

TEST(LinkTable, LongerPrefixMatchesShort) {
  LinkTable t;
  uint8_t a1[] = { 0xA1 };
  uint8_t a3[] = { 0xA1, 0x22, 0x33 };
  t.onHeard(a1, 1, 1.0f, 1000);
  t.onEchoResult(a3, 3, true, 1100);
  EXPECT_EQ(t.count(), 1);
  EXPECT_EQ(t.get(a1, 1)->hash_len, 3);
}

TEST(LinkTable, EvictsLeastRecent) {
  LinkTable t;
  for (int i = 0; i < LinkTable::MAX_LINKS; i++) {
    uint8_t h[] = { (uint8_t)i };
    t.onHeard(h, 1, 0.0f, 1000 + i);
  }
  uint8_t fresh[] = { 0xEE };
  t.onHeard(fresh, 1, 0.0f, 5000);
  uint8_t first[] = { 0x00 };
  EXPECT_EQ(t.get(first, 1), nullptr);
  EXPECT_NE(t.get(fresh, 1), nullptr);
  EXPECT_EQ(t.count(), (int)LinkTable::MAX_LINKS);
}

TEST(LinkTable, FormatListsLinks) {
  LinkTable t;
  uint8_t a[] = { 0xA1 }, b[] = { 0xB2 };
  t.onHeard(a, 1, -2.0f, 1000);
  t.onEchoResult(a, 1, true, 1000);
  t.onHeard(b, 1, -12.0f, 1000);
  char buf[160];
  int n = t.format(buf, sizeof(buf), 2000);
  EXPECT_GT(n, 0);
  EXPECT_NE(strstr(buf, "A1 -2 1 100% 1 B 1."), nullptr) << buf;
  EXPECT_NE(strstr(buf, "B2 -12 1 - 0 I -"), nullptr) << buf;
}

TEST(LinkTable, FormatRespectsBuffer) {
  LinkTable t;
  for (int i = 0; i < LinkTable::MAX_LINKS; i++) { uint8_t h[] = { (uint8_t)i }; t.onHeard(h, 1, 0.0f, 1000); }
  char buf[40];
  int n = t.format(buf, sizeof(buf), 2000);
  EXPECT_LT(n, 40);
  EXPECT_EQ((int)strlen(buf), n);
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
