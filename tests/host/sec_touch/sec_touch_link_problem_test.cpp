#include <gtest/gtest.h>

#include "common.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/sec_touch/link_problem.h"

namespace esphome::sec_touch::testing {

namespace {

constexpr int ANSWERED_PROPERTY_ID = FAN_LEVEL_IDS[0];

/// The hub's link problem wiring. The timing rules are tests/cpp/test_link_problem's; here every timeout is past the
/// limit unless a test sets one.
class SECTouchLinkProblemTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->hub_.set_uart_parent(&this->uart_);
    this->hub_.set_inter_task_delay(0);
    this->hub_.set_link_problem_after_ms(0);
    this->hub_.set_link_problem_sensor(&this->sensor_);
    LogCapture::instance().clear();
  }

  /// Sends a GET and the panel answers it.
  void answer_a_get() {
    this->hub_.add_discovery_get_task(ANSWERED_PROPERTY_ID);
    this->hub_.loop();
    answer_get_in_flight(this->hub_, this->uart_, ANSWERED_PROPERTY_ID, "2");
  }

  /// Sends a SET and the panel replies to it with `reply`.
  void reply_to_a_set(const std::vector<uint8_t> &reply) {
    this->hub_.add_set_task_latest_wins(TaskTargetType::LEVEL, ANSWERED_PROPERTY_ID, "2");
    this->hub_.loop();
    this->uart_.push_rx(reply);
    this->hub_.loop_times(2);
  }

  FakeUART uart_;
  TestableSECTouch hub_;
  binary_sensor::BinarySensor sensor_;
};

}  // namespace

TEST_F(SECTouchLinkProblemTest, TheSensorIsOffAtSetup) {
  this->hub_.setup();

  ASSERT_TRUE(this->sensor_.has_state());
  EXPECT_FALSE(this->sensor_.state);
  EXPECT_FALSE(this->hub_.status_has_error());
}

TEST_F(SECTouchLinkProblemTest, ATimeoutBeforeTheLimitRaisesNothing) {
  this->hub_.set_link_problem_after_ms(TEST_LINK_PROBLEM_AFTER_MS);
  this->hub_.setup();

  time_out_a_get(this->hub_);

  EXPECT_FALSE(this->hub_.status_has_error());
  EXPECT_FALSE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, ASilentPanelSetsTheErrorStatusAndTheSensor) {
  this->hub_.setup();

  time_out_a_get(this->hub_);

  EXPECT_TRUE(this->hub_.status_has_error());
  EXPECT_TRUE(this->sensor_.state);
  EXPECT_EQ(LogCapture::instance().count(LINK_PROBLEM_RAISED_LOG), 1);
}

TEST_F(SECTouchLinkProblemTest, MoreTimeoutsLogItOnce) {
  this->hub_.setup();

  time_out_a_get(this->hub_);
  time_out_a_get(this->hub_);

  EXPECT_TRUE(this->hub_.status_has_error());
  EXPECT_EQ(LogCapture::instance().count(LINK_PROBLEM_RAISED_LOG), 1);
}

TEST_F(SECTouchLinkProblemTest, AnAnswerClearsTheErrorStatusAndTheSensor) {
  this->hub_.setup();
  time_out_a_get(this->hub_);

  this->answer_a_get();

  EXPECT_FALSE(this->hub_.status_has_error());
  EXPECT_FALSE(this->sensor_.state);
  EXPECT_EQ(LogCapture::instance().count(LINK_PROBLEM_CLEARED_LOG), 1);
}

TEST_F(SECTouchLinkProblemTest, ASetAckClearsIt) {
  this->hub_.setup();
  time_out_a_get(this->hub_);

  this->reply_to_a_set(ack_frame());

  EXPECT_FALSE(this->hub_.status_has_error());
  EXPECT_FALSE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, ANakLeavesItRaised) {
  this->hub_.setup();
  time_out_a_get(this->hub_);

  this->reply_to_a_set(nak_frame());

  EXPECT_TRUE(this->hub_.status_has_error());
  EXPECT_TRUE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, AMalformedReplyLeavesItRaised) {
  this->hub_.setup();
  time_out_a_get(this->hub_);

  this->reply_to_a_set(corrupted_ack());

  EXPECT_TRUE(this->hub_.status_has_error());
  EXPECT_TRUE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, TasksDroppedWhenAScanStartsRaiseNothing) {
  this->hub_.setup();
  this->hub_.add_discovery_get_task(UNANSWERED_PROPERTY_ID);
  this->hub_.add_discovery_get_task(UNANSWERED_PROPERTY_ID);
  this->hub_.loop();

  this->hub_.enter_scan_mode();

  EXPECT_FALSE(this->hub_.status_has_error());
  EXPECT_FALSE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, ATimeoutDuringAScanRaisesNothing) {
  this->hub_.setup();
  this->hub_.enter_scan_mode();

  time_out_a_get(this->hub_);

  EXPECT_FALSE(this->hub_.status_has_error());
}

TEST_F(SECTouchLinkProblemTest, AnAnswerDuringAScanClearsNothing) {
  this->hub_.setup();
  time_out_a_get(this->hub_);
  this->hub_.enter_scan_mode();

  this->answer_a_get();

  EXPECT_TRUE(this->hub_.status_has_error());
  EXPECT_TRUE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, AQueryDroppedWhenAScanEndsRaisesNothingAtTheWatchdog) {
  this->hub_.setup();
  this->hub_.enter_scan_mode();
  this->hub_.add_discovery_get_task(UNANSWERED_PROPERTY_ID);
  this->hub_.loop();
  this->hub_.exit_scan_mode();
  this->hub_.data_task_queue.clear();

  this->hub_.age_task_past_watchdog();
  this->hub_.loop();

  EXPECT_FALSE(this->hub_.status_has_error());
  EXPECT_FALSE(this->sensor_.state);
}

TEST_F(SECTouchLinkProblemTest, ATimeoutAfterAScanRaisesItAgain) {
  this->hub_.setup();
  this->hub_.enter_scan_mode();
  this->hub_.exit_scan_mode();
  this->hub_.data_task_queue.clear();

  time_out_a_get(this->hub_);

  EXPECT_TRUE(this->hub_.status_has_error());
}

TEST_F(SECTouchLinkProblemTest, WithoutTheSensorTheErrorStatusStillShowsIt) {
  this->hub_.set_link_problem_sensor(nullptr);
  this->hub_.setup();

  time_out_a_get(this->hub_);

  EXPECT_TRUE(this->hub_.status_has_error());
}

}  // namespace esphome::sec_touch::testing
