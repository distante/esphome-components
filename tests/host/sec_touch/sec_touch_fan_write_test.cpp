#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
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

/// A fan with its mode select and write_failed event: a write goes through the real fan and hub to a fake bus.
class SecTouchFanWriteTest : public HubOnFakeBusTest {
 protected:
  void SetUp() override {
    HubOnFakeBusTest::SetUp();
    this->hub_.register_fan(LEVEL_ID, &this->fan_);
    this->fan_.setup();
    this->fan_.set_write_failed_event(&this->write_failed_);
    this->mode_select_.traits.set_options({MODE_TEXT_OFF, NORMAL_PRESET_NAME, BURST_NAME});
    this->mode_select_.setup();
    this->write_failed_.add_on_event_callback(
        [this](StringRef type) { this->events_.push_back(std::string(type.c_str())); });
  }

  void write_level(int level) { this->fan_.make_call().set_state(true).set_speed(level).perform(); }

  /// Writes WRITTEN_LEVEL and the panel ACKs its SET. Returns the task the hub sent next.
  std::vector<uint8_t> write_acknowledged() {
    this->write_level(WRITTEN_LEVEL);
    this->send_next_task();
    return this->panel_replies(ack_frame());
  }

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

  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));

  EXPECT_TRUE(this->events_.empty());
  EXPECT_EQ(this->fan_.speed, WRITTEN_LEVEL);
}

TEST_F(SecTouchFanWriteTest, AReadBackOfAnotherLevelFiresNotKeptAndShowsThePanelsLevel) {
  this->write_acknowledged();

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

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

  EXPECT_EQ(this->panel_stays_silent(), get_frame(LEVEL_ID));
  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));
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

TEST_F(SecTouchFanWriteTest, AnOffTheReadBackContradictsFiresNotKept) {
  this->fan_.turn_off().perform();
  ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(OFF_LEVEL)));
  ASSERT_EQ(this->panel_replies(ack_frame()), get_frame(LEVEL_ID));

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

  EXPECT_EQ(this->events_, events({WriteFailure::NOT_KEPT}));
}

TEST_F(SecTouchFanWriteTest, EveryModeSelectOptionIsAModeOption) {
  std::vector<std::string_view> options = FanModeEnum::getStringValues();
  options.push_back(MODE_TEXT_OFF);
  for (std::string_view option : options) {
    const char *resolved = SecTouchFan::mode_option(option);
    ASSERT_NE(resolved, nullptr) << option;
    EXPECT_EQ(std::string_view(resolved), option);
  }
}

TEST_F(SecTouchFanWriteTest, AnythingElseIsNoModeOption) {
  for (std::string_view value : {"", "burst", "Burst ", "Turbo", "off", MODE_TEXT_NOT_CONNECTED}) {
    EXPECT_EQ(SecTouchFan::mode_option(value), nullptr) << value;
  }
}

TEST_F(SecTouchFanWriteTest, WriteModeSetsThePresetsLevel) {
  this->fan_.write_mode(SecTouchFan::mode_option(BURST_NAME));

  EXPECT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(BURST_LEVEL)));
}

TEST_F(SecTouchFanWriteTest, WritingTheCurrentModeAgainSetsThePresetsLevelAgain) {
  for (const auto &[name, level] :
       {std::pair{BURST_NAME, BURST_LEVEL}, std::pair{AUTOMATIC_TIME_NAME, AUTOMATIC_TIME_LEVEL}}) {
    for (int write = 0; write < 2; write++) {
      this->fan_.write_mode(SecTouchFan::mode_option(name));
      ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(level))) << name << " write " << write;
      this->panel_replies(ack_frame());
      this->panel_answers_get(LEVEL_ID, std::to_string(level));
    }
  }
}

TEST_F(SecTouchFanWriteTest, AFanCallWithTheCurrentPresetSetsThePresetsLevelAgain) {
  for (int write = 0; write < 2; write++) {
    this->fan_.turn_on().set_preset_mode(BURST_NAME).perform();
    ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(BURST_LEVEL))) << "write " << write;
    this->panel_replies(ack_frame());
    this->panel_answers_get(LEVEL_ID, std::to_string(BURST_LEVEL));
  }
}

// Passes with or without a re-picked preset's level: it pins split mode's Normal, which keeps the speed either way.
TEST_F(SecTouchFanWriteTest, ReWritingNormalInSplitModeKeepsTheNormalSpeed) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();
  this->panel_replies(ack_frame());
  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));
  ASSERT_EQ(std::string(this->fan_.get_preset_mode().c_str()), NORMAL_PRESET_NAME);

  this->fan_.write_mode(SecTouchFan::mode_option(NORMAL_PRESET_NAME));

  EXPECT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(WRITTEN_LEVEL)));
}

TEST_F(SecTouchFanWriteTest, ReWritingNormalInElevenSpeedModeRestartsAtTheFirstNormalLevel) {
  this->fan_.set_split_mode(false);
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();
  this->panel_replies(ack_frame());
  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));
  ASSERT_EQ(std::string(this->fan_.get_preset_mode().c_str()), NORMAL_PRESET_NAME);

  this->fan_.write_mode(SecTouchFan::mode_option(NORMAL_PRESET_NAME));

  EXPECT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(MIN_NORMAL_LEVEL)));
}

TEST_F(SecTouchFanWriteTest, WriteModeOffTurnsTheFanOff) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();
  this->panel_replies(ack_frame());
  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));

  this->fan_.write_mode(SecTouchFan::mode_option(MODE_TEXT_OFF));

  EXPECT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(OFF_LEVEL)));
  EXPECT_FALSE(this->fan_.state);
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

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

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

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

  EXPECT_TRUE(this->events_.empty());
}

