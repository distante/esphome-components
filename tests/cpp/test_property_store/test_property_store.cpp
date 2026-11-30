#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "../common/history_entries.h"
#include "sec_touch/protocol_ids.h"
#include "sec_touch_sniffer/property_store.h"

using esphome::sec_touch::COMMANDID_SET;
using esphome::sec_touch::MAX_DATA_VALUE_LEN;
using esphome::sec_touch::MAX_PROPERTY_ID;
using esphome::sec_touch::PropertyStore;
using esphome::sec_touch::RAW_VALUE_CAP;
using esphome::sec_touch::RAW_VALUE_POOL_MAX_BYTES;
using esphome::sec_touch::RecordResult;
using esphome::sec_touch::ScanOutcome;

using Entry = sec_touch_test::HistoryEntry;

namespace {

constexpr int PROPERTY_ID = 5;
constexpr int OTHER_PROPERTY_ID = 6;
constexpr int THIRD_PROPERTY_ID = 7;
/// A command id no message has carried so far.
constexpr int OTHER_COMMAND_ID = 33;

PropertyStore allocated_store(bool with_history = true, size_t raw_pool_bytes = RAW_VALUE_POOL_MAX_BYTES) {
  PropertyStore store;
  EXPECT_TRUE(store.allocate(raw_pool_bytes, with_history));
  return store;
}

PropertyStore store_with_pool(size_t raw_pool_bytes) { return allocated_store(/*with_history=*/true, raw_pool_bytes); }

RecordResult record(PropertyStore &store, int id, const std::string &raw, uint32_t now_s,
                    int command_id = COMMANDID_SET) {
  return store.record_message(command_id, id, raw, now_s);
}

std::string raw_of(const PropertyStore &store, int id) { return std::string(store.raw_value(id)); }

std::vector<Entry> history_of(const PropertyStore &store, uint8_t id) {
  return sec_touch_test::history_of(store.history(), id);
}

}  // namespace

TEST(PropertyStore, TheFirstSightingIsNotAChange) {
  PropertyStore store = allocated_store();

  EXPECT_EQ(record(store, PROPERTY_ID, "00               ", 7), RecordResult::RECORD_NEW);

  const auto &f = store.fields(PROPERTY_ID);
  EXPECT_TRUE(store.has_raw_value(PROPERTY_ID));
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "00               ");
  EXPECT_EQ(f.command_id, COMMANDID_SET);
  EXPECT_EQ(f.first_seen_s, 7u);
  EXPECT_EQ(f.last_seen_s, 7u);
  EXPECT_EQ(f.last_changed_s, 7u);
  EXPECT_EQ(f.change_count, 0u);
}

TEST(PropertyStore, ARepeatedIdenticalMessageOnlyUpdatesLastSeen) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0100", 7);
  const uint32_t seq_before = store.seq();

  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 9), RecordResult::RECORD_UNCHANGED);

  const auto &f = store.fields(PROPERTY_ID);
  EXPECT_EQ(f.last_seen_s, 9u);
  EXPECT_EQ(f.last_changed_s, 7u);
  EXPECT_EQ(f.change_count, 0u);
  EXPECT_GT(store.seq(), seq_before);
  EXPECT_EQ(f.seq, store.seq());
  EXPECT_TRUE(history_of(store, PROPERTY_ID).empty());
}

TEST(PropertyStore, DifferentBytesAreAChangeAndThePreviousValueEntersTheHistory) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0000", 3);
  const uint32_t seq_before = store.seq();

  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 8), RecordResult::RECORD_CHANGED);

  const auto &f = store.fields(PROPERTY_ID);
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "0100");
  EXPECT_EQ(f.change_count, 1u);
  EXPECT_EQ(f.last_changed_s, 8u);
  EXPECT_EQ(f.last_seen_s, 8u);
  EXPECT_EQ(f.first_seen_s, 3u);
  EXPECT_GT(store.seq(), seq_before);
  EXPECT_EQ(history_of(store, PROPERTY_ID), (std::vector<Entry>{{3, "0000"}}));
}

TEST(PropertyStore, ADifferentCommandIdAloneIsNotAChange) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0100", 3);

  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 4, OTHER_COMMAND_ID), RecordResult::RECORD_UNCHANGED);

  EXPECT_EQ(store.fields(PROPERTY_ID).command_id, OTHER_COMMAND_ID);
  EXPECT_EQ(store.fields(PROPERTY_ID).change_count, 0u);
}

TEST(PropertyStore, PassiveMessagesLeaveAPropertyUnqueried) {
  PropertyStore store = allocated_store();

  record(store, PROPERTY_ID, "0100", 3);

  EXPECT_FALSE(store.is_queried(PROPERTY_ID));
}

