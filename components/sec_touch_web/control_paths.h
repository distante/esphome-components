#pragma once

// Plain C++, no ESPHome includes. control_page.py reads this header with sec_touch's header_reader.py for the page:
// keep its declarations in the forms that file's docstring lists.

#include <string_view>

namespace esphome {
namespace sec_touch {

constexpr std::string_view CONTROL_PAGE_PATH = "/";
constexpr std::string_view CONTROL_MODE_PATH = "/sec_touch/mode";

}  // namespace sec_touch
}  // namespace esphome
