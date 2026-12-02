#include <gtest/gtest.h>

#include <optional>

#include "../common/fan_status.h"
#include "sec_touch/fan/fan_display.h"

using esphome::sec_touch::AUTOMATIC_CO2_LEVEL;
using esphome::sec_touch::AUTOMATIC_HUMIDITY_LEVEL;
using esphome::sec_touch::AUTOMATIC_TIME_LEVEL;
using esphome::sec_touch::BURST_LEVEL;
using esphome::sec_touch::decide_command_display;
using esphome::sec_touch::decide_fan_display;
using esphome::sec_touch::decide_mode_text;
using esphome::sec_touch::FanControl;
using esphome::sec_touch::FanStatus;
using esphome::sec_touch::holds_first_display;
using esphome::sec_touch::LIVE_STATE_NONE;
using esphome::sec_touch::LiveState;
using esphome::sec_touch::MAX_NORMAL_LEVEL;
using esphome::sec_touch::MIN_NORMAL_LEVEL;
using esphome::sec_touch::ModeText;
using esphome::sec_touch::NOT_CONNECTED_LEVEL;
using esphome::sec_touch::OFF_LEVEL;
using esphome::sec_touch::SLEEP_LEVEL;
using sec_touch_test::ELEVEN_SPEED;
using sec_touch_test::OFF_AT_3;
using sec_touch_test::ON_AT_4;
using sec_touch_test::SPLIT;

namespace {

/// Before the first publish ESPHome holds speed 0, outside the normal levels.
const FanStatus BOOT{/*on=*/false, /*speed=*/0};

void expect_status(const FanStatus &actual, const FanStatus &expected) {
  EXPECT_EQ(actual.on, expected.on);
  EXPECT_EQ(actual.speed, expected.speed);
}

/// The fan's display with and without split_mode.
class FanDisplay : public ::testing::TestWithParam<bool> {
 protected:
  bool split() const { return this->GetParam(); }

  /// What a fan shows in Automatik Zeit, from OFF_AT_3, when it doesn't follow the running level: on, with the
  /// slider kept in split mode and at the level itself without it.
  FanStatus automatic_time_without_following() const {
    return this->split() ? FanStatus{true, OFF_AT_3.speed} : FanStatus{true, AUTOMATIC_TIME_LEVEL};
  }
};

}  // namespace

INSTANTIATE_TEST_SUITE_P(SplitMode, FanDisplay, ::testing::Values(ELEVEN_SPEED, SPLIT),
                         [](const ::testing::TestParamInfo<bool> &info) {
                           return info.param ? "Split" : "ElevenSpeed";
                         });

// ----- Automatik Zeit, following the running level (.specs/time-programs.md, "Live state") -----

TEST_P(FanDisplay, RunningLevelOffShowsOffWithTheSpeedUnchanged) {
  expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, OFF_LEVEL, ON_AT_4, this->split()),
                FanStatus{false, ON_AT_4.speed});
}

TEST_P(FanDisplay, RunningLevelOffKeepsAnOffFanOff) {
  expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, OFF_LEVEL, OFF_AT_3, this->split()), OFF_AT_3);
}

TEST_P(FanDisplay, EachNormalRunningLevelShowsOnAtThatLevel) {
  for (int level = MIN_NORMAL_LEVEL; level <= MAX_NORMAL_LEVEL; level++) {
    SCOPED_TRACE(level);
    expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, level, OFF_AT_3, this->split()), FanStatus{true, level});
  }
}

TEST_P(FanDisplay, ANormalRunningLevelSetsTheSpeedFromBoot) {
  expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, MAX_NORMAL_LEVEL, BOOT, this->split()),
                FanStatus{true, MAX_NORMAL_LEVEL});
}

TEST_P(FanDisplay, ASpecialRunningLevelShowsAsWithoutFollowing) {
  for (int level : {BURST_LEVEL, AUTOMATIC_HUMIDITY_LEVEL, AUTOMATIC_CO2_LEVEL}) {
    SCOPED_TRACE(level);
    expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, level, OFF_AT_3, this->split()),
                  this->automatic_time_without_following());
  }
}

TEST_P(FanDisplay, NoRunningLevelShowsAsWithoutFollowing) {
  expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, std::nullopt, OFF_AT_3, this->split()),
                this->automatic_time_without_following());
}

TEST_P(FanDisplay, NoRunningLevelFromBootShowsANormalSliderInSplitMode) {
  const FanStatus expected = this->split() ? FanStatus{true, MIN_NORMAL_LEVEL} : FanStatus{true, AUTOMATIC_TIME_LEVEL};
  expect_status(decide_fan_display(AUTOMATIC_TIME_LEVEL, std::nullopt, BOOT, this->split()), expected);
}

