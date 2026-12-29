#pragma once

// Plain C++, no ESPHome includes, so host tests build it.

#include <cstdint>

namespace esphome {
namespace sec_touch {

/// A request's HTTP method, as the page routes tell them apart.
enum class HttpMethod : uint8_t { METHOD_GET, METHOD_POST, METHOD_OTHER };

}  // namespace sec_touch
}  // namespace esphome
