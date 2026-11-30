#pragma once

// Plain C++, no ESPHome includes: how the clock drift sensor reads the panel date, which has no meaning rule of its
// own in known_property_meaning.h. Built on the host by tests/cpp/test_panel_date.

#include <cstdint>
#include <optional>
#include <string_view>

#include "known_property_meaning.h"

namespace esphome {
namespace sec_touch {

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
  const std::optional<known_property_detail::TwoDigitFields> date =
      known_property_detail::two_digit_fields(known_property_detail::trim_ascii(raw), '.');
  if (!date.has_value()) {
    return std::nullopt;
  }
  const int day = date->first;
  const int month = date->second;
  if (day < 1 || day > MAX_DAY_OF_MONTH || month < 1 || month > MONTHS_PER_YEAR) {
    return std::nullopt;
  }
  return PanelDate{static_cast<uint8_t>(day), static_cast<uint8_t>(month), static_cast<uint8_t>(date->third)};
}

}  // namespace sec_touch
}  // namespace esphome
