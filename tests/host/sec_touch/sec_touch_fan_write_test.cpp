#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "common.h"
#include "esphome/components/sec_touch/fan/sec_touch_fan.h"
#include "esphome/components/sec_touch/fan_level.h"
#include "esphome/components/sec_touch/property_write.h"
#include "esphome/components/sec_touch/protocol_ids.h"
#include "esphome/components/sec_touch/select/sec_touch_mode_select.h"
#include "esphome/components/sec_touch/write_failed_event.h"

namespace esphome::sec_touch::testing {

namespace {

constexpr int LEVEL_ID = FAN_LEVEL_IDS[1];
constexpr int LABEL_ID = FAN_LABEL_IDS[1];
constexpr int WRITTEN_LEVEL = 4;
constexpr int OTHER_LEVEL = 2;

std::vector<std::string> events(std::initializer_list<WriteFailure> failures) {
  std::vector<std::string> names;
  for (WriteFailure failure : failures) {
    names.emplace_back(write_failure_name(failure));
  }
  return names;
}

/// A fan with its mode select and write_failed event: a write goes through the real fan and hub to a fake bus.
class SecTouchFanWriteTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_inter_task_delay(0);
    this->hub_.register_fan(LEVEL_ID, &this->fan_);
    this->fan_.setup();
    this->fan_.set_write_failed_event(&this->write_failed_);
    this->mode_select_.traits.set_options({MODE_TEXT_OFF, NORMAL_PRESET_NAME, BURST_NAME});
    this->mode_select_.setup();
    this->write_failed_.add_on_event_callback(
        [this](StringRef type) { this->events_.push_back(std::string(type.c_str())); });
  }

  void write_level(int level) { this->fan_.make_call().set_state(true).set_speed(level).perform(); }

  /// Sends the first queued task. Returns what went out: that request.
  std::vector<uint8_t> send_next_task() {
    this->uart_.tx.clear();
    this->hub_.loop();
    return this->uart_.tx;
  }

  /// The panel answers the task in flight with `reply`. Returns what the hub sent meanwhile.
  std::vector<uint8_t> panel_replies(const std::vector<uint8_t> &reply) {
    this->uart_.tx.clear();
    this->uart_.push_rx(reply);
    this->hub_.loop_times(3);
    return this->uart_.tx;
  }

  std::vector<uint8_t> panel_answers_level(int level) {
    return this->panel_replies(concat(ack_frame(), data_frame(LEVEL_ID, std::to_string(level))));
  }

  /// The task in flight gets no answer. Returns the next task the hub sent.
  std::vector<uint8_t> panel_stays_silent() {
    this->uart_.tx.clear();
    this->hub_.age_task_past_watchdog();
    this->hub_.loop_times(2);
    return this->uart_.tx;
  }

  /// Writes WRITTEN_LEVEL and the panel ACKs its SET. Returns the task the hub sent next.
  std::vector<uint8_t> write_acknowledged() {
    this->write_level(WRITTEN_LEVEL);
    this->send_next_task();
    return this->panel_replies(ack_frame());
  }

  FakeUART uart_;
  TestableSECTouch hub_;
  SecTouchFan fan_{&this->hub_, LEVEL_ID, LABEL_ID};
  SecTouchModeSelect mode_select_{&this->hub_, LEVEL_ID};
  WriteFailedEvent write_failed_;
  std::vector<std::string> events_;
};

}  // namespace

TEST_F(SecTouchFanWriteTest, AnAcknowledgedLevelWriteReadsTheLevelBack) {
  EXPECT_EQ(this->write_acknowledged(), get_frame(LEVEL_ID));
}

TEST_F(SecTouchFanWriteTest, AReadBackOfTheWrittenLevelFiresNothing) {
  this->write_acknowledged();

  this->panel_answers_level(WRITTEN_LEVEL);

  EXPECT_TRUE(this->events_.empty());
  EXPECT_EQ(this->fan_.speed, WRITTEN_LEVEL);
}

TEST_F(SecTouchFanWriteTest, AReadBackOfAnotherLevelFiresNotKeptAndShowsThePanelsLevel) {
  this->write_acknowledged();

  this->panel_answers_level(OTHER_LEVEL);

  EXPECT_EQ(this->events_, events({WriteFailure::NOT_KEPT}));
  EXPECT_EQ(this->fan_.speed, OTHER_LEVEL);
}

TEST_F(SecTouchFanWriteTest, ARefusedLevelWriteFiresRefused) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();

  this->panel_replies(nak_frame());

  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));
}

TEST_F(SecTouchFanWriteTest, AnUnansweredLevelWriteFiresTimeout) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();

  this->panel_stays_silent();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

TEST_F(SecTouchFanWriteTest, ALevelWriteThatCantBeQueuedFiresTimeout) {
  this->hub_.unqueueable_sets.insert(LEVEL_ID);

  this->write_level(WRITTEN_LEVEL);

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

TEST_F(SecTouchFanWriteTest, AReadBackThatCantBeQueuedFiresTimeout) {
  this->hub_.unqueueable_priority_gets.insert(LEVEL_ID);

  this->write_acknowledged();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

TEST_F(SecTouchFanWriteTest, ARefusedModeWriteFiresRefused) {
  this->mode_select_.make_call().set_option(BURST_NAME).perform();
  ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(BURST_LEVEL)));

  this->panel_replies(nak_frame());

  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));
}

TEST_F(SecTouchFanWriteTest, AModeWriteTheReadBackContradictsFiresNotKept) {
  this->mode_select_.make_call().set_option(BURST_NAME).perform();
  this->send_next_task();
  this->panel_replies(ack_frame());

  this->panel_answers_level(OTHER_LEVEL);

  EXPECT_EQ(this->events_, events({WriteFailure::NOT_KEPT}));
}

TEST_F(SecTouchFanWriteTest, WritesQueuedBeforeTheFirstGoesOutSendOnlyTheLatestLevel) {
  this->write_level(OTHER_LEVEL);
  this->write_level(WRITTEN_LEVEL);

  EXPECT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(WRITTEN_LEVEL)));
  EXPECT_EQ(this->panel_replies(ack_frame()), get_frame(LEVEL_ID));
}

TEST_F(SecTouchFanWriteTest, AnAnswerFromBeforeTheWriteIsNoReadBack) {
  this->hub_.add_recursive_tasks_to_get_queue();
  this->send_next_task();
  this->write_level(WRITTEN_LEVEL);

  this->panel_answers_level(OTHER_LEVEL);

  EXPECT_TRUE(this->events_.empty());
}

TEST_F(SecTouchFanWriteTest, AfterAnUnansweredReadBackALaterPollIsNoReadBack) {
  this->write_acknowledged();
  this->panel_stays_silent();
  this->hub_.add_recursive_tasks_to_get_queue();
  ASSERT_EQ(this->send_next_task(), get_frame(LEVEL_ID));

  this->panel_answers_level(OTHER_LEVEL);

  EXPECT_TRUE(this->events_.empty());
}

}  // namespace esphome::sec_touch::testing
