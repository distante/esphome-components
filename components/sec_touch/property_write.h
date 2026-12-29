#pragma once

// Plain C++, no ESPHome includes, so it builds on the host: how a write of one property ID failed, the types of a
// pair's `write_failed` event (components/sec_touch/readme.md, "Write failures"), and the read-back that decides it.
// header_reader.py parses this header at every build: keep its declarations in the forms that file's docstring lists.

#include <array>
#include <cstdint>
#include <optional>

#include "scan_outcome.h"

namespace esphome {
namespace sec_touch {

/// Why a write failed. The order matches WRITE_FAILURE_NAMES.
enum class WriteFailure : uint8_t {
  /// The SET got a NAK.
  REFUSED,
  /// Nothing confirmed the write: the SET or its read-back GET got no answer to use, or couldn't be queued.
  TIMEOUT,
  /// The read-back differs from what was sent.
  NOT_KEPT,
  /// The fresh mask GET failed; nothing was written.
  MASK_UNREADABLE,
};

/// The `write_failed` event types, by WriteFailure: the event entity's types and the names the log shows.
inline constexpr std::array<const char *, 4> WRITE_FAILURE_NAMES = {"refused", "timeout", "not_kept",
                                                                    "mask_unreadable"};

constexpr const char *write_failure_name(WriteFailure failure) {
  return WRITE_FAILURE_NAMES[static_cast<uint8_t>(failure)];
}

/// How a SET that ended with `end` failed, or nullopt when it did not. A reply that couldn't be parsed is no failure:
/// the read-back decides whether the write landed.
constexpr std::optional<WriteFailure> set_write_failure(TaskEnd end) {
  switch (end) {
    case TaskEnd::TASK_END_NAK:
      return WriteFailure::REFUSED;
    case TaskEnd::TASK_END_TIMEOUT:
      return WriteFailure::TIMEOUT;
    case TaskEnd::TASK_END_ANSWERED:
    case TaskEnd::TASK_END_MALFORMED:
      return std::nullopt;
  }
  return std::nullopt;
}

/// The answer PropertyWrite::answered() takes for a value the meaning rule marks unexpected.
inline constexpr int UNEXPECTED_ANSWER = -1;

/**
 * One property ID's write, from its SET to the read-back that confirms it. The caller queues the SET and the read-back
 * GET, tells it how each ended and what the ID answered, and reports the failures it hands back. Every failed SET of
 * the ID reports, an older one still in flight too; only the ID's latest SET gets the read-back.
 */
class PropertyWrite {
 public:
  /// How a SET of the ID ended.
  struct SetEnd {
    /// The failure to report, or nullopt.
    std::optional<WriteFailure> failure;
    /// It was the ID's latest SET.
    bool latest;
    /// Queue a read-back GET of the ID now, then call read_back_queued().
    bool read_back;
  };
  /// What an answer of the ID means for the write.
  struct Answer {
    /// The answer equals what the latest SET sent.
    bool matched;
    /// The failure to report, or nullopt.
    std::optional<WriteFailure> failure;
  };

  /// A SET of `expected` was queued with `ticket`, NO_TICKET when none could be queued. Returns the failure to report.
  std::optional<WriteFailure> set_queued(int expected, uint32_t ticket) {
    this->expected_ = expected;
    this->set_ticket_ = ticket;
    // An earlier SET's read-back still waiting compares nothing now: the new SET gets its own.
    this->armed_ = false;
    if (ticket == NO_TICKET) {
      return WriteFailure::TIMEOUT;
    }
    return std::nullopt;
  }
  /// The SET with `ticket` ended with `end`; `dropped` when it left the queue unsent (BaseTask::dropped). A SET without
  /// a ticket was queued outside this write: never its latest.
  SetEnd set_ended(uint32_t ticket, TaskEnd end, bool dropped) {
    const std::optional<WriteFailure> failure = set_write_failure(end);
    if (ticket == NO_TICKET || ticket != this->set_ticket_) {
      return {failure, false, false};
    }
    this->reported_ = failure.has_value();
    // A dropped SET gets no read-back: it was never sent, or a scan started or stopped while it was in flight.
    this->armed_ = !dropped;
    return {failure, true, !dropped};
  }
  /// The read-back GET set_ended() asked for was queued with `ticket`, NO_TICKET when none could be queued. Returns the
  /// failure to report.
  std::optional<WriteFailure> read_back_queued(uint32_t ticket) {
    if (ticket != NO_TICKET) {
      this->read_back_ticket_ = ticket;
      return std::nullopt;
    }
    // No read-back, nothing to compare: a timeout, unless the SET already reported.
    this->armed_ = false;
    if (this->reported_) {
      return std::nullopt;
    }
    return WriteFailure::TIMEOUT;
  }
  /// The ID answered `actual`, or UNEXPECTED_ANSWER. While the read-back waits, any answer of the ID is the read-back:
  /// it is a read after the SET ended.
  Answer answered(int actual) {
    const bool matched = this->expected_.has_value() && actual == *this->expected_;
    if (!this->armed_) {
      return {matched, std::nullopt};
    }
    this->armed_ = false;
    if (matched || this->reported_) {
      return {matched, std::nullopt};
    }
    return {matched, WriteFailure::NOT_KEPT};
  }
  /// A GET of the ID with `ticket` ended, after any retry get_retry.h allows. When it is the read-back GET and the
  /// read-back still waits, it got no compared answer (unanswered, refused, malformed, or a scan took it): a timeout,
  /// unless the SET already reported. Another GET of the ID changes nothing. Returns the failure to report.
  std::optional<WriteFailure> get_ended(uint32_t ticket) {
    if (!this->armed_ || ticket == NO_TICKET || ticket != this->read_back_ticket_) {
      return std::nullopt;
    }
    this->armed_ = false;
    if (this->reported_) {
      return std::nullopt;
    }
    return WriteFailure::TIMEOUT;
  }

 protected:
  /// What the latest SET sent; nullopt before the first, so no answer matches.
  std::optional<int> expected_{};
  /// From the latest SET's end until the read-back is compared, its GET ends, or a newer SET is queued.
  bool armed_{false};
  /// The latest SET itself failed: its read-back is then no second report.
  bool reported_{false};
  uint32_t set_ticket_{NO_TICKET};
  uint32_t read_back_ticket_{NO_TICKET};
};

}  // namespace sec_touch
}  // namespace esphome