TEST(PropertyStore, AScanQueryOutcomeSetsQueryStatusAndBumpsSeq) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0100", 3);
  const uint32_t seq_before = store.seq();

  store.record_query(PROPERTY_ID, ScanOutcome::SCAN_OUTCOME_OK, 4);

  EXPECT_TRUE(store.is_queried(PROPERTY_ID));
  EXPECT_EQ(store.fields(PROPERTY_ID).query_status, ScanOutcome::SCAN_OUTCOME_OK);
  EXPECT_EQ(store.fields(PROPERTY_ID).query_status_at_s, 4u);
  EXPECT_GT(store.seq(), seq_before);
}

TEST(PropertyStore, AFailureKeepsTheLastGoodValueHistoryAndChangeCount) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0000", 1);
  record(store, PROPERTY_ID, "0100", 2);

  store.record_query(PROPERTY_ID, ScanOutcome::SCAN_OUTCOME_TIMEOUT, 9);

  const auto &f = store.fields(PROPERTY_ID);
  EXPECT_EQ(f.query_status, ScanOutcome::SCAN_OUTCOME_TIMEOUT);
  EXPECT_EQ(f.query_status_at_s, 9u);
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "0100");
  EXPECT_EQ(f.change_count, 1u);
  EXPECT_EQ(f.last_seen_s, 2u);
  EXPECT_EQ(history_of(store, PROPERTY_ID), (std::vector<Entry>{{1, "0000"}}));
}

TEST(PropertyStore, ARecordThatOnlyEverFailedHasNoRawValue) {
  PropertyStore store = allocated_store();

  store.record_query(PROPERTY_ID, ScanOutcome::SCAN_OUTCOME_NAK, 4);

  EXPECT_FALSE(store.has_raw_value(PROPERTY_ID));
  EXPECT_TRUE(store.is_queried(PROPERTY_ID));
  EXPECT_EQ(store.fields(PROPERTY_ID).query_status, ScanOutcome::SCAN_OUTCOME_NAK);
  EXPECT_TRUE(history_of(store, PROPERTY_ID).empty());
}

TEST(PropertyStore, AnIdAboveTheSlotsIsDroppedAndCounted) {
  PropertyStore store = allocated_store();
  const uint32_t seq_before = store.seq();

  EXPECT_EQ(record(store, MAX_PROPERTY_ID + 1, "1", 3), RecordResult::RECORD_DROPPED);
  EXPECT_EQ(record(store, MAX_PROPERTY_ID, "1", 3), RecordResult::RECORD_NEW);

  EXPECT_EQ(store.dropped(), 1u);
  EXPECT_EQ(store.seq(), seq_before + 1);
}

TEST(PropertyStore, WithoutHistoryAChangeStillUpdatesTheRecord) {
  PropertyStore store = allocated_store(/*with_history=*/false);
  record(store, PROPERTY_ID, "0000", 1);

  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 2), RecordResult::RECORD_CHANGED);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), "0100");
  EXPECT_EQ(store.fields(PROPERTY_ID).change_count, 1u);
  EXPECT_TRUE(history_of(store, PROPERTY_ID).empty());
}

TEST(PropertyStore, TheLongestValueAFrameCanCarryIsKeptWhole) {
  PropertyStore store = allocated_store();
  const std::string longest(MAX_DATA_VALUE_LEN, 'v');

  EXPECT_EQ(record(store, PROPERTY_ID, longest, 1), RecordResult::RECORD_NEW);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), longest);
}

// `dropped` counts only IDs without a slot; a value too long to store is not truncated and not counted there.
TEST(PropertyStore, AValueLongerThanTheCapIsRejectedNotDropped) {
  PropertyStore store = allocated_store();
  const std::string too_long(RAW_VALUE_CAP + 1, 'v');

  EXPECT_EQ(record(store, PROPERTY_ID, too_long, 1), RecordResult::RECORD_REJECTED);

  EXPECT_FALSE(store.has_raw_value(PROPERTY_ID));
  EXPECT_EQ(store.dropped(), 0u);
}

TEST(PropertyStore, AClearForgetsEveryRecordItsHistoryAndTheDroppedCount) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0000", 1);
  record(store, PROPERTY_ID, "0100", 2);
  store.record_query(MAX_PROPERTY_ID, ScanOutcome::SCAN_OUTCOME_NAK, 3);
  record(store, MAX_PROPERTY_ID + 1, "1", 3);

  store.clear();

  EXPECT_FALSE(store.has_raw_value(PROPERTY_ID));
  EXPECT_FALSE(store.is_queried(MAX_PROPERTY_ID));
  EXPECT_EQ(store.fields(PROPERTY_ID).change_count, 0u);
  EXPECT_EQ(store.fields(PROPERTY_ID).seq, 0u);
  EXPECT_EQ(store.fields(MAX_PROPERTY_ID).seq, 0u);
  EXPECT_TRUE(history_of(store, PROPERTY_ID).empty());
  EXPECT_EQ(store.dropped(), 0u);
}

