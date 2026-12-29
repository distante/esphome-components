#pragma once

// Plain C++, no ESPHome includes, so host tests build it.

#include <cstdint>
#include <string_view>

#include "../sec_touch/uri_query.h"

namespace esphome {
namespace sec_touch {

enum class ControlMethod : uint8_t { METHOD_GET, METHOD_OTHER };

enum class ControlRoute : uint8_t { ROUTE_NONE, ROUTE_PAGE };

constexpr std::string_view CONTROL_PAGE_PATH = "/";

/// Which control page request `uri` (path and query, as received) is. `stock_ui_query` is the `key=value` marker
/// that leaves `/` to the stock UI; ROUTE_NONE lets the next handler answer. While the captive portal is active,
/// `/` is the portal's Wi-Fi setup page.
inline ControlRoute control_route(ControlMethod method, std::string_view uri, std::string_view stock_ui_query,
                                  bool captive_portal_active) {
  if (method != ControlMethod::METHOD_GET || captive_portal_active) {
    return ControlRoute::ROUTE_NONE;
  }
  if (uri.substr(0, uri.find('?')) != CONTROL_PAGE_PATH) {
    return ControlRoute::ROUTE_NONE;
  }
  const size_t equals = stock_ui_query.find('=');
  if (query_value(uri, stock_ui_query.substr(0, equals)) == stock_ui_query.substr(equals + 1)) {
    return ControlRoute::ROUTE_NONE;
  }
  return ControlRoute::ROUTE_PAGE;
}

}  // namespace sec_touch
}  // namespace esphome
