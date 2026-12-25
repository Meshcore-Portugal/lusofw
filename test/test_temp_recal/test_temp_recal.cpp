#include <gtest/gtest.h>
#include <lusofw/TempRecal.h>

TEST(TempRecal, ConfirmsRetriesAndRebases) {
  TempRecal r;
  ASSERT_TRUE(r.isDue(0));
  EXPECT_FALSE(r.update(0, 20));             // baseline
  EXPECT_FALSE(r.isDue(3599999));
  EXPECT_FALSE(r.update(3600000, 24.9f));    // below the threshold
  EXPECT_FALSE(r.update(7200000, 15));       // -5 C, first sight
  EXPECT_TRUE(r.isDue(7215000));
  EXPECT_TRUE(r.update(7215000, 15));        // confirmed
  EXPECT_TRUE(r.update(7230000, 15));        // radio was busy: still due
  r.done(15);
  EXPECT_FALSE(r.isDue(7245000));
  EXPECT_FALSE(r.update(10830000, 16));      // new baseline
}

TEST(TempRecal, IgnoresSpikeAndMissingSensor) {
  TempRecal r;
  EXPECT_FALSE(r.update(0, NAN));
  EXPECT_FALSE(r.update(3600000, 20));
  EXPECT_FALSE(r.update(7200000, 40));       // spike
  EXPECT_FALSE(r.update(7215000, 20));
  EXPECT_FALSE(r.update(10815000, 40));      // needs confirmation again
}

TEST(TempRecal, SurvivesMillisWrap) {
  TempRecal r;
  r.update(0xFFFFFF00u, 20);
  EXPECT_FALSE(r.isDue(100));
  EXPECT_TRUE(r.isDue(3600000));
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
