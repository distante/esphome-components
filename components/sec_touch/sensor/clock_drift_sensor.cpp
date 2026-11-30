#include "clock_drift_sensor.h"
#ifdef USE_TIME

#include <utility>
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "../time_program_codec.h"
#include "../time_units.h"

namespace esphome {
namespace sec_touch {

static const char *const TAG = "sec_touch.clock";

void SecTouchClockDriftSensor::setup() {
  // The hub polls the date right before the clock, whatever the registration order, so each clock reading follows
  // the date it belongs to.
  this->parent_->register_global_setting_string_listener(DATE_PROPERTY_ID, [this](int id, const std::string &date) {
    this->panel_date_ = parse_panel_date(date);
    this->panel_date_ms_ = millis();
    if (!this->panel_date_.has_value()) {
      log_unknown_value(TAG, id, date);
    }
  });
  this->parent_->register_global_setting_string_listener(
      CLOCK_PROPERTY_ID, [this](int id, const std::string &clock) { this->on_panel_clock_(id, clock); });
}

void SecTouchClockDriftSensor::dump_config() { LOG_SENSOR("", "SEC-Touch Clock Drift", this); }

void SecTouchClockDriftSensor::on_panel_clock_(int id, const std::string &clock) {
  // Use each date reading once: if it timed out, a stale date must not be paired with a fresh clock.
  const std::optional<PanelDate> date = std::exchange(this->panel_date_, std::nullopt);

  const std::optional<SwitchTimeTime> time = parse_switch_time_time(clock);
  if (!time.has_value()) {
    log_unknown_value(TAG, id, clock);
    return;
  }

  ESPTime now = this->time_->now();
  if (!now.is_valid()) {
    ESP_LOGD(TAG, "Time source not synced yet, skipping drift");
    return;
  }

  if (!date.has_value()) {
    ESP_LOGD(TAG, "No panel date for this clock reading, skipping drift");
    return;
  }

  // If the panel passed midnight since the date was read, that date is still yesterday's.
  // Rounded up, so a reading right at the boundary is skipped too.
  uint32_t since_date_s = (millis() - this->panel_date_ms_) / MS_PER_S + 1;
  if (static_cast<uint32_t>(time->hour * SECONDS_PER_HOUR + time->minute * SECONDS_PER_MINUTE + time->second) <
      since_date_s) {
    ESP_LOGD(TAG, "Panel clock just passed midnight, skipping drift");
    return;
  }

  ESPTime panel{};
  panel.year = 2000 + date->year;
  panel.month = date->month;
  panel.day_of_month = date->day;
  panel.hour = time->hour;
  panel.minute = time->minute;
  panel.second = time->second;
  panel.recalc_timestamp_local();
  if (panel.timestamp == -1) {
    ESP_LOGW(TAG, "Invalid panel date %02d.%02d.%02d with clock '%s', keeping the last drift", date->day, date->month,
             date->year, clock.c_str());
    return;
  }

  this->publish_state(panel.timestamp - now.timestamp);
}

}  // namespace sec_touch
}  // namespace esphome

#endif  // USE_TIME
