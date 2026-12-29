#pragma once

// Plain C++, no ESPHome includes: shared by the property store and the history pool.
// ../sec_touch/header_reader.py parses it for sniffer_page.py at every build: keep its declarations in the forms that
// file's docstring lists.

#include <cstddef>
#include <cstdint>

#include "../sec_touch/data_message.h"

namespace esphome {
namespace sec_touch {

/// The highest property ID with a slot. Messages for higher IDs are dropped.
constexpr int MAX_PROPERTY_ID = 255;
static_assert(MAX_PROPERTY_ID <= UINT8_MAX, "the history pool stores a property ID in a byte");
/// Property IDs the sniffer records: one slot per ID 0..MAX_PROPERTY_ID.
constexpr size_t PROPERTY_SLOTS = MAX_PROPERTY_ID + 1;

/// Longest raw value kept, never truncated: the longest value the hub's frame buffer can deliver. The history pool
/// keeps no longer value either.
constexpr size_t RAW_VALUE_CAP = MAX_DATA_VALUE_LEN;
static_assert(RAW_VALUE_CAP <= UINT8_MAX,
              "PropertyFields::raw_len and HistoryPool entries hold a raw length in a byte");

/// The largest raw value pool worth allocating: every ID at its longest value. A literal, so the sniffer's codegen can
/// read it as the upper bound of `raw_value_pool_bytes`; the assert keeps it equal to the product.
constexpr int RAW_VALUE_POOL_MAX_BYTES = 15104;
static_assert(static_cast<size_t>(RAW_VALUE_POOL_MAX_BYTES) == PROPERTY_SLOTS * RAW_VALUE_CAP,
              "RAW_VALUE_POOL_MAX_BYTES is every ID at its longest value");
static_assert(RAW_VALUE_POOL_MAX_BYTES <= UINT16_MAX, "PropertyFields::raw_offset holds a pool offset in 16 bits");

}  // namespace sec_touch
}  // namespace esphome
