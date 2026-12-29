#include "sec_touch_web.h"

#include "esphome/core/defines.h"
#include "esphome/core/log.h"
#include "control_route.h"

#ifdef USE_CAPTIVE_PORTAL
#include "esphome/components/captive_portal/captive_portal.h"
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
  const ControlMethod method = request->method() == HTTP_GET ? ControlMethod::METHOD_GET : ControlMethod::METHOD_OTHER;
  // The URI as received, query included: url_to() drops the query the stock UI marker sits in.
  const httpd_req_t *req = *request;
  return control_route(method, req->uri, this->stock_ui_query_, captive_portal_active()) != ControlRoute::ROUTE_NONE;
}

// Straight from flash, as web_server serves its own page.
void SecTouchWeb::handleRequest(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response =
      request->beginResponse(200, "text/html", SEC_TOUCH_CONTROL_PAGE, SEC_TOUCH_CONTROL_PAGE_SIZE);
  response->addHeader("Content-Encoding", "gzip");
  request->send(response);
}

}  // namespace sec_touch
}  // namespace esphome
