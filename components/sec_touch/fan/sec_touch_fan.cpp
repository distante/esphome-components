#include "sec_touch_fan.h"

#include <cstdio>
#include <cstring>

#include "../sec_touch.h"
#include "../_definitions.h"
#include "../known_property_meaning.h"

namespace esphome {
namespace sec_touch {

const char *const SecTouchFan::TAG = "sec_touch.fan";

SecTouchFan::SecTouchFan(SECTouchComponent *parent, int level_id, int label_id)
    : level_id(level_id), label_id(label_id), parent(parent) {
  this->add_on_state_callback([this]() {
    this->shown_once_ = true;
    this->published_mode_text_ = this->mode_text();
    this->update_label_mode();
  });

  this->parent->register_recursive_update_listener(this->level_id, [this](int property_id, const std::string &raw) {
    // A newer SET task for this level is already queued — this echo is from a
    // superseded command and would briefly revert the UI to a stale state.
    if (this->parent->has_pending_set_task_for(property_id)) {
      ESP_LOGD(TAG, "Skipping stale echo for property_id %d (value '%s') — newer SET pending", property_id,
               raw.c_str());
      return;
    }
    this->awaits_read_back_ = false;

    const std::optional<int> level = parse_fan_level(raw);
    const PropertyWrite::Answer answer = this->level_write_.answered(level.value_or(UNEXPECTED_ANSWER));
    if (answer.failure.has_value()) {
      this->report_(*answer.failure);
    }
    if (!level.has_value()) {
      log_unknown_value(TAG, property_id, raw);
      return;
    }

    ESP_LOGD(TAG, "New Real Speed from device for property_id %d (speed %d)", property_id, *level);
    this->device_level_ = *level;
    this->show_device_level_();
  });

  this->parent->register_task_end_listener(
      [this](const BaseTask &task, TaskEnd end) { this->on_task_end_(task, end); });

  this->parent->register_manual_update_listener(this->label_id, [this](int property_id, const std::string &raw) {
    text_sensor::TextSensor *label_text_sensor = this->parent->get_text_sensor(this->label_id).value_or(nullptr);
    if (label_text_sensor == nullptr) {
      ESP_LOGV(TAG, "No text sensor found for label_id %d", this->label_id);
      return;
    }

    const char *new_label = parse_fan_label(raw);
    if (new_label == nullptr) {
      log_unknown_value(TAG, property_id, raw);
      return;
    }

    const std::string &current_label = label_text_sensor->get_state();  // Get the current state of the text sensor
    if (current_label == new_label) {
      ESP_LOGD(TAG, "Label is already up-to-date: %s", current_label.c_str());
      return;  // Do not publish if the value is the same
    }

    label_text_sensor->publish_state(new_label);
  });
}

void SecTouchFan::follow_time_program(TimeProgramLiveState *live_state) {
  this->following_ = true;
  this->live_state_ = live_state;
  live_state->set_state_listener([this](const std::optional<LiveState> &state) { this->on_live_state_(state); });
}

void SecTouchFan::on_live_state_(const std::optional<LiveState> &state) {
  this->running_level_ = state.has_value() ? state->running_level_value : std::nullopt;
  this->live_state_pending_ = !state.has_value() && !this->live_state_->every_input_read_once();
  if (!this->device_level_.has_value()) {
    return;
  }
  // The live state still computes from the pair's level before HA's command: showing now would undo what HA just set.
  if (this->awaits_read_back_) {
    return;
  }
  // The hub hands each answer of the level ID to the live state's string listener before this fan's recursive
  // listener. Not running here means the live state read a level this fan's listener shows next; showing now would
  // flash Automatik Zeit's display without a running level.
  if (state.has_value() && std::strcmp(state->running_level, LIVE_STATE_NOT_RUNNING) == 0) {
    return;
  }
  this->show_device_level_();
}

void SecTouchFan::show_device_level_() {
  const int level = *this->device_level_;
  if (holds_first_display(this->following_, this->shown_once_, level, this->live_state_pending_)) {
    ESP_LOGD(TAG, "Fan with property_id %d waits for its pair's running level", this->level_id);
    return;
  }
  FanModeEnum::FanMode mode_from_hardware = SecTouchFan::calculate_mode_from_speed(level);
  std::string_view mode_from_hardware_str = FanModeEnum::to_string(mode_from_hardware);

  bool needs_preset_publish = false;
  auto current_preset = this->get_preset_mode();
  if (current_preset.empty() || current_preset != mode_from_hardware_str.data()) {
    ESP_LOGD(TAG, "Preset mode changed to %s", mode_from_hardware_str.data());
    // set_preset_mode_ will validate and store a pointer into traits
    this->set_preset_mode_(mode_from_hardware_str.data());
    needs_preset_publish = true;
  }

  const FanStatus shown =
      decide_fan_display(level, this->running_level_, FanStatus{this->state, this->speed}, this->split_mode_);
  const bool needs_status_publish = shown.on != this->state || shown.speed != this->speed;
  this->state = shown.on;
  this->speed = shown.speed;
  const bool needs_mode_publish = this->mode_text() != this->published_mode_text_;

  if (!needs_status_publish && !needs_preset_publish && !needs_mode_publish) {
    auto log_p = this->get_preset_mode();
    ESP_LOGV(TAG, "No update needed for fan with property_id %d level=%d (state %d) (speed %d)(preset %s)",
             this->level_id, level, this->state, this->speed, log_p.empty() ? "Unknown" : log_p.c_str());
    return;
  }

  char running_level[12] = "-";
  if (this->running_level_.has_value()) {
    snprintf(running_level, sizeof(running_level), "%d", *this->running_level_);
  }
  ESP_LOGI(TAG, "Showing fan with property_id %d at level %d, running level %s (state %d) (speed %d)", this->level_id,
           level, running_level, this->state, this->speed);
  this->publish_state();
}

void SecTouchFan::control(const fan::FanCall &call) {
  ESP_LOGD(TAG, "Control called");

  if (call.has_preset_mode()) {
    const char *pm = call.get_preset_mode();
    auto current = this->get_preset_mode();
    if (current.empty() || current != pm) {
      // Store the preset mode (validates and points into traits)
      this->set_preset_mode_(pm);
      auto logged = this->get_preset_mode();
      ESP_LOGI(TAG, "NEW Fan preset mode: %s", logged.empty() ? pm : logged.c_str());
    }
  }

  FanCommand command;
  if (call.get_state().has_value()) {
    ESP_LOGD(TAG, "New state found in call: %d", *call.get_state());
    command.state = *call.get_state();
  }
  if (call.get_speed().has_value()) {
    ESP_LOGD(TAG, "New speed found in call: %d", *call.get_speed());
    command.speed = *call.get_speed();
  }

  // The fan's preset once the call's own preset is stored; empty while the fan has none.
  auto stored_preset = this->get_preset_mode();
  std::string_view stored_preset_sv =
      stored_preset.empty() ? std::string_view("") : std::string_view(stored_preset.c_str(), stored_preset.size());
  esphome::optional<FanModeEnum::FanMode> preset_mode = FanModeEnum::from_string(stored_preset_sv);
  // Also when the preset is already the fan's: without its level, the call writes the slider speed, which ends the
  // preset.
  if (call.has_preset_mode()) {
    command.preset_level = FanModeEnum::get_start_speed(preset_mode.value_or(FanModeEnum::FanMode::NORMAL));
  }

  const FanStatus prior{this->state, this->speed};
  FanControl decision = decide_fan_control(command, prior, this->split_mode_);
  const std::optional<LiveState> program =
      this->live_state_ != nullptr ? this->live_state_->state_as_running() : std::nullopt;
  const FanStatus shown = decide_command_display(decision, this->following_, program, prior, this->split_mode_);
  this->state = shown.on;
  this->speed = shown.speed;

  this->device_level_ = decision.level;
  this->awaits_read_back_ = true;

  if (decision.level == OFF_LEVEL) {
    ESP_LOGI(TAG, "[State Update for %d] - Turning off", this->level_id);
    this->write_level_(OFF_LEVEL);
    this->publish_state();
    return;
  }

  // Clear a stale special-mode preset immediately so the UI stays consistent
  // without waiting for the device echo (which may arrive seconds later).
  bool preset_is_special = preset_mode.has_value() && *preset_mode != FanModeEnum::FanMode::NORMAL;
  if (decision.reset_preset_to_normal && preset_is_special) {
    preset_mode = FanModeEnum::FanMode::NORMAL;
    this->set_preset_mode_(FanModeEnum::to_string(*preset_mode).data());
  }

  ESP_LOGI(TAG, "[Update for %d] - [%s] target_level: %d (ha_speed: %d)", this->level_id,
           preset_mode.has_value() ? FanModeEnum::to_string(*preset_mode).data() : "Unknown", decision.level,
           this->speed);
  this->write_level_(decision.level);

  ESP_LOGI(TAG, "Publishing state of FAN");
  this->publish_state();
}

void SecTouchFan::write_level_(int level) {
  const uint32_t ticket =
      this->parent->add_set_task_latest_wins(TaskTargetType::LEVEL, this->level_id, std::to_string(level).c_str());
  const std::optional<WriteFailure> failure = this->level_write_.set_queued(level, ticket);
  if (failure.has_value()) {
    this->report_(*failure);
  }
}

void SecTouchFan::on_task_end_(const BaseTask &task, TaskEnd end) {
  if (task.targetType != TaskTargetType::LEVEL || task.property_id != this->level_id) {
    return;
  }
  if (task.get_task_type() != TaskType::SET_DATA) {
    const std::optional<WriteFailure> uncompared = this->level_write_.get_ended(task.ticket);
    if (uncompared.has_value()) {
      this->report_(*uncompared);
    }
    return;
  }
  const PropertyWrite::SetEnd set_end = this->level_write_.set_ended(task.ticket, end, task.dropped);
  if (set_end.failure.has_value()) {
    this->report_(*set_end.failure);
  }
  if (!set_end.read_back) {
    return;
  }
  const uint32_t read_back_ticket = this->parent->add_priority_get_task(TaskTargetType::LEVEL, this->level_id);
  const std::optional<WriteFailure> unread = this->level_write_.read_back_queued(read_back_ticket);
  if (unread.has_value()) {
    this->report_(*unread);
  }
}

void SecTouchFan::report_(WriteFailure failure) {
  ESP_LOGW(TAG, "Fan with property_id %d: write failed, %s", this->level_id, write_failure_name(failure));
#ifdef USE_EVENT
  fire_write_failed(this->write_failed_, failure);
#endif
}

const char *SecTouchFan::mode_option(std::string_view value) {
  if (value == MODE_TEXT_OFF) {
    return MODE_TEXT_OFF;
  }
  const esphome::optional<FanModeEnum::FanMode> preset = FanModeEnum::from_string(value);
  if (!preset.has_value()) {
    return nullptr;
  }
  // FanModeList's names are string literals, so the view is nul-terminated.
  return FanModeEnum::to_string(*preset).data();
}

void SecTouchFan::write_mode(const char *option) {
  // The pair has no fan, so no mode applies.
  if (this->mode_text() == ModeText::NOT_CONNECTED) {
    ESP_LOGW(TAG, "level_id %d is %s: mode %s %s", this->level_id, MODE_TEXT_NOT_CONNECTED, option,
             MODE_NOT_WRITTEN_LOG_SUFFIX);
    return;
  }

  if (std::strcmp(option, MODE_TEXT_OFF) == 0) {
    this->turn_off().perform();
    return;
  }

  this->turn_on().set_preset_mode(option).perform();
}

FanModeEnum::FanMode SecTouchFan::calculate_mode_from_speed(int speed) {
  if (speed < BURST_LEVEL || speed > SLEEP_LEVEL) {
    return FanModeEnum::FanMode::NORMAL;
  }

  if (speed == BURST_LEVEL) {
    return FanModeEnum::FanMode::BURST;
  }

  if (speed == AUTOMATIC_HUMIDITY_LEVEL) {
    return FanModeEnum::FanMode::AUTOMATIC_HUMIDITY;
  }

  if (speed == AUTOMATIC_CO2_LEVEL) {
    return FanModeEnum::FanMode::AUTOMATIC_CO2;
  }

  if (speed == AUTOMATIC_TIME_LEVEL) {
    return FanModeEnum::FanMode::AUTOMATIC_TIME;
  }

  if (speed == SLEEP_LEVEL) {
    return FanModeEnum::FanMode::SLEEP;
  }

  return FanModeEnum::FanMode::NORMAL;
}

void SecTouchFan::update_label_mode() {
  // Mode
  text_sensor::TextSensor *level_text_sensor = this->parent->get_text_sensor(this->level_id).value_or(nullptr);
  if (level_text_sensor == nullptr) {
    ESP_LOGD(TAG, "No text sensor found for level_id %d", this->level_id);
    return;
  }

  switch (this->mode_text()) {
    case ModeText::OFF:
      level_text_sensor->publish_state(MODE_TEXT_OFF);
      return;
    case ModeText::NOT_CONNECTED:
      level_text_sensor->publish_state(MODE_TEXT_NOT_CONNECTED);
      return;
    case ModeText::PRESET:
      break;
  }

  if (!this->has_preset_mode()) {
    level_text_sensor->publish_state(MODE_TEXT_UNKNOWN);
    return;
  }

  level_text_sensor->publish_state(this->get_preset_mode().c_str());
}

// Print method for debugging
void SecTouchFan::dump_config() {
  ESP_LOGCONFIG(TAG, "Level ID: %d, Label ID: %d, Current Fan Level: %d", this->level_id, this->label_id, this->speed);
}

}  // namespace sec_touch
}  // namespace esphome
