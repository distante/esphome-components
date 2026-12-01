#include <gtest/gtest.h>

#include "sec_touch/link_problem.h"
#include "sec_touch/time_units.h"

using esphome::sec_touch::LinkProblemChange;
using esphome::sec_touch::LinkProblemTracker;
using esphome::sec_touch::MS_PER_S;
using esphome::sec_touch::TaskEnd;

namespace {

constexpr uint32_t AFTER_MS = 30 * MS_PER_S;
constexpr bool NOT_DROPPED = false;
constexpr bool DROPPED = true;

/// Seconds after setup, as a millis() reading. Setup is at a nonzero reading, as on the device.
constexpr uint32_t SETUP_MS = 5 * MS_PER_S;
constexpr uint32_t at(uint32_t seconds) { return SETUP_MS + seconds * MS_PER_S; }

class LinkProblemTrackerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    this->tracker_.set_after_ms(AFTER_MS);
    this->tracker_.start(at(0));
  }

  LinkProblemChange timeout_at(uint32_t seconds) {
    return this->tracker_.record(TaskEnd::TASK_END_TIMEOUT, NOT_DROPPED, at(seconds));
  }
  LinkProblemChange answer_at(uint32_t seconds) {
    return this->tracker_.record(TaskEnd::TASK_END_ANSWERED, NOT_DROPPED, at(seconds));
  }
  void raise_at(uint32_t seconds) { ASSERT_EQ(this->timeout_at(seconds), LinkProblemChange::LINK_PROBLEM_RAISED); }

  LinkProblemTracker tracker_;
};

}  // namespace

TEST_F(LinkProblemTrackerTest, NoProblemAtSetup) { EXPECT_FALSE(this->tracker_.is_raised()); }

TEST_F(LinkProblemTrackerTest, TimeoutsBeforeTheLimitDoNotRaiseIt) {
  EXPECT_EQ(this->timeout_at(10), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->timeout_at(20), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->timeout_at(29), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_FALSE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, ATimeoutPastTheLimitRaisesIt) {
  this->timeout_at(10);
  this->timeout_at(20);
  this->timeout_at(29);

  EXPECT_EQ(this->timeout_at(31), LinkProblemChange::LINK_PROBLEM_RAISED);
  EXPECT_TRUE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, ATimeoutExactlyAtTheLimitRaisesIt) {
  EXPECT_EQ(this->timeout_at(30), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST_F(LinkProblemTrackerTest, NoTimeoutNoProblem) {
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_NAK, NOT_DROPPED, at(100)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_FALSE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, ARaisedProblemIsRaisedOnlyOnce) {
  this->raise_at(31);

  EXPECT_EQ(this->timeout_at(40), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_TRUE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, AnAnswerClearsItOnce) {
  this->raise_at(31);

  EXPECT_EQ(this->answer_at(32), LinkProblemChange::LINK_PROBLEM_CLEARED);
  EXPECT_FALSE(this->tracker_.is_raised());
  EXPECT_EQ(this->answer_at(33), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
}

TEST_F(LinkProblemTrackerTest, AnAnswerRestartsTheClock) {
  this->answer_at(20);

  EXPECT_EQ(this->timeout_at(49), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->timeout_at(50), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST_F(LinkProblemTrackerTest, ANakOrAMalformedReplyNeitherRaisesNorClearsIt) {
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_NAK, NOT_DROPPED, at(31)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_MALFORMED, NOT_DROPPED, at(32)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_FALSE(this->tracker_.is_raised());

  this->raise_at(33);
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_NAK, NOT_DROPPED, at(34)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_MALFORMED, NOT_DROPPED, at(35)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_TRUE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, ANakOrAMalformedReplyDoesNotRestartTheClock) {
  this->tracker_.record(TaskEnd::TASK_END_NAK, NOT_DROPPED, at(20));
  this->tracker_.record(TaskEnd::TASK_END_MALFORMED, NOT_DROPPED, at(25));

  EXPECT_EQ(this->timeout_at(30), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST_F(LinkProblemTrackerTest, ADroppedTaskNeverRaisesIt) {
  EXPECT_EQ(this->tracker_.record(TaskEnd::TASK_END_TIMEOUT, DROPPED, at(100)),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_FALSE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, ScanTimeIsLeftOutOfTheAge) {
  this->tracker_.begin_scan(at(10));
  this->tracker_.end_scan(at(310));

  EXPECT_EQ(this->timeout_at(320), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->timeout_at(331), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST_F(LinkProblemTrackerTest, NothingRaisesItDuringAScan) {
  this->tracker_.begin_scan(at(10));

  EXPECT_EQ(this->timeout_at(100), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_FALSE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, NothingClearsItDuringAScan) {
  this->raise_at(31);
  this->tracker_.begin_scan(at(40));

  EXPECT_EQ(this->answer_at(50), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_TRUE(this->tracker_.is_raised());
}

TEST_F(LinkProblemTrackerTest, AnAnswerDuringAScanDoesNotRestartTheClock) {
  this->tracker_.begin_scan(at(20));
  this->answer_at(25);
  this->tracker_.end_scan(at(30));

  EXPECT_EQ(this->timeout_at(40), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST_F(LinkProblemTrackerTest, ASecondBeginOrEndOfAScanChangesNothing) {
  this->tracker_.begin_scan(at(10));
  this->tracker_.begin_scan(at(200));
  this->tracker_.end_scan(at(310));
  this->tracker_.end_scan(at(320));

  EXPECT_EQ(this->timeout_at(329), LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(this->timeout_at(330), LinkProblemChange::LINK_PROBLEM_RAISED);
}

TEST(LinkProblemTrackerClock, TheAgeSurvivesMillisWrappingAround) {
  LinkProblemTracker tracker;
  tracker.set_after_ms(AFTER_MS);
  const uint32_t setup = UINT32_MAX - 10 * MS_PER_S;
  tracker.start(setup);

  EXPECT_EQ(tracker.record(TaskEnd::TASK_END_TIMEOUT, NOT_DROPPED, setup + 29 * MS_PER_S),
            LinkProblemChange::LINK_PROBLEM_UNCHANGED);
  EXPECT_EQ(tracker.record(TaskEnd::TASK_END_TIMEOUT, NOT_DROPPED, setup + 31 * MS_PER_S),
            LinkProblemChange::LINK_PROBLEM_RAISED);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