// ----- Outside Automatik Zeit the running level is ignored -----

TEST_P(FanDisplay, ANormalLevelIgnoresTheRunningLevel) {
  expect_status(decide_fan_display(MIN_NORMAL_LEVEL, OFF_LEVEL, OFF_AT_3, this->split()),
                FanStatus{true, MIN_NORMAL_LEVEL});
}

TEST_P(FanDisplay, OffIgnoresTheRunningLevel) {
  expect_status(decide_fan_display(OFF_LEVEL, MAX_NORMAL_LEVEL, ON_AT_4, this->split()),
                FanStatus{false, ON_AT_4.speed});
}

TEST_P(FanDisplay, NotConnectedShowsOffAtItsLevel) {
  expect_status(decide_fan_display(NOT_CONNECTED_LEVEL, std::nullopt, ON_AT_4, this->split()),
                FanStatus{false, NOT_CONNECTED_LEVEL});
}

TEST_P(FanDisplay, ANormalLevelShowsOnAtThatLevel) {
  expect_status(decide_fan_display(MAX_NORMAL_LEVEL, std::nullopt, OFF_AT_3, this->split()),
                FanStatus{true, MAX_NORMAL_LEVEL});
}

// ----- Special levels without following -----

TEST(FanDisplaySpecial, WithoutSplitASpecialLevelIsTheSpeed) {
  expect_status(decide_fan_display(SLEEP_LEVEL, std::nullopt, ON_AT_4, ELEVEN_SPEED), FanStatus{true, SLEEP_LEVEL});
}

TEST(FanDisplaySpecial, InSplitModeBurstPutsTheSliderAtMax) {
  expect_status(decide_fan_display(BURST_LEVEL, std::nullopt, ON_AT_4, SPLIT), FanStatus{true, MAX_NORMAL_LEVEL});
}

TEST(FanDisplaySpecial, InSplitModeAnotherSpecialLevelKeepsANormalSlider) {
  expect_status(decide_fan_display(SLEEP_LEVEL, std::nullopt, ON_AT_4, SPLIT), FanStatus{true, ON_AT_4.speed});
}

TEST(FanDisplaySpecial, InSplitModeAnotherSpecialLevelMovesASliderOutsideTheNormalLevels) {
  const FanStatus not_connected{false, NOT_CONNECTED_LEVEL};
  expect_status(decide_fan_display(SLEEP_LEVEL, std::nullopt, not_connected, SPLIT), FanStatus{true, MIN_NORMAL_LEVEL});
}

// ----- Mode text -----

TEST(ModeText, AFanTheProgramStopsNamesItsPreset) {
  EXPECT_EQ(decide_mode_text(AUTOMATIC_TIME_LEVEL, OFF_AT_3), ModeText::PRESET);
}

TEST(ModeText, APairAtLevelOffIsOff) { EXPECT_EQ(decide_mode_text(OFF_LEVEL, OFF_AT_3), ModeText::OFF); }

TEST(ModeText, AnOffFanBeforeAnyReadIsOff) { EXPECT_EQ(decide_mode_text(std::nullopt, OFF_AT_3), ModeText::OFF); }

TEST(ModeText, ANotConnectedPairIsNotConnectedThoughItsFanIsOff) {
  EXPECT_EQ(decide_mode_text(NOT_CONNECTED_LEVEL, FanStatus{false, NOT_CONNECTED_LEVEL}), ModeText::NOT_CONNECTED);
}

TEST(ModeText, APairAtLevelOffAfterNotConnectedIsOff) {
  EXPECT_EQ(decide_mode_text(OFF_LEVEL, FanStatus{false, NOT_CONNECTED_LEVEL}), ModeText::OFF);
}

TEST(ModeText, ARunningFanNamesItsPreset) {
  EXPECT_EQ(decide_mode_text(MAX_NORMAL_LEVEL, ON_AT_4), ModeText::PRESET);
  EXPECT_EQ(decide_mode_text(AUTOMATIC_TIME_LEVEL, ON_AT_4), ModeText::PRESET);
}

TEST(ModeText, AnOnFanAtTheNotConnectedSpeedIsNotConnected) {
  EXPECT_EQ(decide_mode_text(AUTOMATIC_TIME_LEVEL, FanStatus{true, NOT_CONNECTED_LEVEL}), ModeText::NOT_CONNECTED);
}

// ----- The first display after boot -----

namespace {
constexpr bool FOLLOWING = true;
constexpr bool SHOWN_BEFORE = true;
constexpr bool LIVE_STATE_PENDING = true;
}  // namespace

// ----- Right after a command from HA -----

