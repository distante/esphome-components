#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "common.h"
#include "esphome/components/sec_touch/fan/sec_touch_fan.h"
#include "esphome/components/sec_touch/fan_level.h"
#include "esphome/components/sec_touch/protocol_ids.h"
#include "esphome/components/sec_touch/select/sec_touch_mode_select.h"
#include "esphome/components/text_sensor/text_sensor.h"

namespace esphome::sec_touch::testing {

namespace {

/// The level property of the fan from issue #54 ('Dachboden').
constexpr int LEVEL_ID = FAN_LEVEL_IDS[4];
constexpr int LABEL_ID = FAN_LABEL_IDS[4];

/// A Home Assistant fan call goes through the real SecTouchFan::control() and comes out as a SET on the bus.
class SecTouchFanTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_inter_task_delay(0);
    this->fan_.setup();
  }

  /// Sends the first queued task to the panel.
  void send_next_task() { this->hub_.loop(); }

  FakeUART uart_;
  TestableSECTouch hub_;
  SecTouchFan fan_{&this->hub_, LEVEL_ID, LABEL_ID};
};

}  // namespace

// Issue #54: Home Assistant sent "State: OFF Speed: 1" to an off fan, and the panel turned it on at level 1.
TEST_F(SecTouchFanTest, OffWithASpeedWritesLevelZeroToAnOffFan) {
  this->fan_.make_call().set_state(false).set_speed(1).perform();
  this->send_next_task();

  EXPECT_EQ(this->uart_.tx, set_frame(LEVEL_ID, std::to_string(OFF_LEVEL)));
  EXPECT_FALSE(this->fan_.state);
}

TEST_F(SecTouchFanTest, OnWithASpeedWritesThatLevel) {
  this->fan_.make_call().set_state(true).set_speed(4).perform();
  this->send_next_task();

  EXPECT_EQ(this->uart_.tx, set_frame(LEVEL_ID, "4"));
  EXPECT_TRUE(this->fan_.state);
  EXPECT_EQ(this->fan_.speed, 4);
}

TEST_F(SecTouchFanTest, OffersTheNormalLevelsAsSpeeds) {
  EXPECT_EQ(this->fan_.get_traits().supported_speed_count(), MAX_NORMAL_LEVEL);
}

TEST_F(SecTouchFanTest, SplitBurstWritesItsLevelAndShowsTheSliderAtMax) {
  this->fan_.state = true;
  this->fan_.speed = 3;

  this->fan_.make_call().set_preset_mode(BURST_NAME).perform();
  this->send_next_task();

  EXPECT_EQ(this->uart_.tx, set_frame(LEVEL_ID, std::to_string(BURST_LEVEL)));
  EXPECT_EQ(this->fan_.speed, MAX_NORMAL_LEVEL);
  EXPECT_EQ(std::string(this->fan_.get_preset_mode().c_str()), BURST_NAME);
}

// Without waiting for the panel's echo, a plain speed puts a special preset back to Normal.
TEST_F(SecTouchFanTest, ASpeedAfterAPresetPutsThePresetBackToNormal) {
  this->fan_.state = true;
  this->fan_.speed = 3;
  this->fan_.make_call().set_preset_mode(SLEEP_NAME).perform();

  this->fan_.make_call().set_speed(2).perform();

  EXPECT_EQ(std::string(this->fan_.get_preset_mode().c_str()), NORMAL_PRESET_NAME);
  EXPECT_EQ(this->fan_.speed, 2);
}

namespace {

/// A normal level and a label the panel sends before an unknown value.
constexpr int GOOD_LEVEL = 3;
constexpr int GOOD_LABEL = 35;

/// The fan with its mode text, mode select and label text, fed by the panel's answers.
class SecTouchFanValueTest : public SecTouchFanTest {
 protected:
  void SetUp() override {
    SecTouchFanTest::SetUp();
    this->hub_.register_text_sensor(LEVEL_ID, &this->mode_text_);
    this->hub_.register_text_sensor(LABEL_ID, &this->label_text_);
    this->hub_.register_fan(LEVEL_ID, &this->fan_);
    this->mode_select_.traits.set_options({MODE_TEXT_OFF, NORMAL_PRESET_NAME});
    this->mode_select_.setup();
    this->fan_.add_on_state_callback([this]() { this->fan_publishes_++; });
    LogCapture::instance().clear();
  }

  void panel_answers(int property_id, const std::string &raw) {
    this->send_next_task();
    answer_get_in_flight(this->hub_, this->uart_, property_id, raw);
  }

  void panel_answers_level(const std::string &raw) {
    this->hub_.add_recursive_tasks_to_get_queue();
    this->panel_answers(LEVEL_ID, raw);
  }

  void panel_answers_label(const std::string &raw) {
    this->hub_.add_manual_tasks_to_queue();
    this->panel_answers(LABEL_ID, raw);
  }

  void expect_on_at_the_good_level() {
    EXPECT_TRUE(this->fan_.state);
    EXPECT_EQ(this->fan_.speed, GOOD_LEVEL);
    EXPECT_EQ(this->mode_text_.get_state(), NORMAL_PRESET_NAME);
    EXPECT_EQ(std::string(this->mode_select_.current_option()), NORMAL_PRESET_NAME);
  }