// A page polling with an old `since` must never see `seq` go down.
TEST(PropertyStore, AfterAClearSeqKeepsGoingUpAndAMessageIsNewAgain) {
  PropertyStore store = allocated_store();
  record(store, PROPERTY_ID, "0100", 1);
  const uint32_t seq_before = store.seq();

  store.clear();

  EXPECT_EQ(store.seq(), seq_before);
  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 9), RecordResult::RECORD_NEW);
  EXPECT_EQ(store.fields(PROPERTY_ID).first_seen_s, 9u);
  EXPECT_GT(store.seq(), seq_before);
}

TEST(PropertyStore, EveryIdAtItsLongestValueFitsTheLargestPool) {
  PropertyStore store = allocated_store();
  const std::string longest(RAW_VALUE_CAP, 'v');

  for (int id = 0; id <= MAX_PROPERTY_ID; id++) {
    ASSERT_EQ(record(store, id, longest, 1), RecordResult::RECORD_NEW) << "id " << id;
  }

  EXPECT_EQ(raw_of(store, 0), longest);
  EXPECT_EQ(raw_of(store, MAX_PROPERTY_ID), longest);
}

TEST(PropertyStore, APoolLargerThanEveryIdAtItsLongestIsRefused) {
  PropertyStore store;

  EXPECT_FALSE(store.allocate(RAW_VALUE_POOL_MAX_BYTES + 1, /*with_history=*/true));
}

TEST(PropertyStore, ANewValueThatDoesNotFitThePoolIsFlaggedNotStored) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  const uint32_t seq_before = store.seq();

  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "1", 2), RecordResult::RECORD_POOL_FULL);

  EXPECT_FALSE(store.has_raw_value(OTHER_PROPERTY_ID));
  EXPECT_TRUE(store.is_pool_full(OTHER_PROPERTY_ID));
  EXPECT_GT(store.seq(), seq_before);
  EXPECT_EQ(store.fields(OTHER_PROPERTY_ID).seq, store.seq());
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "0100");
  EXPECT_FALSE(store.is_pool_full(PROPERTY_ID));
  EXPECT_EQ(store.dropped(), 0u);
}

TEST(PropertyStore, AGrowingValueThatDoesNotFitKeepsThePreviousValueAndIsFlagged) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "01", 1);

  EXPECT_EQ(record(store, PROPERTY_ID, "01000", 2), RecordResult::RECORD_POOL_FULL);

  const auto &f = store.fields(PROPERTY_ID);
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "01");
  EXPECT_TRUE(store.is_pool_full(PROPERTY_ID));
  EXPECT_EQ(f.change_count, 0u);
  EXPECT_EQ(f.last_changed_s, 1u);
  EXPECT_EQ(f.last_seen_s, 2u);
  EXPECT_TRUE(history_of(store, PROPERTY_ID).empty());
}

TEST(PropertyStore, AValueThatReplacesOnlyItsOwnBytesFitsAFullPool) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "01", 1);
  record(store, OTHER_PROPERTY_ID, "02", 1);

  EXPECT_EQ(record(store, PROPERTY_ID, "1", 2), RecordResult::RECORD_CHANGED);
  EXPECT_EQ(record(store, PROPERTY_ID, "10", 3), RecordResult::RECORD_CHANGED);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), "10");
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "02");
}

TEST(PropertyStore, TheFlagClearsOnceAValueOfTheRecordIsStored) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "01", 1);
  record(store, OTHER_PROPERTY_ID, "02", 1);
  record(store, PROPERTY_ID, "0100", 2);
  ASSERT_TRUE(store.is_pool_full(PROPERTY_ID));

  record(store, OTHER_PROPERTY_ID, "", 3);
  EXPECT_EQ(record(store, PROPERTY_ID, "0100", 4), RecordResult::RECORD_CHANGED);

  EXPECT_FALSE(store.is_pool_full(PROPERTY_ID));
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "0100");
}

TEST(PropertyStore, TheFlagClearsWhenTheStoredValueComesBack) {
  PropertyStore store = store_with_pool(2);
  record(store, PROPERTY_ID, "01", 1);
  record(store, PROPERTY_ID, "010", 2);
  ASSERT_TRUE(store.is_pool_full(PROPERTY_ID));

  EXPECT_EQ(record(store, PROPERTY_ID, "01", 3), RecordResult::RECORD_UNCHANGED);

  EXPECT_FALSE(store.is_pool_full(PROPERTY_ID));
}

