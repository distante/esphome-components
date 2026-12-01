#include "sec_touch_mode_select.h"
#include "../fan/sec_touch_fan.h"
#include "esphome/core/controller_registry.h"
#include "esphome/core/log.h"

namespace esphome {
namespace sec_touch {

const char *const SecTouchModeSelect::TAG = "sec_touch.mode_select";

SecTouchModeSelect::SecTouchModeSelect(SECTouchComponent *parent, int level_id)
    : parent_(parent), level_id_(level_id) {}

void SecTouchModeSelect::setup() {
  this->fan_ = this->parent_->get_fan(this->level_id_).value_or(nullptr);
  if (this->fan_ == nullptr) {
    ESP_LOGE(TAG, "No fan registered for level_id %d - select cannot operate", this->level_id_);
    this->mark_failed();
    return;
  }

  this->fan_->add_on_state_callback([this]() { this->sync_from_fan_(); });
  this->sync_from_fan_();
}

void SecTouchModeSelect::sync_from_fan_() {
  if (this->fan_ == nullptr) {
    return;
  }

  switch (this->fan_->mode_text()) {
    case ModeText::OFF:
      this->publish_state(MODE_TEXT_OFF);
      return;
    case ModeText::NOT_CONNECTED:
      this->clear_state_();
      return;
    case ModeText::PRESET:
      break;
  }

  auto preset = this->fan_->get_preset_mode();
  if (preset.empty()) {
    return;
  }

  this->publish_state(preset);
}

void SecTouchModeSelect::clear_state_() {
  if (!this->has_state()) {
    return;
  }
  this->set_has_state(false);
#if defined(USE_CONTROLLER_REGISTRY)
  ControllerRegistry::notify_select_update(this);
#endif
}

void SecTouchModeSelect::control(const std::string &value) {
  if (this->fan_ == nullptr) {
    ESP_LOGW(TAG, "control(%s) called but no fan resolved", value.c_str());
    return;
  }

  // The pair has no fan, so no mode applies.
  if (this->fan_->mode_text() == ModeText::NOT_CONNECTED) {
    ESP_LOGW(TAG, "level_id %d is %s: mode %s %s", this->level_id_, MODE_TEXT_NOT_CONNECTED, value.c_str(),
             MODE_NOT_WRITTEN_LOG_SUFFIX);
    return;
  }

  if (value == MODE_TEXT_OFF) {
    this->fan_->turn_off().perform();
    return;
  }

  this->fan_->turn_on().set_preset_mode(value).perform();
}

void SecTouchModeSelect::dump_config() {
  ESP_LOGCONFIG(TAG, "SEC-Touch Mode Select:");
  ESP_LOGCONFIG(TAG, "  Level ID: %d", this->level_id_);
  ESP_LOGCONFIG(TAG, "  Fan resolved: %s", this->fan_ != nullptr ? "yes" : "no");
}

}  // namespace sec_touch
}  // namespace esphome