TEST_F(SecTouchFanWriteTest, AnUnansweredReadBackFiresTimeout) {
  this->write_acknowledged();

  this->panel_stays_silent();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

TEST_F(SecTouchFanWriteTest, AfterAnUnansweredReadBackALaterPollIsNoReadBack) {
  this->write_acknowledged();
  this->panel_stays_silent();
  this->hub_.add_recursive_tasks_to_get_queue();
  ASSERT_EQ(this->send_next_task(), get_frame(LEVEL_ID));

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

// The hub skips a read-back answer that comes while a newer SET is queued; that SET gets its own read-back.
TEST_F(SecTouchFanWriteTest, AReadBackSkippedForANewerWriteFiresNothing) {
  this->write_acknowledged();
  this->write_level(OTHER_LEVEL);

  ASSERT_EQ(this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL)),
            concat(ack_frame(), set_frame(LEVEL_ID, std::to_string(OTHER_LEVEL))));
  EXPECT_TRUE(this->events_.empty());

  ASSERT_EQ(this->panel_replies(ack_frame()), get_frame(LEVEL_ID));
  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));
  EXPECT_TRUE(this->events_.empty());
}

TEST_F(SecTouchFanWriteTest, ALevelWriteDroppedByAScanStartFiresTimeoutAndIsNotReadBack) {
  this->write_level(WRITTEN_LEVEL);

  this->hub_.enter_scan_mode();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
  EXPECT_TRUE(this->send_next_task().empty());
}

TEST_F(SecTouchFanWriteTest, ALevelWriteInFlightDroppedByAScanStartFiresTimeoutAndIsNotReadBack) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();

  this->hub_.enter_scan_mode();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
  EXPECT_TRUE(this->panel_replies(ack_frame()).empty());
}

TEST_F(SecTouchFanWriteTest, ALevelWriteInFlightDroppedByAScanStopFiresTimeoutAndIsNotReadBack) {
  this->hub_.enter_scan_mode();
  this->write_level(WRITTEN_LEVEL);
  ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(WRITTEN_LEVEL)));

  this->hub_.exit_scan_mode();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
  this->hub_.age_task_past_watchdog();
  const std::vector<std::vector<uint8_t>> sent = this->drain();
  // Only the level poll the scan's end queues reads the level ID.
  EXPECT_EQ(std::count(sent.begin(), sent.end(), get_frame(LEVEL_ID)), 1);
}

TEST_F(SecTouchFanWriteTest, AReadBackInFlightDroppedByAScanStartFiresTimeout) {
  ASSERT_EQ(this->write_acknowledged(), get_frame(LEVEL_ID));

  this->hub_.enter_scan_mode();

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

// Writes stay allowed during a scan, but the scan takes the read-back's answer: nothing is compared.
TEST_F(SecTouchFanWriteTest, ALevelWriteAckedDuringAScanIsReadBackThenFiresTimeout) {
  this->hub_.enter_scan_mode();
  this->write_level(WRITTEN_LEVEL);
  ASSERT_EQ(this->send_next_task(), set_frame(LEVEL_ID, std::to_string(WRITTEN_LEVEL)));
  ASSERT_EQ(this->panel_replies(ack_frame()), get_frame(LEVEL_ID));

  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));

  EXPECT_EQ(this->events_, events({WriteFailure::TIMEOUT}));
}

TEST_F(SecTouchFanWriteTest, ARefusedLevelWriteWhoseReadBackDiffersFiresOnce) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();
  ASSERT_EQ(this->panel_replies(nak_frame()), get_frame(LEVEL_ID));

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));

  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));
  EXPECT_EQ(this->fan_.speed, OTHER_LEVEL);
}

TEST_F(SecTouchFanWriteTest, ARefusedLevelWriteWhoseReadBackCantBeQueuedFiresOnce) {
  this->hub_.unqueueable_priority_gets.insert(LEVEL_ID);
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();

  this->panel_replies(nak_frame());

  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));
}

TEST_F(SecTouchFanWriteTest, ACorruptedAckLeavesItToTheReadBack) {
  this->write_level(WRITTEN_LEVEL);
  this->send_next_task();

  EXPECT_EQ(this->panel_replies(corrupted_ack()), get_frame(LEVEL_ID));
  EXPECT_TRUE(this->events_.empty());

  this->panel_answers_get(LEVEL_ID, std::to_string(OTHER_LEVEL));
  EXPECT_EQ(this->events_, events({WriteFailure::NOT_KEPT}));
}

TEST_F(SecTouchFanWriteTest, AnOlderSetRefusedInFlightFiresOnceAndTheNewerIsReadBack) {
  this->write_level(OTHER_LEVEL);
  this->send_next_task();
  this->write_level(WRITTEN_LEVEL);

  ASSERT_EQ(this->panel_replies(nak_frame()), set_frame(LEVEL_ID, std::to_string(WRITTEN_LEVEL)));
  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));

  EXPECT_EQ(this->panel_replies(ack_frame()), get_frame(LEVEL_ID));
  this->panel_answers_get(LEVEL_ID, std::to_string(WRITTEN_LEVEL));
  EXPECT_EQ(this->events_, events({WriteFailure::REFUSED}));
}

TEST_F(SecTouchFanWriteTest, AnUnknownReadBackFiresNotKept) {
  this->write_acknowledged();

  this->panel_answers_get(LEVEL_ID, "3x");

  EXPECT_EQ(this->events_, events({WriteFailure::NOT_KEPT}));
}

}  // namespace esphome::sec_touch::testing