namespace {
/// HA picks Automatic Time from an off fan: the command writes Automatik Zeit's level and shows the fan on.
const FanControl PICK_AUTOMATIC_TIME{AUTOMATIC_TIME_LEVEL, /*on=*/true, AUTOMATIC_TIME_LEVEL,
                                     /*reset_preset_to_normal=*/false};
/// HA sets a normal level.
const FanControl SET_LEVEL_4{ON_AT_4.speed, ON_AT_4.on, ON_AT_4.speed, /*reset_preset_to_normal=*/true};

/// The pair's program at the click, as if the pair were in Automatik Zeit: running `level`.
LiveState program_running(int level) { return LiveState{"", "", "", std::nullopt, level}; }
/// No switch time enabled; a conflict has no running level value either.
const LiveState PROGRAM_NONE{LIVE_STATE_NONE, LIVE_STATE_NONE, LIVE_STATE_NONE, std::nullopt, std::nullopt};
/// An input the program's level needs was never read well.
const std::optional<LiveState> PROGRAM_UNKNOWN = std::nullopt;
}  // namespace

TEST_P(FanDisplay, PickingAutomatikZeitWhileTheProgramIsUnknownKeepsWhatTheFanShowed) {
  expect_status(decide_command_display(PICK_AUTOMATIC_TIME, FOLLOWING, PROGRAM_UNKNOWN, OFF_AT_3, this->split()),
                OFF_AT_3);
}

TEST_P(FanDisplay, PickingAutomatikZeitShowsTheProgramsLevelAtOnce) {
  const FanStatus on_at_6{true, MAX_NORMAL_LEVEL};
  expect_status(
      decide_command_display(PICK_AUTOMATIC_TIME, FOLLOWING, program_running(OFF_LEVEL), on_at_6, this->split()),
      FanStatus{false, MAX_NORMAL_LEVEL});
  expect_status(
      decide_command_display(PICK_AUTOMATIC_TIME, FOLLOWING, program_running(OFF_AT_3.speed), on_at_6, this->split()),
      FanStatus{true, OFF_AT_3.speed});
}

TEST_P(FanDisplay, PickingAutomatikZeitWithASpecialProgramLevelShowsItAsNotFollowing) {
  expect_status(
      decide_command_display(PICK_AUTOMATIC_TIME, FOLLOWING, program_running(BURST_LEVEL), OFF_AT_3, this->split()),
      this->automatic_time_without_following());
}

TEST_P(FanDisplay, PickingAutomatikZeitWithNoProgramLevelShowsItAsNotFollowing) {
  expect_status(decide_command_display(PICK_AUTOMATIC_TIME, FOLLOWING, PROGRAM_NONE, OFF_AT_3, this->split()),
                this->automatic_time_without_following());
}

TEST_P(FanDisplay, PickingAutomatikZeitWithoutFollowingShowsTheCommand) {
  expect_status(
      decide_command_display(PICK_AUTOMATIC_TIME, !FOLLOWING, program_running(OFF_LEVEL), OFF_AT_3, this->split()),
      FanStatus{true, AUTOMATIC_TIME_LEVEL});
}

TEST_P(FanDisplay, ANormalLevelFromHaShowsTheCommand) {
  expect_status(decide_command_display(SET_LEVEL_4, FOLLOWING, program_running(OFF_LEVEL), OFF_AT_3, this->split()),
                ON_AT_4);
}

TEST(HoldsFirstDisplay, AFollowingFanInAutomatikZeitWaitsForItsLiveState) {
  EXPECT_TRUE(holds_first_display(FOLLOWING, !SHOWN_BEFORE, AUTOMATIC_TIME_LEVEL, LIVE_STATE_PENDING));
}

TEST(HoldsFirstDisplay, ShowsOnceTheLiveStateIsNoLongerPending) {
  EXPECT_FALSE(holds_first_display(FOLLOWING, !SHOWN_BEFORE, AUTOMATIC_TIME_LEVEL, !LIVE_STATE_PENDING));
}

TEST(HoldsFirstDisplay, OnlyTheFirstDisplayWaits) {
  EXPECT_FALSE(holds_first_display(FOLLOWING, SHOWN_BEFORE, AUTOMATIC_TIME_LEVEL, LIVE_STATE_PENDING));
}

TEST(HoldsFirstDisplay, AFanThatDoesNotFollowNeverWaits) {
  EXPECT_FALSE(holds_first_display(!FOLLOWING, !SHOWN_BEFORE, AUTOMATIC_TIME_LEVEL, LIVE_STATE_PENDING));
}

TEST(HoldsFirstDisplay, OutsideAutomatikZeitNothingWaits) {
  EXPECT_FALSE(holds_first_display(FOLLOWING, !SHOWN_BEFORE, MAX_NORMAL_LEVEL, LIVE_STATE_PENDING));
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
