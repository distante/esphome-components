#pragma once

// Plain C++, no ESPHome includes: built on the host by tests/cpp/test_fan_display.
// ../header_reader.py parses this header at every build: keep its declarations in the forms that file's docstring
// lists.

#include <optional>

#include "../fan_level.h"
#include "../time_program_live_model.h"
#include "fan_control.h"

namespace esphome {
namespace sec_touch {

/// What the fan shows for its pair's level, `device_level` (OFF_LEVEL..MAX_LEVEL or NOT_CONNECTED_LEVEL), from
/// `prior`, what it shows now. `running_level` is the pair's running level for a fan that follows it, and nullopt
/// for one that doesn't or while the pair has none to follow (.specs/time-programs.md, "Fan").
inline FanStatus decide_fan_display(int device_level, std::optional<int> running_level, const FanStatus &prior,
                                    bool split_mode) {
  if (device_level == AUTOMATIC_TIME_LEVEL && running_level.has_value()) {
    if (*running_level == OFF_LEVEL) {
      return FanStatus{false, prior.speed};
    }
    if (is_normal_level(*running_level)) {
      return FanStatus{true, *running_level};
    }
  }

  if (device_level == OFF_LEVEL) {
    return FanStatus{false, prior.speed};
  }
  if (device_level == NOT_CONNECTED_LEVEL) {
    return FanStatus{false, NOT_CONNECTED_LEVEL};
  }
  if (device_level <= MAX_NORMAL_LEVEL || !split_mode) {
    return FanStatus{true, device_level};
  }

  // Split mode: Burst snaps the slider to its max for visual parity with the outbound control() path; other special
  // modes don't map to a single level and leave it. ON always comes with a normal slider value: after boot (speed 0)
  // or "not connected" the speed sits outside the advertised range.
  if (device_level == BURST_LEVEL) {
    return FanStatus{true, MAX_NORMAL_LEVEL};
  }
  return FanStatus{true, is_normal_level(prior.speed) ? prior.speed : MIN_NORMAL_LEVEL};
}

/// What a fan shows right after HA's command `decision`, from `prior`, what it showed before. A following fan that HA
/// puts in Automatik Zeit shows `program`, its pair's state as if already in Automatik Zeit, and keeps `prior` while
/// that is unknown: the pair's level reads Automatik Zeit only at the SET's read-back.
inline FanStatus decide_command_display(const FanControl &decision, bool following,
                                        const std::optional<LiveState> &program, const FanStatus &prior,
                                        bool split_mode) {
  if (!following || decision.level != AUTOMATIC_TIME_LEVEL) {
    return FanStatus{decision.on, decision.speed};
  }
  if (!program.has_value()) {
    return prior;
  }
  return decide_fan_display(AUTOMATIC_TIME_LEVEL, program->running_level_value, prior, split_mode);
}

/// What a fan's mode text sensor shows: these words, or the fan's preset.
enum class ModeText : uint8_t { OFF, NOT_CONNECTED, PRESET };
constexpr const char *MODE_TEXT_OFF = "Off";
constexpr const char *MODE_TEXT_NOT_CONNECTED = "Not Connected";
/// A preset the fan doesn't have yet.
constexpr const char *MODE_TEXT_UNKNOWN = "Unknown";

/// The mode text for `shown`, what the fan shows for `device_level`, its pair's level (nullopt before a good read).
/// A fan its time program stops still names its preset: the pair is in Automatik Zeit, not off.
inline ModeText decide_mode_text(std::optional<int> device_level, const FanStatus &shown) {
  if (device_level == NOT_CONNECTED_LEVEL) {
    return ModeText::NOT_CONNECTED;
  }
  if (!shown.on && device_level != AUTOMATIC_TIME_LEVEL) {
    return ModeText::OFF;
  }
  if (shown.speed == NOT_CONNECTED_LEVEL) {
    return ModeText::NOT_CONNECTED;
  }
  return ModeText::PRESET;
}

/// Whether a following fan holds its first display after boot: its pair is in Automatik Zeit and its live state may
/// still bring a first state, so it would show Automatik Zeit's display without a running level and change it seconds
/// later.
inline bool holds_first_display(bool following, bool shown_before, int device_level, bool live_state_pending) {
  return following && !shown_before && device_level == AUTOMATIC_TIME_LEVEL && live_state_pending;
}

}  // namespace sec_touch
}  // namespace esphome
