#pragma once

// Plain C++, no ESPHome includes.

namespace esphome {
namespace sec_touch {

constexpr bool is_ascii_digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace sec_touch
}  // namespace esphome
