import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import web_server_base
from esphome.const import CONF_ID

from esphome.components.sec_touch import (
    CONF_SEC_TOUCH_ID,
    DOMAIN as SEC_TOUCH_DOMAIN,
    emit_page,
    esp32_only,
    sec_touch_ns,
    SECTouchComponent,
)

from .sniffer_page import PROPERTY_SLOTS_FILE, SNIFFER_HEADER_DIR, HeaderReader, gzipped_page

# The component's config key.
DOMAIN = "sec_touch_sniffer"

DEPENDENCIES = [SEC_TOUCH_DOMAIN]

# The component that serves pages.
WEB_SERVER_BASE = web_server_base.DOMAIN

# HTTP clients the page keeps open: one for the polling tab, one spare for a reload or keep-alive.
WEB_PAGE_CLIENTS = 2

CONF_RAW_VALUE_POOL_BYTES = "raw_value_pool_bytes"
# A few times what a full discover scan of a real panel stores: .specs/sniffer.md, "Memory caps".
DEFAULT_RAW_VALUE_POOL_BYTES = 2048


def _raw_value_pool_max_bytes() -> int:
    """RAW_VALUE_POOL_MAX_BYTES from property_slots.h, read at config time: the header stays its one source."""
    reader = HeaderReader()
    reader.read(SNIFFER_HEADER_DIR / PROPERTY_SLOTS_FILE)
    return reader.get(reader.ints, "RAW_VALUE_POOL_MAX_BYTES")


RAW_VALUE_POOL_MAX_BYTES = _raw_value_pool_max_bytes()

# The gzipped page in flash, and `<PAGE_ARRAY>_SIZE`; sec_touch_sniffer.h declares both extern.
PAGE_ARRAY = "SEC_TOUCH_SNIFFER_PAGE"

SecTouchSniffer = sec_touch_ns.class_("SecTouchSniffer", cg.Component)


def _add_web_page_clients(config):
    # Counts the sockets (socket.consume_sockets) and raises the httpd client limit to match, as web_server does.
    web_server_base.add_httpd_clients(WEB_PAGE_CLIENTS, DOMAIN)
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(SecTouchSniffer),
            cv.GenerateID(CONF_SEC_TOUCH_ID): cv.use_id(SECTouchComponent),
            cv.Optional(CONF_RAW_VALUE_POOL_BYTES, default=DEFAULT_RAW_VALUE_POOL_BYTES): cv.int_range(
                min=1, max=RAW_VALUE_POOL_MAX_BYTES
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    esp32_only(DOMAIN),
    _add_web_page_clients,
)


def _final_validate(config):
    # web_server_base is not auto-loaded: web_server and the other components that serve pages load it themselves.
    if WEB_SERVER_BASE not in fv.full_config.get():
        raise cv.Invalid(f"{DOMAIN} serves its page over HTTP: add `{WEB_SERVER_BASE}:` (or `web_server:`)")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    parent = await cg.get_variable(config[CONF_SEC_TOUCH_ID])
    var = cg.new_Pvariable(config[CONF_ID], parent)
    await cg.register_component(var, config)
    cg.add(var.set_raw_value_pool_bytes(config[CONF_RAW_VALUE_POOL_BYTES]))
    emit_page(PAGE_ARRAY, gzipped_page())
