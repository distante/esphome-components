#include <gtest/gtest.h>

#include "sec_touch/entity_value.h"

using esphome::sec_touch::parse_panel_date;

TEST(PanelDate, ReadsDayMonthAndYear) {
  auto date = parse_panel_date("11.12.26");
  ASSERT_TRUE(date.has_value());
  EXPECT_EQ(date->day, 11);
  EXPECT_EQ(date->month, 12);
  EXPECT_EQ(date->year, 26);
}

TEST(PanelDate, ReadsTheFirstAndLastDayOfTheYear) {
  EXPECT_TRUE(parse_panel_date("01.01.00").has_value());
  EXPECT_TRUE(parse_panel_date("31.12.99").has_value());
}

TEST(PanelDate, AValueThatIsNotExactlyDdMmYyIsNone) {
  for (const char *raw : {"11.11.26zz", "1.11.26", "11.11.2026", "11-11-26", "11.1a.26", "", "zz11.11.26"}) {
    EXPECT_FALSE(parse_panel_date(raw).has_value()) << "'" << raw << "'";
  }
}

TEST(PanelDate, ADayOrMonthOutOfRangeIsNone) {
  for (const char *raw : {"00.11.26", "32.11.26", "11.00.26", "11.13.26"}) {
    EXPECT_FALSE(parse_panel_date(raw).has_value()) << "'" << raw << "'";
  }
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
