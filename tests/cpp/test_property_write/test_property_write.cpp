#include <gtest/gtest.h>

#include <string>

#include "sec_touch/property_write.h"

using esphome::sec_touch::NO_TICKET;
using esphome::sec_touch::PropertyWrite;
using esphome::sec_touch::set_write_failure;
using esphome::sec_touch::TaskEnd;
using esphome::sec_touch::UNEXPECTED_ANSWER;
using esphome::sec_touch::write_failure_name;
using esphome::sec_touch::WriteFailure;

namespace {

constexpr int SENT = 4;
constexpr int OTHER = 6;
constexpr uint32_t OLDER = 7;
constexpr uint32_t LATEST = 8;
constexpr uint32_t NEWER = 9;
constexpr uint32_t READ_BACK = 10;
constexpr uint32_t OTHER_GET = 11;

/// A write of SENT whose latest SET carries LATEST.
PropertyWrite queued() {
  PropertyWrite write;
  write.set_queued(SENT, LATEST);
  return write;
}

/// queued(), its SET answered and its read-back GET queued with READ_BACK.
PropertyWrite awaiting_read_back() {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  write.read_back_queued(READ_BACK);
  return write;
}

}  // namespace

TEST(PropertyWrite, ASetThatCantBeQueuedIsATimeout) {
  PropertyWrite write;
  EXPECT_EQ(write.set_queued(SENT, NO_TICKET), WriteFailure::TIMEOUT);
}

TEST(PropertyWrite, AQueuedSetReportsNothingYet) {
  PropertyWrite write;
  EXPECT_FALSE(write.set_queued(SENT, LATEST).has_value());
}

TEST(PropertyWrite, TheLatestSetAnsweredAsksForTheReadBack) {
  PropertyWrite write = queued();
  const PropertyWrite::SetEnd end = write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_FALSE(end.failure.has_value());
  EXPECT_TRUE(end.latest);
  EXPECT_TRUE(end.read_back);
}

// The read-back still runs: a bulk write counts the field only once it is read.
TEST(PropertyWrite, TheLatestSetRefusedReportsAndStillAsksForTheReadBack) {
  PropertyWrite write = queued();
  const PropertyWrite::SetEnd end = write.set_ended(LATEST, TaskEnd::TASK_END_NAK, false);
  EXPECT_EQ(end.failure, WriteFailure::REFUSED);
  EXPECT_TRUE(end.latest);
  EXPECT_TRUE(end.read_back);
}

TEST(PropertyWrite, TheLatestSetUnansweredIsATimeout) {
  PropertyWrite write = queued();
  EXPECT_EQ(write.set_ended(LATEST, TaskEnd::TASK_END_TIMEOUT, false).failure, WriteFailure::TIMEOUT);
}

TEST(PropertyWrite, ADroppedSetReportsItsTimeoutAndGetsNoReadBack) {
  PropertyWrite write = queued();
  const PropertyWrite::SetEnd end = write.set_ended(LATEST, TaskEnd::TASK_END_TIMEOUT, true);
  EXPECT_EQ(end.failure, WriteFailure::TIMEOUT);
  EXPECT_TRUE(end.latest);
  EXPECT_FALSE(end.read_back);
}

TEST(PropertyWrite, AnOlderSetThatFailsOnlyReports) {
  PropertyWrite write;
  write.set_queued(OTHER, OLDER);
  write.set_queued(SENT, LATEST);
  const PropertyWrite::SetEnd end = write.set_ended(OLDER, TaskEnd::TASK_END_NAK, false);
  EXPECT_EQ(end.failure, WriteFailure::REFUSED);
  EXPECT_FALSE(end.latest);
  EXPECT_FALSE(end.read_back);
}

TEST(PropertyWrite, AnOlderSetAnsweredDoesNothing) {
  PropertyWrite write;
  write.set_queued(OTHER, OLDER);
  write.set_queued(SENT, LATEST);
  const PropertyWrite::SetEnd end = write.set_ended(OLDER, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_FALSE(end.failure.has_value());
  EXPECT_FALSE(end.read_back);
}

TEST(PropertyWrite, AReadBackThatCantBeQueuedIsATimeout) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_EQ(write.read_back_queued(NO_TICKET), WriteFailure::TIMEOUT);
}

