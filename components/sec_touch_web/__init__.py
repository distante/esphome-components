from pathlib import Path
import re

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import web_server
from esphome.const import CONF_ID, CONF_VERSION
from esphome.core import CORE

from esphome.components.sec_touch import CONF_FAN_NUMBER, CONF_WRITE_FAILED, sec_touch_fans, sec_touch_ns
from esphome.components.sec_touch.page_bundle import gzipped_page

DEPENDENCIES = ["sec_touch"]

# The component whose REST API and /events the page uses; v3 for its entity-name URLs.
WEB_SERVER = web_server.DOMAIN
WEB_SERVER_VERSION = 3

CONF_LANGUAGE = "language"
LANGUAGES = ["en", "de"]
DEFAULT_LANGUAGE = "en"

CONF_STOCK_UI_QUERY = "stock_ui_query"
DEFAULT_STOCK_UI_QUERY = "ui=esphome"
# URL-unreserved characters (RFC 3986), so the marker needs no percent-encoding.
_QUERY_PART = r"[A-Za-z0-9._~-]+"

WEB_DIR = Path(__file__).parent / "web"
PAGE_FILE = "control_page.html"
# The gzipped page in flash, and `<PAGE_ARRAY>_SIZE`; sec_touch_web.h declares both extern.
PAGE_ARRAY = "SEC_TOUCH_CONTROL_PAGE"

SecTouchWeb = sec_touch_ns.class_("SecTouchWeb", cg.Component)


def _validate_esp32(config):
    if not CORE.is_esp32:
        raise cv.Invalid("sec_touch_web is only available on ESP32")
    return config


def _stock_ui_query(value):
    value = cv.string_strict(value)
    if not re.fullmatch(f"{_QUERY_PART}={_QUERY_PART}", value):
        raise cv.Invalid(f"{CONF_STOCK_UI_QUERY} must be one `key=value` pair of letters, digits and - . _ ~")
    return value


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(SecTouchWeb),
            cv.Optional(CONF_LANGUAGE, default=DEFAULT_LANGUAGE): cv.one_of(*LANGUAGES, lower=True),
            cv.Optional(CONF_STOCK_UI_QUERY, default=DEFAULT_STOCK_UI_QUERY): _stock_ui_query,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _validate_esp32,
)


def _final_validate(config):
    full_config = fv.full_config.get()
    server = full_config.get(WEB_SERVER)
    if server is None or server.get(CONF_VERSION) != WEB_SERVER_VERSION:
        raise cv.Invalid(f"sec_touch_web needs `{WEB_SERVER}:` with `{CONF_VERSION}: {WEB_SERVER_VERSION}`")
    for fan in sec_touch_fans(full_config.get("fan")):
        if CONF_WRITE_FAILED not in fan:
            raise cv.Invalid(
                "sec_touch_web shows every sec_touch fan and reports its failed writes: add "
                f"`{CONF_WRITE_FAILED}:` to the fan with {CONF_FAN_NUMBER} {fan[CONF_FAN_NUMBER]}"
            )
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_stock_ui_query(config[CONF_STOCK_UI_QUERY]))

    # Bundled and gzipped at every build, as web_server does with js_include, so flash always holds web/.
    page = gzipped_page(WEB_DIR, PAGE_FILE)
    cg.extern_progmem_array(PAGE_ARRAY, cg.uint8, list(page))
    cg.add_global(cg.RawExpression(f"constexpr size_t {PAGE_ARRAY}_SIZE = {len(page)}"))
