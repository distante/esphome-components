#pragma once

// Plain C++, no ESPHome includes: built on the host by tests/cpp/test_data_message.

#include <cstdint>

#include "ascii_digit.h"
#include "message_crc.h"

namespace esphome {
namespace sec_touch {

/// Wire bytes (readme.md, "UART Messages"). _definitions.h names them STX, ETX, ACK, NAK and TAB for the hub.
constexpr uint8_t WIRE_STX = 0x02;
/// The panel ends a frame with a line feed ('\n'), not with ASCII ETX (0x03).
constexpr uint8_t WIRE_ETX = 0x0A;
constexpr uint8_t WIRE_ACK = 0x06;
constexpr uint8_t WIRE_NAK = 0x15;
constexpr uint8_t WIRE_TAB = 0x09;

/// Longest value a SET carries. SetDataTask holds it with its NUL, which fits a date or a clock ("13:47:00").
constexpr const int SET_VALUE_CAP = 15;

/// Shortest frame that can be a data message: `[STX]` + at least five bytes + `[ETX]`. Anything shorter is an ACK,
/// a NAK, or corruption.
constexpr const int DATA_MESSAGE_MIN_LEN = 7;

/// Bytes in the hub's frame buffers, incoming and outgoing. The last byte is left unused (the outgoing one takes
/// snprintf's NUL), so a frame is at most MAX_FRAME_LEN bytes.
constexpr const int FRAME_BUFFER_SIZE = 64;
constexpr const int MAX_FRAME_LEN = FRAME_BUFFER_SIZE - 1;

/// Fewest bytes around the value in a data message the hub routes: STX, the TABs after the command and property IDs
/// (both may be empty), and ETX, with no CRC field.
constexpr const int DATA_MESSAGE_MIN_OVERHEAD = 4;

/// Longest value a data message the hub routes can carry.
constexpr const int MAX_DATA_VALUE_LEN = MAX_FRAME_LEN - DATA_MESSAGE_MIN_OVERHEAD;

/// Positions of the first three TABs in a data message `[STX]cmd[TAB]prop[TAB]value[TAB]crc[ETX]`, -1 when absent.
/// TABs are found left to right, so `tab2 == -1` implies `tab3 == -1`.
struct DataMessageTabs {
  int tab1 = -1;
  int tab2 = -1;
  int tab3 = -1;
};

/// What the hub does with a data message.
enum class DataMessageCheck : uint8_t {
  /// The CRC field matches: route the message.
  DATA_ROUTE,
  /// No CRC field and `optional_crc: true`: route the message unchecked.
  DATA_ROUTE_UNCHECKED,
  /// Not enough TABs: no property ID, or no CRC field with `optional_crc: false`.
  DATA_MISSING_FIELDS,
  /// The CRC field is a number, but not the CRC of the message.
  DATA_CRC_MISMATCH,
  /// The CRC field is empty, not decimal digits, or above 65535.
  DATA_CRC_NOT_A_NUMBER,
  /// After the panel's ACK of a GET, an ETX ended bytes that never began with STX: the data frame lost its STX.
  DATA_STX_LOST,
};

/// Finds the first three TABs in `buf[0..len)`.
inline DataMessageTabs find_data_message_tabs(const char *buf, int len) {
  DataMessageTabs tabs;
  int found = 0;
  for (int i = 0; i < len && found < 3; ++i) {
    if (buf[i] != static_cast<char>(WIRE_TAB)) {
      continue;
    }
    if (found == 0) {
      tabs.tab1 = i;
    } else if (found == 1) {
      tabs.tab2 = i;
    } else {
      tabs.tab3 = i;
    }
    ++found;
  }
  return tabs;
}

/// Decides whether a data message is routed. `buf` holds the whole message, STX at `buf[0]` to ETX at
/// `buf[len - 1]`. Any byte that stands for the ETX checks the same: check_message_crc never reads it, and
/// find_data_message_tabs reads it only as a possible TAB, which changes no result. With three TABs before it, the
/// search stops first; with fewer, the CRC can't match either way; and no flipped bit turns the ETX into a TAB.
/// `optional_crc` only matters when the CRC field is missing: a CRC that is there is always checked.
inline DataMessageCheck check_data_message(const char *buf, int len, const DataMessageTabs &tabs, bool optional_crc) {
  if (tabs.tab1 == -1 || tabs.tab2 == -1) {
    return DataMessageCheck::DATA_MISSING_FIELDS;
  }
  if (tabs.tab3 == -1) {
    return optional_crc ? DataMessageCheck::DATA_ROUTE_UNCHECKED : DataMessageCheck::DATA_MISSING_FIELDS;
  }

  const CrcCheck crc = check_message_crc(buf, len, tabs.tab3);
  if (crc == CrcCheck::CRC_MISMATCH) {
    return DataMessageCheck::DATA_CRC_MISMATCH;
  }
  if (crc == CrcCheck::CRC_NOT_A_NUMBER) {
    return DataMessageCheck::DATA_CRC_NOT_A_NUMBER;
  }
  return DataMessageCheck::DATA_ROUTE;
}

/// Whether `buf[0..len - 1)` is a whole data message with a matching CRC, so `buf[len - 1]` stands where its ETX
/// belongs. For an undamaged frame, never true one digit early: the CRC is written without leading zeros, so a field
/// still missing digits is a smaller number. A damaged frame's CRC can equal the first digits of its field.
inline bool crc_matches_before_last_byte(const char *buf, int len) {
  return check_data_message(buf, len, find_data_message_tabs(buf, len), false) == DataMessageCheck::DATA_ROUTE;
}

/// The ETX with bit `bit` (0-7) flipped, as a noisy line delivers it.
constexpr uint8_t etx_with_flipped_bit(int bit) { return static_cast<uint8_t>(WIRE_ETX ^ (1u << bit)); }

/// Which of the panel's frames the hub waits for.
enum class AwaitedFrame : uint8_t {
  /// The hub waits for no reply.
  AWAITED_NOTHING,
  /// The panel's ACK of the request in flight.
  AWAITED_ACK,
  /// The data frame of the GET the panel ACKed.
  AWAITED_DATA,
};

/// How a byte read into an open frame leaves it.
enum class FrameEnd : uint8_t {
  /// The frame goes on.
  FRAME_OPEN,
  /// The byte is the ETX.
  FRAME_END_ETX,
  /// The frame is the panel's ACK, and the byte its ETX, garbled.
  FRAME_END_GARBLED_ACK_ETX,
  /// The byte is the data frame's ETX, garbled.
  FRAME_END_GARBLED_DATA_ETX,
};

/// How `byte`, just read into the open frame `buf[0..len)` at `buf[len - 1]`, leaves that frame. `buf[len - 1]` is
/// read only as a possible TAB, which changes no result (check_data_message), so a byte a full buffer could not store
/// still counts.
///
/// A flipped bit can turn the ETX into another byte, and no more bytes come: the frame would wait for the watchdog.
/// So a byte also ends the frame as its garbled ETX when:
/// - the hub awaits the ACK, and the byte comes right after `[STX][ACK]`;
/// - the hub awaits the data frame, and the byte is an STX, which a data frame never carries inside;
/// - the hub awaits the data frame, and the bytes before it end in a matching CRC (crc_matches_before_last_byte),
///   unless it is a digit, which may be the field's next one: no flipped bit turns the ETX into a digit.
inline FrameEnd frame_end_at(const char *buf, int len, uint8_t byte, AwaitedFrame awaited) {
  if (byte == WIRE_ETX) {
    return FrameEnd::FRAME_END_ETX;
  }
  if (awaited == AwaitedFrame::AWAITED_ACK) {
    const bool after_ack =
        len == 3 && static_cast<uint8_t>(buf[0]) == WIRE_STX && static_cast<uint8_t>(buf[1]) == WIRE_ACK;
    return after_ack ? FrameEnd::FRAME_END_GARBLED_ACK_ETX : FrameEnd::FRAME_OPEN;
  }
  // len < 2: the frame's own STX, at buf[0], must not end it.
  if (awaited != AwaitedFrame::AWAITED_DATA || len < 2) {
    return FrameEnd::FRAME_OPEN;
  }
  if (byte == WIRE_STX) {
    return FrameEnd::FRAME_END_GARBLED_DATA_ETX;
  }
  if (is_ascii_digit(static_cast<char>(byte)) || !crc_matches_before_last_byte(buf, len)) {
    return FrameEnd::FRAME_OPEN;
  }
  return FrameEnd::FRAME_END_GARBLED_DATA_ETX;
}

/// Why a data message was rejected, for logs. Empty for the two checks that route the message.
inline const char *data_message_check_reason(DataMessageCheck check) {
  switch (check) {
    case DataMessageCheck::DATA_ROUTE:
    case DataMessageCheck::DATA_ROUTE_UNCHECKED:
      return "";
    case DataMessageCheck::DATA_MISSING_FIELDS:
      return "Not enough TABs in message";
    case DataMessageCheck::DATA_CRC_MISMATCH:
      return "CRC mismatch";
    case DataMessageCheck::DATA_CRC_NOT_A_NUMBER:
      return "CRC field is not a number";
    case DataMessageCheck::DATA_STX_LOST:
      return "STX lost, the frame read as noise";
  }
  return "";
}

}  // namespace sec_touch
}  // namespace esphome
