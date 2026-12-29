#pragma once

// For the components that serve pages over web_server_base (ESP32 only). The hub's sources don't include it, but
// ESPHome's esphome.h does in every ESP32 build with web_server_base.

#include <cstddef>
#include <cstdint>
#include "esphome/components/web_server_base/web_server_base.h"
#include "http_method.h"

namespace esphome {
namespace sec_touch {

inline HttpMethod http_method_of(const AsyncWebServerRequest &request) {
  if (request.method() == HTTP_GET) {
    return HttpMethod::METHOD_GET;
  }
  if (request.method() == HTTP_POST) {
    return HttpMethod::METHOD_POST;
  }
  return HttpMethod::METHOD_OTHER;
}

/// Answers `request` with a gzipped HTML page straight from flash, as web_server serves its own page.
inline void send_gzipped_page(AsyncWebServerRequest *request, const uint8_t *page, size_t size) {
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", page, size);
  response->addHeader("Content-Encoding", "gzip");
  request->send(response);
}

}  // namespace sec_touch
}  // namespace esphome
