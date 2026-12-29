#pragma once

// Plain C++, no ESPHome includes, so host tests build it.

#include <cstdint>
#include <string_view>

#include "../sec_touch/http_method.h"
#include "../sec_touch/uri_query.h"

namespace esphome {
namespace sec_touch {

enum class ControlRoute : uint8_t { ROUTE_NONE, ROUTE_PAGE };

constexpr std::string_view CONTROL_PAGE_PATH = "/";

/// Which control page request `uri` (path and query, as received) is. `stock_ui_query` is the `key=value` marker
/// that leaves `/` to the stock UI; ROUTE_NONE lets the next handler answer. While the captive portal is active, `/`
/// gets ROUTE_NONE too. In AP-only mode the portal's handler comes before this one and answers every GET anyway. On a
/// fallback AP it comes after web_server's, so the stock UI answers `/`, as it does without sec_touch_web, and the
/// portal answers the GETs no other handler takes (the phones' probe URLs).
inline ControlRoute control_route(HttpMethod method, std::string_view uri, std::string_view stock_ui_query,
                                  bool captive_portal_active) {
  if (method != HttpMethod::METHOD_GET || captive_portal_active) {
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