  text_sensor::TextSensor mode_text_;
  text_sensor::TextSensor label_text_;
  SecTouchModeSelect mode_select_{&this->hub_, LEVEL_ID};
  int fan_publishes_{0};
};

class SecTouchFanUnknownLevelTest : public SecTouchFanValueTest, public ::testing::WithParamInterface<const char *> {};
class SecTouchFanUnknownLabelTest : public SecTouchFanValueTest, public ::testing::WithParamInterface<std::string> {};

}  // namespace

TEST_P(SecTouchFanUnknownLevelTest, KeepsTheLastGoodLevelAndWarns) {
  this->panel_answers_level(std::to_string(GOOD_LEVEL));
  ASSERT_NO_FATAL_FAILURE(this->expect_on_at_the_good_level());
  const int publishes = this->fan_publishes_;
  LogCapture::instance().clear();

  this->panel_answers_level(GetParam());

  this->expect_on_at_the_good_level();
  EXPECT_EQ(this->fan_publishes_, publishes);
  EXPECT_EQ(LogCapture::instance().count(UNKNOWN_VALUE_LOG_SUFFIX), 1);
}

INSTANTIATE_TEST_SUITE_P(UnknownLevels, SecTouchFanUnknownLevelTest, ::testing::Values("abc", "", "3x", "37", "-1"));

TEST_F(SecTouchFanValueTest, ElevenSpeedModeOffersEveryLevelAndShowsASpecialLevelAsTheSpeed) {
  this->fan_.set_split_mode(false);

  this->panel_answers_level(std::to_string(SLEEP_LEVEL));

  EXPECT_EQ(this->fan_.get_traits().supported_speed_count(), MAX_LEVEL);
  EXPECT_TRUE(this->fan_.state);
  EXPECT_EQ(this->fan_.speed, SLEEP_LEVEL);
}

TEST_F(SecTouchFanValueTest, ANotConnectedPairShowsNotConnectedWithTheFanOff) {
  this->panel_answers_level(std::to_string(GOOD_LEVEL));

  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));

  EXPECT_FALSE(this->fan_.state);
  EXPECT_EQ(this->mode_text_.get_state(), MODE_TEXT_NOT_CONNECTED);
  EXPECT_FALSE(this->mode_select_.has_state());
}

TEST_F(SecTouchFanValueTest, WhileNotConnectedTheModeSelectWritesNothing) {
  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));
  this->uart_.tx.clear();
  LogCapture::instance().clear();

  this->mode_select_.make_call().set_option(NORMAL_PRESET_NAME).perform();
  this->send_next_task();

  EXPECT_TRUE(this->uart_.tx.empty());
  EXPECT_FALSE(this->fan_.state);
  EXPECT_FALSE(this->mode_select_.has_state());
  EXPECT_EQ(LogCapture::instance().count(MODE_NOT_WRITTEN_LOG_SUFFIX), 1);
}

TEST_F(SecTouchFanValueTest, WhileNotConnectedWriteModeWritesNothing) {
  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));
  this->uart_.tx.clear();
  LogCapture::instance().clear();

  this->fan_.write_mode(SecTouchFan::mode_option(BURST_NAME));
  this->send_next_task();

  EXPECT_TRUE(this->uart_.tx.empty());
  EXPECT_FALSE(this->fan_.state);
  EXPECT_EQ(LogCapture::instance().count(MODE_NOT_WRITTEN_LOG_SUFFIX), 1);
}

TEST_F(SecTouchFanValueTest, TheModeSelectShowsAgainOnceThePairHasAFan) {
  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));

  this->panel_answers_level(std::to_string(GOOD_LEVEL));

  this->expect_on_at_the_good_level();
}

TEST_F(SecTouchFanValueTest, ANotConnectedPairThatTurnsOffShowsOff) {
  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));

  this->panel_answers_level(std::to_string(OFF_LEVEL));

  EXPECT_FALSE(this->fan_.state);
  EXPECT_EQ(this->mode_text_.get_state(), MODE_TEXT_OFF);
  EXPECT_EQ(std::string(this->mode_select_.current_option()), MODE_TEXT_OFF);
}

TEST_F(SecTouchFanValueTest, AnOffPairThatWasNotConnectedShowsOffAgain) {
  this->panel_answers_level(std::to_string(OFF_LEVEL));
  this->panel_answers_level(std::to_string(NOT_CONNECTED_LEVEL));

  this->panel_answers_level(std::to_string(OFF_LEVEL));

  EXPECT_FALSE(this->fan_.state);
  EXPECT_EQ(this->mode_text_.get_state(), MODE_TEXT_OFF);
  EXPECT_EQ(std::string(this->mode_select_.current_option()), MODE_TEXT_OFF);
}

TEST_P(SecTouchFanUnknownLabelTest, KeepsTheLastGoodLabelAndWarns) {
  this->panel_answers_label(std::to_string(GOOD_LABEL));
  ASSERT_EQ(this->label_text_.get_state(), label_name(GOOD_LABEL));
  LogCapture::instance().clear();

  this->panel_answers_label(GetParam());

  EXPECT_EQ(this->label_text_.get_state(), label_name(GOOD_LABEL));
  EXPECT_EQ(LogCapture::instance().count(UNKNOWN_VALUE_LOG_SUFFIX), 1);
}

INSTANTIATE_TEST_SUITE_P(UnknownLabels, SecTouchFanUnknownLabelTest,
                         ::testing::Values(std::string("abc"), std::string(""), std::to_string(NAME_MAPPING_COUNT)));

}  // namespace esphome::sec_touch::testing
