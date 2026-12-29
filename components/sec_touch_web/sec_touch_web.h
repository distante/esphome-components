#pragma once

#include <string_view>
#include "esphome/core/component.h"
#include "esphome/components/web_server_base/web_server_base.h"

/// The control page, gzipped, in flash. The codegen (__init__.py, PAGE_ARRAY) bundles web/ and emits both.
extern const uint8_t SEC_TOUCH_CONTROL_PAGE[] PROGMEM;
extern const size_t SEC_TOUCH_CONTROL_PAGE_SIZE;

namespace esphome {
namespace sec_touch {

/// Serves the control page at `/`, ahead of web_server's own page.
class SecTouchWeb : public Component, public AsyncWebHandler {
  static const char *const TAG;

 public:
  /// The `key=value` query that leaves `/` to the stock UI. Must outlive the component: the codegen passes a literal.
  void set_stock_ui_query(const char *query) { this->stock_ui_query_ = query; }

  /// Between web_server's WIFI - 1 and WIFI. web_server_base asks its handlers in the order they were added, so setting
  /// up first puts this handler ahead of web_server's for `/`.
  float get_setup_priority() const override { return setup_priority::WIFI - 0.5f; }

  void setup() override;
  void dump_config() override;

  // Run on the httpd task, not the main loop.
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;

 protected:
  std::string_view stock_ui_query_;
};

}  // namespace sec_touch
}  // namespace esphome
