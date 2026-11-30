#include <gtest/gtest.h>

#include <string>

#include "sec_touch/entity_value.h"
#include "sec_touch/fan_level.h"
#include "sec_touch/protocol_ids.h"

using esphome::sec_touch::LEVEL_NAMES;
using esphome::sec_touch::LevelName;
using esphome::sec_touch::NAME_MAPPING;
using esphome::sec_touch::NAME_MAPPING_COUNT;
using esphome::sec_touch::parse_fan_label;
using esphome::sec_touch::parse_fan_level;
using esphome::sec_touch::parse_panel_date;
using esphome::sec_touch::parse_summer_ventilation;
using esphome::sec_touch::SUMMER_VENTILATION_OFF;
using esphome::sec_touch::SUMMER_VENTILATION_ON;

TEST(FanLevel, ReadsEveryLevelOfTheTable) {
  for (const LevelName &entry : LEVEL_NAMES) {
    EXPECT_EQ(parse_fan_level(std::to_string(entry.level)), entry.level) << entry.name;
  }
}

TEST(FanLevel, AValueThatIsNotATableLevelIsNone) {
  for (const char *raw : {"abc", "", "3x", "37", "-1"}) {
    EXPECT_FALSE(parse_fan_level(raw).has_value()) << "'" << raw << "'";
  }
}

TEST(FanLabel, NamesEveryNameMappingValue) {
  for (int value = 0; value < NAME_MAPPING_COUNT; value++) {
    EXPECT_EQ(parse_fan_label(std::to_string(value)), NAME_MAPPING[value]) << value;
  }
}

TEST(FanLabel, AValueOutsideNameMappingIsNone) {
  for (const std::string &raw : {std::string("abc"), std::string(""), std::to_string(NAME_MAPPING_COUNT)}) {
    EXPECT_EQ(parse_fan_label(raw), nullptr) << "'" << raw << "'";
  }
}

TEST(SummerVentilation, ReadsTheOnAndOffValues) {
  EXPECT_EQ(parse_summer_ventilation(SUMMER_VENTILATION_ON), true);
  EXPECT_EQ(parse_summer_ventilation(SUMMER_VENTILATION_OFF), false);
}

TEST(SummerVentilation, AnyOtherValueIsNone) {
  for (const char *raw : {"0B00", "abc", "", "0"}) {
    EXPECT_FALSE(parse_summer_ventilation(raw).has_value()) << "'" << raw << "'";
  }
}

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
