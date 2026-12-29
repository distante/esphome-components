#include "sec_touch_web.h"

#include "esphome/core/defines.h"
#include "esphome/core/log.h"
#include "esphome/components/web_server_idf/utils.h"
#include "../sec_touch/web_page.h"
#include "control_route.h"

#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
#endif
#ifdef USE_SEC_TOUCH_FAN
#include "../sec_touch/fan/sec_touch_fan.h"
#endif

namespace esphome {
namespace sec_touch {

const char *const SecTouchWeb::TAG = "sec_touch_web";

void SecTouchWeb::setup() {
  web_server_base::global_web_server_base->init();
  web_server_base::global_web_server_base->add_handler(this);
}

void SecTouchWeb::dump_config() {
  ESP_LOGCONFIG(TAG, "SEC-Touch control page:");
  ESP_LOGCONFIG(TAG, "  Stock UI query: %.*s", static_cast<int>(this->stock_ui_query_.size()),
                this->stock_ui_query_.data());
}

static bool captive_portal_active() {
#ifdef USE_CAPTIVE_PORTAL
  return captive_portal::global_captive_portal != nullptr && captive_portal::global_captive_portal->is_active();
#else
  return false;
#endif
}

bool SecTouchWeb::canHandle(AsyncWebServerRequest *request) const {
  // The URI as received, query included: url_to() drops the query the stock UI marker sits in.
  const httpd_req_t *req = *request;
  return control_route(http_method_of(*request), req->uri, this->stock_ui_query_, captive_portal_active()) !=
         ControlRoute::ROUTE_NONE;
}

void SecTouchWeb::handleRequest(AsyncWebServerRequest *request) {
  const httpd_req_t *req = *request;
  switch (control_route(http_method_of(*request), req->uri, this->stock_ui_query_, captive_portal_active())) {
    case ControlRoute::ROUTE_PAGE:
      send_gzipped_page(request, SEC_TOUCH_CONTROL_PAGE, SEC_TOUCH_CONTROL_PAGE_SIZE);
      break;
    case ControlRoute::ROUTE_MODE:
      this->serve_mode_(request);
      break;
    case ControlRoute::ROUTE_NONE:
      // canHandle said yes, but the captive portal can turn on in between.
      request->send(404);
      break;
  }
}

static const char *const BAD_MODE_MESSAGE = "mode must be a mode select option";
static const char *const NO_FAN_MESSAGE = "the page shows no fan with this fan_number";

// 200 once the write is queued for the main loop, as web_server answers its own writes: the outcome reaches the page
// through /events, as the pair's mode_text or the fan's write_failed event.
void SecTouchWeb::serve_mode_(AsyncWebServerRequest *request) {
  const httpd_req_t *req = *request;
  const ModeRequest parsed = mode_request_from(req->uri);
  switch (parsed.error) {
    case ModeRequestError::MODE_REQUEST_OK:
      break;
    case ModeRequestError::MODE_REQUEST_BAD_FAN_NUMBER:
      request->send(400, "text/plain", "fan_number must be a fan pair");
      return;
    case ModeRequestError::MODE_REQUEST_BAD_MODE:
      request->send(400, "text/plain", BAD_MODE_MESSAGE);
      return;
  }
#ifndef USE_SEC_TOUCH_FAN
  request->send(404, "text/plain", NO_FAN_MESSAGE);
#else
  SecTouchFan *fan = this->fans_[parsed.fan_number - 1];
  if (fan == nullptr) {
    request->send(404, "text/plain", NO_FAN_MESSAGE);
    return;
  }
  char mode[MODE_VALUE_CAP + 1];
  parsed.mode.copy(mode, parsed.mode.size());
  mode[parsed.mode.size()] = '\0';
  const size_t mode_size = web_server_idf::url_decode(mode);
  const char *option = SecTouchFan::mode_option(std::string_view(mode, mode_size));
  if (option == nullptr) {
    request->send(400, "text/plain", BAD_MODE_MESSAGE);
    return;
  }
  ESP_LOGD(TAG, "Mode write: fan_number %u, %s", static_cast<unsigned>(parsed.fan_number), option);
  // The fan and its hub run on the main loop; this runs on the httpd task. A Not Connected pair writes nothing and
  // reports no outcome, so the page offers no mode for it.
  this->defer([fan, option]() { fan->write_mode(option); });
  request->send(200);
#endif
}

}  // namespace sec_touch
}  // namespace esphome
