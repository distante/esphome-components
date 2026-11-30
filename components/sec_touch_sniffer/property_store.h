#pragma once

// Plain C++, no ESPHome includes: built on the host by tests/cpp/test_property_store.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <string_view>

#include "../sec_touch/scan_outcome.h"
#include "history_pool.h"
#include "property_slots.h"

namespace esphome {
namespace sec_touch {

/// The reason the sniffer's warning for a RECORD_POOL_FULL gives.
constexpr const char *RAW_VALUE_POOL_FULL_LOG_TEXT = "no room in the raw value pool";

enum class RecordResult : uint8_t {
  /// First message for the ID.
  RECORD_NEW,
  /// The raw bytes differ from the current raw value.
  RECORD_CHANGED,
  /// Same raw bytes: only `last_seen`, `seq` and the command id moved, and FLAG_POOL_FULL cleared.
  RECORD_UNCHANGED,
  /// The ID has no slot, so the message was counted in `dropped()` and not stored.
  RECORD_DROPPED,
  /// Not stored: the store is not allocated, or the value is longer than RAW_VALUE_CAP, which the hub's frame buffer
  /// can't deliver.
  RECORD_REJECTED,
  /// Not stored: the raw value pool has no room for it. The record keeps its previous value and FLAG_POOL_FULL goes on
  /// with this message.
  RECORD_POOL_FULL,
  /// Not stored, as RECORD_POOL_FULL, but FLAG_POOL_FULL was already on.
  RECORD_STILL_POOL_FULL,
};

/// A property record's fixed-size fields. Times are device uptime in seconds.
struct PropertyFields {
  uint32_t first_seen_s;
  uint32_t last_seen_s;
  uint32_t last_changed_s;
  uint32_t query_status_at_s;
  uint32_t change_count;
  /// The store's `seq` at this record's latest update.
  uint32_t seq;
  uint16_t command_id;
  /// Meaningful only with FLAG_QUERIED set; unqueried otherwise.
  ScanOutcome query_status;
  uint8_t raw_len;
  uint8_t flags;
  /// Where the raw value starts in the raw value pool.
  uint16_t raw_offset;
};
static_assert(sizeof(PropertyFields) == 8 * sizeof(uint32_t), "raw_offset keeps PropertyFields at 32 B");

/// One property record per ID 0..MAX_PROPERTY_ID, in two blocks allocated once: the fields, and the raw value pool,
/// which packs the current values end to end. The history pool is a third block, allocated only on request.
class PropertyStore {
 public:
  static constexpr uint8_t FLAG_SEEN = 1 << 0;
  static constexpr uint8_t FLAG_QUERIED = 1 << 1;
  /// The latest value did not fit the raw value pool. Cleared once a value of the record is stored, the stored value
  /// arrives again, or the store is cleared.
  static constexpr uint8_t FLAG_POOL_FULL = 1 << 2;

  /// Allocates the record blocks, a raw value pool of `raw_pool_bytes`, and the history pool when `with_history`.
  /// Until then every message is dropped. Fails on a pool over RAW_VALUE_POOL_MAX_BYTES.
  ///
  /// Heap, despite "avoid dynamic memory allocation": the sniffer is a development tool, flashed to discover
  /// properties rather than kept on every device. Each block is allocated once at setup and never freed, so the heap
  /// does not fragment at runtime; separate blocks stay under 16 KB each, and a failed allocation marks the component
  /// failed instead of crashing.
  bool allocate(size_t raw_pool_bytes, bool with_history) {
    if (raw_pool_bytes > static_cast<size_t>(RAW_VALUE_POOL_MAX_BYTES)) {
      return false;
    }
    if (this->fields_ == nullptr) {
      this->fields_.reset(new (std::nothrow) PropertyFields[PROPERTY_SLOTS]());
      this->raw_.reset(new (std::nothrow) char[raw_pool_bytes]);
      this->raw_pool_bytes_ = raw_pool_bytes;
    }
    if (with_history && !this->history_.allocate()) {
      return false;
    }
    return this->is_allocated();
  }

  bool is_allocated() const { return this->fields_ != nullptr && this->raw_ != nullptr; }