TEST(PropertyStore, AnotherValueThatDoesNotFitWhileFlaggedIsStillPoolFull) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "1", 2), RecordResult::RECORD_POOL_FULL);

  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "2", 3), RecordResult::RECORD_STILL_POOL_FULL);

  EXPECT_TRUE(store.is_pool_full(OTHER_PROPERTY_ID));
  EXPECT_FALSE(store.has_raw_value(OTHER_PROPERTY_ID));
  EXPECT_EQ(store.fields(OTHER_PROPERTY_ID).seq, store.seq());
  EXPECT_EQ(store.fields(OTHER_PROPERTY_ID).last_seen_s, 3u);
}

TEST(PropertyStore, AfterAStoredValueClearsTheFlagAValueThatDoesNotFitSetsItAgain) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "1", 2), RecordResult::RECORD_POOL_FULL);
  record(store, PROPERTY_ID, "010", 3);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "1", 4), RecordResult::RECORD_NEW);

  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "12", 5), RecordResult::RECORD_POOL_FULL);
}

TEST(PropertyStore, AfterTheStoredValueComesBackAValueThatDoesNotFitSetsTheFlagAgain) {
  PropertyStore store = store_with_pool(2);
  record(store, PROPERTY_ID, "01", 1);
  ASSERT_EQ(record(store, PROPERTY_ID, "010", 2), RecordResult::RECORD_POOL_FULL);
  ASSERT_EQ(record(store, PROPERTY_ID, "01", 3), RecordResult::RECORD_UNCHANGED);

  EXPECT_EQ(record(store, PROPERTY_ID, "010", 4), RecordResult::RECORD_POOL_FULL);
}

TEST(PropertyStore, ChangingAValuesLengthKeepsEveryOtherValueIntact) {
  PropertyStore store = store_with_pool(16);
  record(store, PROPERTY_ID, "a", 1);
  record(store, OTHER_PROPERTY_ID, "bb", 1);
  record(store, THIRD_PROPERTY_ID, "ccc", 1);

  record(store, PROPERTY_ID, "aaaa", 2);
  record(store, OTHER_PROPERTY_ID, "b", 3);
  record(store, THIRD_PROPERTY_ID, "", 4);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), "aaaa");
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "b");
  EXPECT_EQ(raw_of(store, THIRD_PROPERTY_ID), "");
  EXPECT_EQ(history_of(store, OTHER_PROPERTY_ID), (std::vector<Entry>{{1, "bb"}}));
}

TEST(PropertyStore, AShrinkingValueFreesItsBytesForAnotherId) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "1", 1), RecordResult::RECORD_POOL_FULL);

  record(store, PROPERTY_ID, "010", 2);

  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "1", 3), RecordResult::RECORD_NEW);
  EXPECT_EQ(raw_of(store, PROPERTY_ID), "010");
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "1");
}

TEST(PropertyStore, ANewIdFlaggedPoolFullIsStoredAsNewOnceThereIsRoom) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "1", 2), RecordResult::RECORD_POOL_FULL);
  record(store, PROPERTY_ID, "010", 3);

  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "1", 4), RecordResult::RECORD_NEW);

  EXPECT_FALSE(store.is_pool_full(OTHER_PROPERTY_ID));
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "1");
  EXPECT_EQ(store.fields(OTHER_PROPERTY_ID).first_seen_s, 4u);
}

TEST(PropertyStore, AnEmptyValueBetweenTwoOthersSurvivesTheirMovesAndCanGrow) {
  PropertyStore store = store_with_pool(16);
  record(store, PROPERTY_ID, "aaa", 1);
  record(store, OTHER_PROPERTY_ID, "xy", 1);
  ASSERT_EQ(record(store, OTHER_PROPERTY_ID, "", 2), RecordResult::RECORD_CHANGED);
  record(store, THIRD_PROPERTY_ID, "bc", 2);

  record(store, PROPERTY_ID, "aaaa", 3);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), "aaaa");
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "");
  EXPECT_EQ(raw_of(store, THIRD_PROPERTY_ID), "bc");

  record(store, THIRD_PROPERTY_ID, "b", 4);
  record(store, OTHER_PROPERTY_ID, "zzz", 5);

  EXPECT_EQ(raw_of(store, PROPERTY_ID), "aaaa");
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "zzz");
  EXPECT_EQ(raw_of(store, THIRD_PROPERTY_ID), "b");
}

TEST(PropertyStore, AClearEmptiesThePoolAndTheFlags) {
  PropertyStore store = store_with_pool(4);
  record(store, PROPERTY_ID, "0100", 1);
  record(store, OTHER_PROPERTY_ID, "1", 1);

  store.clear();

  EXPECT_FALSE(store.is_pool_full(OTHER_PROPERTY_ID));
  EXPECT_EQ(record(store, OTHER_PROPERTY_ID, "0200", 2), RecordResult::RECORD_NEW);
  EXPECT_EQ(raw_of(store, OTHER_PROPERTY_ID), "0200");
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
