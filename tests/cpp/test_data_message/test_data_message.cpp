#include <gtest/gtest.h>

#include <cstddef>
#include <iterator>
#include <string>

#include "../common/wire_message.h"
#include "sec_touch/ascii_digit.h"
#include "sec_touch/data_message.h"

using esphome::sec_touch::AwaitedFrame;
using esphome::sec_touch::check_data_message;
using esphome::sec_touch::crc_matches_before_last_byte;
using esphome::sec_touch::data_message_check_reason;
using esphome::sec_touch::DataMessageCheck;
using esphome::sec_touch::etx_with_flipped_bit;
using esphome::sec_touch::find_data_message_tabs;
using esphome::sec_touch::frame_end_at;
using esphome::sec_touch::FrameEnd;
using esphome::sec_touch::is_ascii_digit;
using esphome::sec_touch::WIRE_ACK;
using esphome::sec_touch::WIRE_ETX;
using esphome::sec_touch::WIRE_STX;
using sec_touch_test::wire_message;

namespace {

// Checks [STX]body[ETX], where body uses '\t' for TAB.
DataMessageCheck check(const std::string &body, bool optional_crc) {
  std::string msg = wire_message(body);
  int len = static_cast<int>(msg.size());
  return check_data_message(msg.data(), len, find_data_message_tabs(msg.data(), len), optional_crc);
}

// Messages captured on the installed controller (issue #43).
const std::string GOOD = "32\t173\t10\t42696";
const std::string CORRUPTED = "32\t133\t10\t42696";  // the reply for 173, '7' -> '3'
const std::string LOST_TAB = "32176\t0\t58673";      // the reply for 176, first TAB lost
const std::string NO_CRC = "32\t173\t10";

}  // namespace

TEST(FindDataMessageTabs, FindsTheFirstThreeTabs) {
  std::string msg = wire_message(GOOD);
  auto tabs = find_data_message_tabs(msg.data(), static_cast<int>(msg.size()));

  EXPECT_EQ(tabs.tab1, 3);
  EXPECT_EQ(tabs.tab2, 7);
  EXPECT_EQ(tabs.tab3, 10);
}

TEST(FindDataMessageTabs, MarksMissingTabsAsMinusOne) {
  std::string msg = wire_message("32\t173");
  auto tabs = find_data_message_tabs(msg.data(), static_cast<int>(msg.size()));

  EXPECT_EQ(tabs.tab1, 3);
  EXPECT_EQ(tabs.tab2, -1);
  EXPECT_EQ(tabs.tab3, -1);
}

// A CRC that is there is checked, whatever optional_crc says.
TEST(CheckDataMessage, RoutesGoodCrcWithFlagOff) { EXPECT_EQ(check(GOOD, false), DataMessageCheck::DATA_ROUTE); }
TEST(CheckDataMessage, RoutesGoodCrcWithFlagOn) { EXPECT_EQ(check(GOOD, true), DataMessageCheck::DATA_ROUTE); }
TEST(CheckDataMessage, RejectsBadCrcWithFlagOff) {
  EXPECT_EQ(check(CORRUPTED, false), DataMessageCheck::DATA_CRC_MISMATCH);
}
TEST(CheckDataMessage, RejectsBadCrcWithFlagOn) {
  EXPECT_EQ(check(CORRUPTED, true), DataMessageCheck::DATA_CRC_MISMATCH);
}
TEST(CheckDataMessage, RejectsNonNumericCrcWithFlagOn) {
  EXPECT_EQ(check("32\t173\t10\t42a96", true), DataMessageCheck::DATA_CRC_NOT_A_NUMBER);
}

// optional_crc only decides what happens when the CRC field is missing.
TEST(CheckDataMessage, RejectsMissingCrcWithFlagOff) {
  EXPECT_EQ(check(NO_CRC, false), DataMessageCheck::DATA_MISSING_FIELDS);
}
TEST(CheckDataMessage, RoutesMissingCrcUncheckedWithFlagOn) {
  EXPECT_EQ(check(NO_CRC, true), DataMessageCheck::DATA_ROUTE_UNCHECKED);
}

