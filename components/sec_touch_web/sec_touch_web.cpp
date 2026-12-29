#include "sec_touch_web.h"

#include "esphome/core/defines.h"
#include "esphome/core/log.h"
#include "../sec_touch/web_page.h"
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
  // The URI as received, query included: url_to() drops the query the stock UI marker sits in.
  const httpd_req_t *req = *request;
  return control_route(http_method_of(*request), req->uri, this->stock_ui_query_, captive_portal_active()) !=
         ControlRoute::ROUTE_NONE;
}

void SecTouchWeb::handleRequest(AsyncWebServerRequest *request) {
  send_gzipped_page(request, SEC_TOUCH_CONTROL_PAGE, SEC_TOUCH_CONTROL_PAGE_SIZE);
}

}  // namespace sec_touch
}  // namespace esphome
