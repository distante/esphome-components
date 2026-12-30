#pragma once

// Plain C++, no ESPHome includes. header_reader.py parses this header for the control page
// (../sec_touch_web/control_page.py): keep its declarations in the forms that file's docstring lists.

namespace esphome {
namespace sec_touch {

/// The state words of the live-state entities. `not running`, not `off`: `off` is level 0's name.
inline constexpr const char *LIVE_STATE_NONE = "none";
inline constexpr const char *LIVE_STATE_NOT_RUNNING = "not running";
inline constexpr const char *LIVE_STATE_CONFLICT = "conflict";
/// A switch time in effect shows as this prefix and its number: `switch time 3`.
inline constexpr const char *SWITCH_TIME_NAME_PREFIX = "switch time ";

}  // namespace sec_touch
}  // namespace esphome