TEST(PropertyWrite, AReadBackThatCantBeQueuedAfterAFailedSetIsNoSecondReport) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_NAK, false);
  EXPECT_FALSE(write.read_back_queued(NO_TICKET).has_value());
}

TEST(PropertyWrite, AQueuedReadBackReportsNothing) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_FALSE(write.read_back_queued(READ_BACK).has_value());
}

TEST(PropertyWrite, AReadBackOfWhatWasSentMatches) {
  PropertyWrite write = awaiting_read_back();
  const PropertyWrite::Answer answer = write.answered(SENT);
  EXPECT_TRUE(answer.matched);
  EXPECT_FALSE(answer.failure.has_value());
}

TEST(PropertyWrite, AReadBackOfAnotherValueIsNotKept) {
  PropertyWrite write = awaiting_read_back();
  const PropertyWrite::Answer answer = write.answered(OTHER);
  EXPECT_FALSE(answer.matched);
  EXPECT_EQ(answer.failure, WriteFailure::NOT_KEPT);
}

TEST(PropertyWrite, AnUnexpectedReadBackIsNotKept) {
  PropertyWrite write = awaiting_read_back();
  EXPECT_EQ(write.answered(UNEXPECTED_ANSWER).failure, WriteFailure::NOT_KEPT);
}

TEST(PropertyWrite, OnlyTheFirstAnswerAfterTheSetIsTheReadBack) {
  PropertyWrite write = awaiting_read_back();
  write.answered(SENT);
  const PropertyWrite::Answer later = write.answered(OTHER);
  EXPECT_FALSE(later.matched);
  EXPECT_FALSE(later.failure.has_value());
}

TEST(PropertyWrite, AnAnswerBeforeTheSetEndsIsNoReadBack) {
  PropertyWrite write = queued();
  const PropertyWrite::Answer answer = write.answered(OTHER);
  EXPECT_FALSE(answer.matched);
  EXPECT_FALSE(answer.failure.has_value());
}

TEST(PropertyWrite, AReadBackAfterAFailedSetIsNoSecondReport) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_NAK, false);
  write.read_back_queued(READ_BACK);
  EXPECT_FALSE(write.answered(OTHER).failure.has_value());
}

TEST(PropertyWrite, AGetThatEndsWithoutAnAnswerEndsTheReadBack) {
  PropertyWrite write = awaiting_read_back();
  write.get_ended(READ_BACK);
  EXPECT_FALSE(write.answered(OTHER).failure.has_value());
}

TEST(PropertyWrite, AReadBackGetThatEndsWithoutAComparedAnswerIsATimeout) {
  PropertyWrite write = awaiting_read_back();
  EXPECT_EQ(write.get_ended(READ_BACK), WriteFailure::TIMEOUT);
}

TEST(PropertyWrite, AReadBackGetThatEndsUncomparedAfterAFailedSetIsNoSecondReport) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_NAK, false);
  write.read_back_queued(READ_BACK);
  EXPECT_FALSE(write.get_ended(READ_BACK).has_value());
}

TEST(PropertyWrite, AGetThatEndsAfterTheComparedReadBackReportsNothing) {
  PropertyWrite write = awaiting_read_back();
  write.answered(OTHER);
  EXPECT_FALSE(write.get_ended(READ_BACK).has_value());
}

TEST(PropertyWrite, AGetThatEndsBeforeTheSetEndsReportsNothing) {
  PropertyWrite write = queued();
  EXPECT_FALSE(write.get_ended(READ_BACK).has_value());
}

TEST(PropertyWrite, ATimedOutReadBackIsReportedOnce) {
  PropertyWrite write = awaiting_read_back();
  write.get_ended(READ_BACK);
  EXPECT_FALSE(write.get_ended(READ_BACK).has_value());
}

