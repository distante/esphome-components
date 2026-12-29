#pragma once

// Plain C++, no ESPHome includes. ../sec_touch/header_reader.py parses this header for control_page.py: keep its
// declarations in the forms that file's docstring lists.

#include <string_view>

namespace esphome {
namespace sec_touch {

constexpr std::string_view CONTROL_PAGE_PATH = "/";
constexpr std::string_view CONTROL_MODE_PATH = "/sec_touch/mode";
/// The query keys of a POST to CONTROL_MODE_PATH: the pair's fan number and the mode select option.
constexpr std::string_view CONTROL_MODE_FAN_NUMBER_KEY = "fan_number";
constexpr std::string_view CONTROL_MODE_MODE_KEY = "mode";

}  // namespace sec_touch
}  // namespace esphome