// The lost-TAB message looks like a message without a CRC field: only optional_crc: false catches it.
TEST(CheckDataMessage, RejectsLostTabWithFlagOff) {
  EXPECT_EQ(check(LOST_TAB, false), DataMessageCheck::DATA_MISSING_FIELDS);
}
TEST(CheckDataMessage, CannotCatchLostTabWithFlagOn) {
  EXPECT_EQ(check(LOST_TAB, true), DataMessageCheck::DATA_ROUTE_UNCHECKED);
}

// No property ID is malformed whatever optional_crc says.
TEST(CheckDataMessage, RejectsMissingPropertyWithFlagOff) {
  EXPECT_EQ(check("32\t173", false), DataMessageCheck::DATA_MISSING_FIELDS);
}
TEST(CheckDataMessage, RejectsMissingPropertyWithFlagOn) {
  EXPECT_EQ(check("32\t173", true), DataMessageCheck::DATA_MISSING_FIELDS);
}

// The reason the hub logs when it drops a message.
TEST(DataMessageCheckReason, NamesEachRejection) {
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_MISSING_FIELDS), "Not enough TABs in message");
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_CRC_MISMATCH), "CRC mismatch");
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_CRC_NOT_A_NUMBER), "CRC field is not a number");
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_STX_LOST), "STX lost, the frame read as noise");
}
TEST(DataMessageCheckReason, IsEmptyForRoutedMessages) {
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_ROUTE), "");
  EXPECT_STREQ(data_message_check_reason(DataMessageCheck::DATA_ROUTE_UNCHECKED), "");
}

namespace {

std::string frame_ending_in(const std::string &body, uint8_t last) {
  std::string msg = wire_message(body);
  msg.back() = static_cast<char>(last);
  return msg;
}

bool crc_matches_before(const std::string &body, uint8_t last) {
  std::string msg = frame_ending_in(body, last);
  return crc_matches_before_last_byte(msg.data(), static_cast<int>(msg.size()));
}

FrameEnd end_at(const std::string &body, uint8_t last, AwaitedFrame awaited) {
  std::string msg = frame_ending_in(body, last);
  return frame_end_at(msg.data(), static_cast<int>(msg.size()), last, awaited);
}

const std::string ACK_BODY(1, static_cast<char>(WIRE_ACK));

constexpr AwaitedFrame EVERY_AWAITED[] = {AwaitedFrame::AWAITED_NOTHING, AwaitedFrame::AWAITED_ACK,
                                          AwaitedFrame::AWAITED_DATA};
static_assert(std::size(EVERY_AWAITED) == static_cast<std::size_t>(AwaitedFrame::AWAITED_DATA) + 1,
              "EVERY_AWAITED misses an AwaitedFrame");

}  // namespace

TEST(CrcMatchesBeforeLastByte, MatchesWhenTheWholeCrcCameBeforeIt) {
  EXPECT_TRUE(crc_matches_before(GOOD, etx_with_flipped_bit(1)));
}

TEST(CrcMatchesBeforeLastByte, DoesNotMatchWhileTheLastByteIsTheCrcsLastDigit) {
  EXPECT_FALSE(crc_matches_before(GOOD.substr(0, GOOD.size() - 1), GOOD.back()));
}

TEST(CrcMatchesBeforeLastByte, DoesNotMatchAWrongCrc) {
  EXPECT_FALSE(crc_matches_before(CORRUPTED, etx_with_flipped_bit(1)));
}

TEST(CrcMatchesBeforeLastByte, DoesNotMatchWithoutACrcField) {
  EXPECT_FALSE(crc_matches_before(NO_CRC, etx_with_flipped_bit(1)));
}

// A TAB with bit 0 flipped is the ETX with bit 1 flipped (both 0x08): it comes long before the CRC.
TEST(CrcMatchesBeforeLastByte, DoesNotMatchATabThatArrivedAsAFlippedEtx) {
  EXPECT_FALSE(crc_matches_before("32\t173", etx_with_flipped_bit(1)));
}