// The newer SET gets its own read-back; the hub skips an answer that comes while it is queued.
TEST(PropertyWrite, ANewerSetQueuedEndsTheOlderReadBack) {
  PropertyWrite write = awaiting_read_back();
  write.set_queued(OTHER, NEWER);
  EXPECT_FALSE(write.get_ended(READ_BACK).has_value());
}

TEST(PropertyWrite, AReadBackThatCantBeQueuedEndsTheReadBack) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  write.read_back_queued(NO_TICKET);
  EXPECT_FALSE(write.answered(OTHER).failure.has_value());
}

// The dropped flag alone decides, whatever end the task carries.
TEST(PropertyWrite, ADroppedSetLeavesNoReadBack) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, true);
  EXPECT_FALSE(write.answered(OTHER).failure.has_value());
}

TEST(PropertyWrite, AFreshWriteMatchesNoAnswer) {
  PropertyWrite write;
  EXPECT_FALSE(write.answered(UNEXPECTED_ANSWER).matched);
}

// Another GET of the ID, such as a fresh mask GET queued ahead of the read-back, has nothing to do with it.
TEST(PropertyWrite, AnotherGetOfTheIdEndingIsNoTimeout) {
  PropertyWrite write = awaiting_read_back();
  EXPECT_FALSE(write.get_ended(OTHER_GET).has_value());
}

TEST(PropertyWrite, AnotherGetOfTheIdEndingLeavesTheReadBackWaiting) {
  PropertyWrite write = awaiting_read_back();
  write.get_ended(OTHER_GET);
  EXPECT_EQ(write.get_ended(READ_BACK), WriteFailure::TIMEOUT);
}

TEST(PropertyWrite, AnAnswerAfterAnotherGetOfTheIdEndedIsStillTheReadBack) {
  PropertyWrite write = awaiting_read_back();
  write.get_ended(OTHER_GET);
  EXPECT_EQ(write.answered(OTHER).failure, WriteFailure::NOT_KEPT);
}

// A poll's GET carries no ticket.
TEST(PropertyWrite, AGetWithoutATicketIsNoReadBack) {
  PropertyWrite write = queued();
  write.set_ended(LATEST, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_FALSE(write.get_ended(NO_TICKET).has_value());
}

TEST(PropertyWrite, ASetWithoutATicketIsNoSetOfTheWrite) {
  PropertyWrite write;
  const PropertyWrite::SetEnd end = write.set_ended(NO_TICKET, TaskEnd::TASK_END_ANSWERED, false);
  EXPECT_FALSE(end.latest);
  EXPECT_FALSE(end.read_back);
}

TEST(WriteFailure, ASetsNakIsRefusedAndItsTimeoutATimeout) {
  EXPECT_EQ(set_write_failure(TaskEnd::TASK_END_NAK), WriteFailure::REFUSED);
  EXPECT_EQ(set_write_failure(TaskEnd::TASK_END_TIMEOUT), WriteFailure::TIMEOUT);
}

// A corrupted ACK leaves it to the read-back (decisions: no write_failed for the SET).
TEST(WriteFailure, AnAnsweredOrMalformedSetIsNoFailure) {
  EXPECT_FALSE(set_write_failure(TaskEnd::TASK_END_ANSWERED).has_value());
  EXPECT_FALSE(set_write_failure(TaskEnd::TASK_END_MALFORMED).has_value());
}

// The event types of the readme's "Write failures" table.
TEST(WriteFailure, NamesAreTheEventTypes) {
  EXPECT_EQ(std::string(write_failure_name(WriteFailure::REFUSED)), "refused");
  EXPECT_EQ(std::string(write_failure_name(WriteFailure::TIMEOUT)), "timeout");
  EXPECT_EQ(std::string(write_failure_name(WriteFailure::NOT_KEPT)), "not_kept");
  EXPECT_EQ(std::string(write_failure_name(WriteFailure::MASK_UNREADABLE)), "mask_unreadable");
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
