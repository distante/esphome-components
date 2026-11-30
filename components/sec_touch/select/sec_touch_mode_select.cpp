#include "sec_touch_mode_select.h"
#include "../fan/sec_touch_fan.h"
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
      this->publish_state(MODE_TEXT_NOT_CONNECTED);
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

void SecTouchModeSelect::control(const std::string &value) {
  if (this->fan_ == nullptr) {
    ESP_LOGW(TAG, "control(%s) called but no fan resolved", value.c_str());
    return;
  }

  // Not Connected is what the panel reports for an empty slot, not a mode to set: the select shows what it showed.
  if (value == MODE_TEXT_NOT_CONNECTED) {
    ESP_LOGW(TAG, "%s is not a mode to set for level_id %d", MODE_TEXT_NOT_CONNECTED, this->level_id_);
    this->sync_from_fan_();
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
