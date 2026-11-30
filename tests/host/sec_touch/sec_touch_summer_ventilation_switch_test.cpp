#include <gtest/gtest.h>

#include <string>

#include "common.h"
#include "esphome/components/sec_touch/protocol_ids.h"
#include "esphome/components/sec_touch/switch/sec_touch_summer_ventilation_switch.h"

namespace esphome::sec_touch::testing {

namespace {

/// The summer ventilation switch, fed by the panel's answers to the global settings poll.
class SummerVentilationSwitchTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_inter_task_delay(0);
    this->switch_.add_on_state_callback([this](bool) { this->publishes_++; });
    LogCapture::instance().clear();
  }

  void panel_answers(const std::string &raw) {
    this->hub_.add_global_setting_tasks_to_queue();
    this->hub_.loop();
    this->uart_.push_rx(concat(ack_frame(), data_frame(SUMMER_VENTILATION_PROPERTY_ID, raw)));
    this->hub_.loop_times(3);
  }

  FakeUART uart_;
  TestableSECTouch hub_;
  SecTouchSummerVentilationSwitch switch_{&this->hub_};
  int publishes_{0};
};

class SummerVentilationUnknownValueTest : public SummerVentilationSwitchTest,
                                          public ::testing::WithParamInterface<const char *> {};

}  // namespace

TEST_F(SummerVentilationSwitchTest, ReadsOnAndOff) {
  this->panel_answers(SUMMER_VENTILATION_ON);
  ASSERT_TRUE(this->switch_.has_state());
  EXPECT_TRUE(this->switch_.state);

  this->panel_answers(SUMMER_VENTILATION_OFF);
  EXPECT_FALSE(this->switch_.state);
}

TEST_P(SummerVentilationUnknownValueTest, KeepsTheLastGoodStateAndWarns) {
  this->panel_answers(SUMMER_VENTILATION_OFF);
  const int publishes = this->publishes_;
  LogCapture::instance().clear();

  this->panel_answers(GetParam());

  EXPECT_FALSE(this->switch_.state);
  EXPECT_EQ(this->publishes_, publishes);
  EXPECT_EQ(LogCapture::instance().count(UNKNOWN_VALUE_LOG_SUFFIX), 1);
}

TEST_P(SummerVentilationUnknownValueTest, BeforeAGoodValueLeavesTheSwitchWithoutState) {
  this->panel_answers(GetParam());

  EXPECT_FALSE(this->switch_.has_state());
}

INSTANTIATE_TEST_SUITE_P(UnknownValues, SummerVentilationUnknownValueTest, ::testing::Values("0B00", "abc", "", "0"));

}  // namespace esphome::sec_touch::testing
