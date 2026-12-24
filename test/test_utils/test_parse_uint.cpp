#include <gtest/gtest.h>
#include <helpers/TxtDataHelpers.h>

TEST(ParseUInt, AcceptsOnlyWholeNumbersInRange) {
  uint32_t v = 0;
  EXPECT_TRUE(StrHelper::parseUInt("0", 0, 64, v));   EXPECT_EQ(0u, v);
  EXPECT_TRUE(StrHelper::parseUInt("64", 0, 64, v));  EXPECT_EQ(64u, v);
  EXPECT_TRUE(StrHelper::parseUInt(" 7  ", 0, 64, v)); EXPECT_EQ(7u, v);
  EXPECT_TRUE(StrHelper::parseUInt("4294967295", 0, UINT32_MAX, v)); EXPECT_EQ(UINT32_MAX, v);

  v = 42;
  for (const char* bad : {"", " ", "abc", "5x", "x5", "5 6", "5.5", "-1", "+1", "65", "256", "4294967296",
                          "18446744073709551616"}) {
    EXPECT_FALSE(StrHelper::parseUInt(bad, 0, 64, v)) << bad;
  }
  EXPECT_FALSE(StrHelper::parseUInt("4294967296", 0, UINT32_MAX, v));
  EXPECT_FALSE(StrHelper::parseUInt("8", 9, 14, v));
  EXPECT_EQ(42u, v);   // a refused value never reaches the caller
}
