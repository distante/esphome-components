#pragma once

#include <optional>
#include <string_view>

#include "esphome/core/component.h"
#include "esphome/components/fan/fan.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "../sec_touch.h"
#include "_fan_mode.h"
#include "fan_control.h"
#include "fan_display.h"
#include "../fan_level.h"
#include "../property_write.h"
#include "../write_failed_event.h"
#include "../time_program_live_state.h"

namespace esphome {
namespace sec_touch {

/// Ends the warning for a mode picked while the pair is Not Connected.
constexpr const char *MODE_NOT_WRITTEN_LOG_SUFFIX = "not written, the pair has no fan";

class SecTouchFan : public Component, public fan::Fan {
  static const char *const TAG;

 protected:
  const int level_id;
  const int label_id;
  SECTouchComponent *parent;
  bool split_mode_{true};
  void control(const fan::FanCall &call) override;
  static FanModeEnum::FanMode calculate_mode_from_speed(int speed);
  void update_label_mode();
  void on_live_state_(const std::optional<LiveState> &state);
  /// Shows `device_level_`, with the running level when the fan follows it; publishes only a change.
  void show_device_level_();
  /// SETs `level` through level_write_: one queued SET per level ID, then a read-back GET.
  void write_level_(int level);
  void on_task_end_(const BaseTask &task, TaskEnd end);
  /// Logs a failed write of the level ID (a level, a mode or off) and fires write_failed.
  void report_(WriteFailure failure);

  PropertyWrite level_write_;
#ifdef USE_EVENT
  event::Event *write_failed_{nullptr};
#endif

  /// The pair's level as last read, or the level HA last wrote until its read-back; nullopt until either.
  std::optional<int> device_level_;
  /// HA's command set `device_level_` and the level ID hasn't answered since, well or not.
  bool awaits_read_back_{false};
  /// The pair's running level while the fan follows it and the pair has one.
  std::optional<int> running_level_;
  TimeProgramLiveState *live_state_{nullptr};
  bool following_{false};
  /// Whether the live state may still bring a first state: it has none, and some input's first read hasn't ended.
  bool live_state_pending_{true};
  /// Whether the fan published since boot.
  bool shown_once_{false};
  /// The mode text at the fan's last publish; nullopt before it. The mode entities update only on that publish, so a
  /// level that changes the mode text alone (Not Connected to Off) still needs one.
  std::optional<ModeText> published_mode_text_;

 public:
  SecTouchFan(SECTouchComponent *parent, int level_id, int label_id);

  /// Split mode (the default): the HA fan offers only the normal levels as speeds, and the special levels as presets.
  /// Without it (eleven-speed mode) every level up to MAX_LEVEL is a speed.
  void set_split_mode(bool v) { this->split_mode_ = v; }
#ifdef USE_EVENT
  /// The pair's `write_failed` event; level and mode writes fire it.
  void set_write_failed_event(event::Event *event) { this->write_failed_ = event; }
#endif
  /// In Automatik Zeit, show the pair's running level (.specs/time-programs.md, "Fan").
  void follow_time_program(TimeProgramLiveState *live_state);
  /// The mode select option `value` names, as a pointer that outlives the call: MODE_TEXT_OFF or a preset's name.
  /// nullptr for any other value.
  static const char *mode_option(std::string_view value);
  /// Writes `option`, a mode select option (mode_option() names them): Off turns the fan off, a preset turns it on in
  /// that preset. While the pair is Not Connected it writes nothing.
  void write_mode(const char *option);
  /// What the pair's mode entities show for the fan as it is shown now.
  ModeText mode_text() const { return decide_mode_text(this->device_level_, FanStatus{this->state, this->speed}); }

  void setup() override { this->set_supported_preset_modes(FanModeEnum::getPresetModePointers()); }
  fan::FanTraits get_traits() override {
    auto traits = fan::FanTraits(false, true, false, this->split_mode_ ? MAX_NORMAL_LEVEL : MAX_LEVEL);
    this->wire_preset_modes_(traits);
    return traits;
  }

  void dump_config() override;
};

}  // namespace sec_touch
}  // namespace esphome