  /// Records a data message. A change is any difference in the raw bytes; a different command id alone is not.
  RecordResult record_message(int command_id, int property_id, std::string_view raw, uint32_t now_s) {
    if (!this->has_slot_(property_id)) {
      this->dropped_++;
      return RecordResult::RECORD_DROPPED;
    }
    // Rejected rather than truncated: raw values are byte-exact.
    if (raw.size() > RAW_VALUE_CAP || !this->is_allocated()) {
      return RecordResult::RECORD_REJECTED;
    }
    PropertyFields &f = this->fields_[property_id];
    f.command_id = static_cast<uint16_t>(command_id);
    f.last_seen_s = now_s;
    f.seq = ++this->seq_;

    const bool seen = (f.flags & FLAG_SEEN) != 0;
    if (seen && this->raw_value(property_id) == raw) {
      f.flags &= ~FLAG_POOL_FULL;
      return RecordResult::RECORD_UNCHANGED;
    }
    const size_t freed = seen ? f.raw_len : 0;
    if (this->raw_used_ - freed + raw.size() > this->raw_pool_bytes_) {
      if ((f.flags & FLAG_POOL_FULL) != 0) {
        return RecordResult::RECORD_STILL_POOL_FULL;
      }
      f.flags |= FLAG_POOL_FULL;
      return RecordResult::RECORD_POOL_FULL;
    }
    f.flags &= ~FLAG_POOL_FULL;

    if (!seen) {
      f.flags |= FLAG_SEEN;
      f.first_seen_s = now_s;
      f.last_changed_s = now_s;
      this->store_raw_(property_id, raw);
      return RecordResult::RECORD_NEW;
    }

    this->history_.push(static_cast<uint8_t>(property_id), f.last_changed_s, this->raw_value(property_id));
    f.last_changed_s = now_s;
    f.change_count++;
    this->store_raw_(property_id, raw);
    return RecordResult::RECORD_CHANGED;
  }

  /// Records the outcome of the sniffer's own scan query. A failure leaves the raw value, history and change count.
  void record_query(int property_id, ScanOutcome outcome, uint32_t now_s) {
    if (!this->has_slot_(property_id) || !this->is_allocated()) {
      return;
    }
    PropertyFields &f = this->fields_[property_id];
    f.flags |= FLAG_QUERIED;
    f.query_status = outcome;
    f.query_status_at_s = now_s;
    f.seq = ++this->seq_;
  }

  /// Forgets every record, the history and the dropped count, as after a reboot; the blocks stay allocated. `seq` is
  /// kept, so it never goes down for a page polling with an old `since`.
  void clear() {
    if (this->is_allocated()) {
      std::fill_n(this->fields_.get(), PROPERTY_SLOTS, PropertyFields{});
    }
    this->raw_used_ = 0;
    this->history_.clear();
    this->dropped_ = 0;
  }

  /// Only call with an ID 0..MAX_PROPERTY_ID on an allocated store.
  const PropertyFields &fields(int id) const { return this->fields_[id]; }
  bool has_raw_value(int id) const { return (this->fields_[id].flags & FLAG_SEEN) != 0; }
  /// False while the query status is `unqueried`.
  bool is_queried(int id) const { return (this->fields_[id].flags & FLAG_QUERIED) != 0; }
  bool is_pool_full(int id) const { return (this->fields_[id].flags & FLAG_POOL_FULL) != 0; }
  std::string_view raw_value(int id) const {
    const PropertyFields &f = this->fields_[id];
    return std::string_view(this->raw_.get() + f.raw_offset, f.raw_len);
  }
  size_t raw_pool_bytes() const { return this->raw_pool_bytes_; }

  /// Goes up on every record update, `last_seen` included.
  uint32_t seq() const { return this->seq_; }
  /// Messages for IDs above MAX_PROPERTY_ID.
  uint32_t dropped() const { return this->dropped_; }
  const HistoryPool &history() const { return this->history_; }

 protected:
  static bool has_slot_(int id) { return id >= 0 && id <= MAX_PROPERTY_ID; }
  /// Stores `raw` as the record's value; the caller has checked that it fits. A value of the same length is
  /// overwritten in place; any other moves to the end of the pool.
  void store_raw_(int id, std::string_view raw) {
    PropertyFields &f = this->fields_[id];
    if (f.raw_len == raw.size()) {
      std::memcpy(this->raw_.get() + f.raw_offset, raw.data(), raw.size());
      return;
    }
    this->remove_raw_(f);
    f.raw_offset = static_cast<uint16_t>(this->raw_used_);
    f.raw_len = static_cast<uint8_t>(raw.size());
    std::memcpy(this->raw_.get() + this->raw_used_, raw.data(), raw.size());
    this->raw_used_ += raw.size();
  }

  /// Closes the gap the record's value leaves, moving every value after it down. One memmove of at most the pool.
  void remove_raw_(PropertyFields &removed) {
    const size_t offset = removed.raw_offset;
    const size_t len = removed.raw_len;
    if (len == 0) {
      return;
    }
    char *pool = this->raw_.get();
    std::memmove(pool + offset, pool + offset + len, this->raw_used_ - offset - len);
    this->raw_used_ -= len;
    removed.raw_len = 0;
    for (size_t id = 0; id < PROPERTY_SLOTS; id++) {
      PropertyFields &f = this->fields_[id];
      if (f.raw_offset > offset) {
        f.raw_offset = static_cast<uint16_t>(f.raw_offset - len);
      }
    }
  }

  std::unique_ptr<PropertyFields[]> fields_;
  std::unique_ptr<char[]> raw_;
  size_t raw_pool_bytes_{0};
  /// Bytes of the raw value pool in use, from its start.
  size_t raw_used_{0};
  HistoryPool history_;
  uint32_t seq_{0};
  uint32_t dropped_{0};
};

}  // namespace sec_touch
}  // namespace esphome
