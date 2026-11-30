#include <gtest/gtest.h>

#include <ctime>
#include <ostream>
#include <string>

#include "common.h"
#include "esphome/components/sec_touch/protocol_ids.h"
#include "esphome/components/sec_touch/sensor/clock_drift_sensor.h"
#include "esphome/components/time/real_time_clock.h"

namespace esphome::sec_touch::testing {

namespace {

/// 2027-01-15 08:00:00 UTC: far from midnight, so a reading never looks like one taken across it.
constexpr time_t NOW = 1800000000;
/// How far the panel clock runs ahead in the good readings.
constexpr int DRIFT_S = 30;

/// A synced time source that always reads NOW.
class FixedClock : public time::RealTimeClock {
 public:
  time_t timestamp_now() override { return NOW; }
  void update() override {}
};

std::string panel_text(time_t at, const char *format) {
  char text[16];
  ESPTime::from_epoch_local(at).strftime(text, sizeof(text), format);
  return text;
}

const std::string GOOD_DATE = panel_text(NOW + DRIFT_S, "%d.%m.%y");
const std::string GOOD_CLOCK = panel_text(NOW + DRIFT_S, "%H:%M:%S");

/// The clock drift sensor, fed by the panel's answers to the global settings poll.
class ClockDriftSensorTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_inter_task_delay(0);
    this->sensor_.set_parent(&this->hub_);
    this->sensor_.set_time(&this->clock_);
    this->sensor_.setup();
    this->sensor_.add_on_state_callback([this](float) { this->publishes_++; });
    LogCapture::instance().clear();
  }

  void panel_answers(int property_id, const std::string &raw) {
    this->hub_.loop();
    this->uart_.push_rx(concat(ack_frame(), data_frame(property_id, raw)));
    this->hub_.loop_times(3);
  }

  /// One global settings poll: the date, then the clock.
  void panel_answers_poll(const std::string &date, const std::string &clock) {
    this->hub_.add_global_setting_tasks_to_queue();
    this->panel_answers(DATE_PROPERTY_ID, date);
    this->panel_answers(CLOCK_PROPERTY_ID, clock);
  }

  FakeUART uart_;
  TestableSECTouch hub_;
  FixedClock clock_;
  SecTouchClockDriftSensor sensor_;
  int publishes_{0};
};

struct UnknownReading {
  const char *name;
  std::string date;
  std::string clock;
};

void PrintTo(const UnknownReading &reading, std::ostream *os) {
  *os << reading.name << " ('" << reading.date << "' '" << reading.clock << "')";
}

class ClockDriftUnknownValueTest : public ClockDriftSensorTest, public ::testing::WithParamInterface<UnknownReading> {};

}  // namespace

TEST_F(ClockDriftSensorTest, PublishesHowFarThePanelClockIsAhead) {
  this->panel_answers_poll(GOOD_DATE, GOOD_CLOCK);

  ASSERT_TRUE(this->sensor_.has_state());
  EXPECT_EQ(this->sensor_.state, DRIFT_S);
}

TEST_P(ClockDriftUnknownValueTest, KeepsTheLastDriftAndWarns) {
  this->panel_answers_poll(GOOD_DATE, GOOD_CLOCK);
  const int publishes = this->publishes_;
  LogCapture::instance().clear();

  this->panel_answers_poll(GetParam().date, GetParam().clock);

  EXPECT_EQ(this->sensor_.state, DRIFT_S);
  EXPECT_EQ(this->publishes_, publishes);
  EXPECT_EQ(LogCapture::instance().count(UNKNOWN_VALUE_LOG_SUFFIX), 1);
}

TEST_P(ClockDriftUnknownValueTest, BeforeAGoodReadingLeavesTheSensorWithoutState) {
  this->panel_answers_poll(GetParam().date, GetParam().clock);

  EXPECT_FALSE(this->sensor_.has_state());
}

TEST_F(ClockDriftSensorTest, ADateItsMonthLacksKeepsTheLastDrift) {
  this->panel_answers_poll(GOOD_DATE, GOOD_CLOCK);
  const int publishes = this->publishes_;

  this->panel_answers_poll("31.02.27", GOOD_CLOCK);

  EXPECT_EQ(this->sensor_.state, DRIFT_S);
  EXPECT_EQ(this->publishes_, publishes);
}

INSTANTIATE_TEST_SUITE_P(UnknownReadings, ClockDriftUnknownValueTest,
                         ::testing::Values(UnknownReading{"ClockWithTrailingJunk", GOOD_DATE, GOOD_CLOCK + "zz"},
                                           UnknownReading{"DateWithTrailingJunk", GOOD_DATE + "zz", GOOD_CLOCK},
                                           UnknownReading{"ClockNotATime", GOOD_DATE, "ab:cd:ef"},
                                           UnknownReading{"DateNotADate", "ab.cd.ef", GOOD_CLOCK}),
                         [](const ::testing::TestParamInfo<UnknownReading> &info) { return info.param.name; });

}  // namespace esphome::sec_touch::testing
