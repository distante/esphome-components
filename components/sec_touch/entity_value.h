#pragma once

// Plain C++, no ESPHome includes: how the entities read the raw value of the fan levels, fan labels, summer
// ventilation and the panel date. Built on the host by tests/cpp/test_entity_value.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "known_property_meaning.h"
#include "protocol_ids.h"

namespace esphome {
namespace sec_touch {

/// A fan level's raw value read as a LEVEL_NAMES level, or nullopt when it is not one.
inline std::optional<int> parse_fan_level(std::string_view raw) {
  const int level = known_property_detail::whole_decimal(known_property_detail::trim_ascii(raw));
  if (known_property_detail::level_name(level) == nullptr) {
    return std::nullopt;
  }
  return level;
}

/// The NAME_MAPPING name a fan label's raw value selects, or nullptr when it selects none.
inline const char *parse_fan_label(std::string_view raw) {
  return label_name(known_property_detail::whole_decimal(known_property_detail::trim_ascii(raw)));
}

/// Summer ventilation's raw value: true for SUMMER_VENTILATION_ON, false for SUMMER_VENTILATION_OFF, nullopt else.
inline std::optional<bool> parse_summer_ventilation(std::string_view raw) {
  const std::string_view trimmed = known_property_detail::trim_ascii(raw);
  if (known_property_detail::summer_ventilation_name(trimmed) == nullptr) {
    return std::nullopt;
  }
  return trimmed == SUMMER_VENTILATION_ON;
}

/// `DD.MM.YY`
constexpr std::size_t PANEL_DATE_LENGTH = 8;
constexpr int MAX_DAY_OF_MONTH = 31;
constexpr int MONTHS_PER_YEAR = 12;

/// The panel date, as the panel holds it: `DD.MM.YY`.
struct PanelDate {
  uint8_t day;
  uint8_t month;
  uint8_t year;
};

/// The panel date's raw value read as exactly `DD.MM.YY`, day 01-MAX_DAY_OF_MONTH and month 01-MONTHS_PER_YEAR, or
/// nullopt when it is not one. A day its month lacks (31.02.) passes: the clock drift sensor rejects it when it builds
/// the time.
inline std::optional<PanelDate> parse_panel_date(std::string_view raw) {
  const std::string_view trimmed = known_property_detail::trim_ascii(raw);
  if (trimmed.size() != PANEL_DATE_LENGTH || trimmed[2] != '.' || trimmed[5] != '.') {
    return std::nullopt;
  }
  const int day = known_property_detail::two_digits(trimmed, 0);
  const int month = known_property_detail::two_digits(trimmed, 3);
  const int year = known_property_detail::two_digits(trimmed, 6);
  if (day < 1 || day > MAX_DAY_OF_MONTH || month < 1 || month > MONTHS_PER_YEAR || year < 0) {
    return std::nullopt;
  }
  return PanelDate{static_cast<uint8_t>(day), static_cast<uint8_t>(month), static_cast<uint8_t>(year)};
}

}  // namespace sec_touch
}  // namespace esphome
