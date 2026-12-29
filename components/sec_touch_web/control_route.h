#pragma once

// Plain C++, no ESPHome includes, so host tests build it.

#include <cstdint>
#include <string_view>

#include "../sec_touch/http_method.h"
#include "../sec_touch/protocol_ids.h"
#include "../sec_touch/uri_query.h"

namespace esphome {
namespace sec_touch {

enum class ControlRoute : uint8_t { ROUTE_NONE, ROUTE_PAGE, ROUTE_MODE };

constexpr std::string_view CONTROL_PAGE_PATH = "/";
constexpr std::string_view CONTROL_MODE_PATH = "/sec_touch/mode";

/// Longest `mode` a mode write takes, as sent (percent-encoded): room for every mode select option.
constexpr size_t MODE_VALUE_CAP = 32;

/// Why a mode write is a 400. Nothing is written.
enum class ModeRequestError : uint8_t {
  MODE_REQUEST_OK,
  /// `fan_number` missing, not a number, or outside 1..FAN_LEVEL_IDS.size().
  MODE_REQUEST_BAD_FAN_NUMBER,
  /// `mode` missing, empty, or longer than MODE_VALUE_CAP.
  MODE_REQUEST_BAD_MODE,
};

/// A parsed POST to CONTROL_MODE_PATH, `?fan_number=<n>&mode=<option>`. `fan_number` and `mode` are meaningful only
/// without an error; `mode` points into the URI and is still percent-encoded.
struct ModeRequest {
  ModeRequestError error;
  uint8_t fan_number;
  std::string_view mode;
};

inline ModeRequest mode_request_from(std::string_view uri) {
  ModeRequest request{ModeRequestError::MODE_REQUEST_OK, 0, {}};
  const auto fan_number_text = query_value(uri, "fan_number");
  const auto fan_number =
      fan_number_text.has_value() ? parse_bounded_uint(*fan_number_text, FAN_LEVEL_IDS.size()) : std::nullopt;
  if (!fan_number.has_value() || *fan_number == 0) {
    request.error = ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER;
    return request;
  }
  const auto mode = query_value(uri, "mode");
  if (!mode.has_value() || mode->empty() || mode->size() > MODE_VALUE_CAP) {
    request.error = ModeRequestError::MODE_REQUEST_BAD_MODE;
    return request;
  }
  request.fan_number = static_cast<uint8_t>(*fan_number);
  request.mode = *mode;
  return request;
}

/// Which control page request `uri` (path and query, as received) is: a POST to CONTROL_MODE_PATH is a mode write
/// whatever its query and the captive portal, a GET of CONTROL_PAGE_PATH the page. `stock_ui_query` is the `key=value`
/// marker that leaves `/` to the stock UI; ROUTE_NONE lets the next handler answer. While the captive portal is active,
/// `/` gets ROUTE_NONE too. In AP-only mode the portal's handler comes before this one and answers every GET anyway. On
/// a fallback AP it comes after web_server's, so the stock UI answers `/`, as it does without sec_touch_web, and the
/// portal answers the GETs no other handler takes (the phones' probe URLs).
inline ControlRoute control_route(HttpMethod method, std::string_view uri, std::string_view stock_ui_query,
                                  bool captive_portal_active) {
  const std::string_view path = uri.substr(0, uri.find('?'));
  if (method == HttpMethod::METHOD_POST) {
    return path == CONTROL_MODE_PATH ? ControlRoute::ROUTE_MODE : ControlRoute::ROUTE_NONE;
  }
  if (method != HttpMethod::METHOD_GET || captive_portal_active) {
    return ControlRoute::ROUTE_NONE;
  }
  if (path != CONTROL_PAGE_PATH) {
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
