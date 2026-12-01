#pragma once

// Plain C++, no ESPHome includes: built on the host by tests/cpp/test_link_problem.

#include <cstdint>
#include "scan_outcome.h"

namespace esphome {
namespace sec_touch {

/// Starts the hub's warning when the panel link problem is raised.
constexpr const char *LINK_PROBLEM_RAISED_LOG = "Panel link problem raised";
/// Starts the hub's info line when the panel link problem clears.
constexpr const char *LINK_PROBLEM_CLEARED_LOG = "Panel link problem cleared";

/// What a LinkProblemTracker call did to the panel link problem.
enum class LinkProblemChange : uint8_t {
  LINK_PROBLEM_UNCHANGED,
  LINK_PROBLEM_RAISED,
  LINK_PROBLEM_CLEARED,
};

/// Tracks the panel link problem (GLOSSARY.md). Times are millis() readings. Only a timeout raises it, so no timer runs
/// between timeouts.
class LinkProblemTracker {
 public:
  /// How long the panel gives no good answer before a timeout raises the problem.
  void set_after_ms(uint32_t ms) { this->after_ms_ = ms; }
  uint32_t get_after_ms() const { return this->after_ms_; }
  /// Called at setup: no problem, and the clock starts now.
  void start(uint32_t now) {
    this->last_good_ms_ = now;
    this->raised_ = false;
    this->scanning_ = false;
  }
  /// Called by the hub whenever a task ends. `dropped`: BaseTask::dropped, a task thrown away when scan mode starts or
  /// ends, which says nothing about the link.
  LinkProblemChange record(TaskEnd end, bool dropped, uint32_t now) {
    if (this->scanning_ || dropped) {
      return LinkProblemChange::LINK_PROBLEM_UNCHANGED;
    }
    if (end == TaskEnd::TASK_END_ANSWERED) {
      this->last_good_ms_ = now;
      return this->set_raised_(false);
    }
    if (end != TaskEnd::TASK_END_TIMEOUT || now - this->last_good_ms_ < this->after_ms_) {
      return LinkProblemChange::LINK_PROBLEM_UNCHANGED;
    }
    return this->set_raised_(true);
  }
  /// Called by the hub when scan mode turns on: the state freezes and the clock pauses.
  void begin_scan(uint32_t now) {
    if (this->scanning_) {
      return;
    }
    this->scanning_ = true;
    this->scan_start_ms_ = now;
  }
  /// Called by the hub when scan mode turns off: the clock resumes where it stopped.
  void end_scan(uint32_t now) {
    if (!this->scanning_) {
      return;
    }
    this->scanning_ = false;
    this->last_good_ms_ += now - this->scan_start_ms_;
  }
  bool is_raised() const { return this->raised_; }

 protected:
  LinkProblemChange set_raised_(bool raised) {
    if (this->raised_ == raised) {
      return LinkProblemChange::LINK_PROBLEM_UNCHANGED;
    }
    this->raised_ = raised;
    return raised ? LinkProblemChange::LINK_PROBLEM_RAISED : LinkProblemChange::LINK_PROBLEM_CLEARED;
  }

  uint32_t after_ms_{0};
  /// The last good answer or setup, moved later by the time spent scanning since.
  uint32_t last_good_ms_{0};
  uint32_t scan_start_ms_{0};
  bool scanning_{false};
  bool raised_{false};
};

}  // namespace sec_touch
}  // namespace esphome