TEST(EtxWithFlippedBit, NeverGivesADigit) {
  for (int bit = 0; bit < 8; ++bit) {
    EXPECT_FALSE(is_ascii_digit(static_cast<char>(etx_with_flipped_bit(bit)))) << "bit " << bit;
  }
}

TEST(FrameEndAt, TheEtxEndsAFrameWhateverTheHubAwaits) {
  for (AwaitedFrame awaited : EVERY_AWAITED) {
    EXPECT_EQ(end_at("32\t1", WIRE_ETX, awaited), FrameEnd::FRAME_END_ETX);
  }
}

TEST(FrameEndAt, AnAwaitedAckEndsAtItsThirdByteWhateverItIs) {
  EXPECT_EQ(end_at(ACK_BODY, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_END_GARBLED_ACK_ETX);
  EXPECT_EQ(end_at(ACK_BODY, '3', AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_END_GARBLED_ACK_ETX);
  EXPECT_EQ(end_at(ACK_BODY, WIRE_STX, AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_END_GARBLED_ACK_ETX);
}

TEST(FrameEndAt, AnAckEndsAtAGarbledEtxOnlyWhileTheHubAwaitsOne) {
  EXPECT_EQ(end_at(ACK_BODY, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_NOTHING), FrameEnd::FRAME_OPEN);
  EXPECT_EQ(end_at(ACK_BODY, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_OPEN);
}

TEST(FrameEndAt, AnAwaitedAckEndsAtNoLaterByte) {
  EXPECT_EQ(end_at(ACK_BODY + "3", etx_with_flipped_bit(1), AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_OPEN);
}

TEST(FrameEndAt, AnStxEndsTheAwaitedDataFrame) {
  EXPECT_EQ(end_at("32\t1", WIRE_STX, AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_END_GARBLED_DATA_ETX);
}

TEST(FrameEndAt, TheDataFramesOwnStxEndsNothing) {
  const char stx = static_cast<char>(WIRE_STX);
  EXPECT_EQ(frame_end_at(&stx, 1, WIRE_STX, AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_OPEN);
}

TEST(FrameEndAt, AnStxEndsNoFrameUnlessTheHubAwaitsData) {
  EXPECT_EQ(end_at("32\t1", WIRE_STX, AwaitedFrame::AWAITED_NOTHING), FrameEnd::FRAME_OPEN);
  EXPECT_EQ(end_at("32\t1", WIRE_STX, AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_OPEN);
}

TEST(FrameEndAt, AnyFlippedEtxEndsTheAwaitedDataFrameAfterAMatchingCrc) {
  for (int bit = 0; bit < 8; ++bit) {
    EXPECT_EQ(end_at(GOOD, etx_with_flipped_bit(bit), AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_END_GARBLED_DATA_ETX)
        << "bit " << bit;
  }
}

TEST(FrameEndAt, AByteAfterAMatchingCrcEndsNoFrameUnlessTheHubAwaitsData) {
  EXPECT_EQ(end_at(GOOD, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_NOTHING), FrameEnd::FRAME_OPEN);
  EXPECT_EQ(end_at(GOOD, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_ACK), FrameEnd::FRAME_OPEN);
}

TEST(FrameEndAt, AByteAfterABadCrcEndsNoFrame) {
  EXPECT_EQ(end_at(CORRUPTED, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_OPEN);
}

// The damaged body's CRC is the first digits of the CRC field on the wire.
TEST(FrameEndAt, ADigitAfterACrcThatMatchesOnlyTheStartOfItsFieldEndsNoFrame) {
  const std::string head = "32\t173\t10\t";
  const std::string covered = std::string(1, static_cast<char>(WIRE_STX)) + head;
  const std::string crc = std::to_string(GetXModemCRC(covered.data(), covered.size()));

  ASSERT_EQ(end_at(head + crc, etx_with_flipped_bit(1), AwaitedFrame::AWAITED_DATA),
            FrameEnd::FRAME_END_GARBLED_DATA_ETX);
  EXPECT_EQ(end_at(head + crc, '7', AwaitedFrame::AWAITED_DATA), FrameEnd::FRAME_OPEN);
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
