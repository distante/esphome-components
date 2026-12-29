import re

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import web_server
from esphome.const import (
    CONF_DEVICE_ID,
    CONF_DEVICES,
    CONF_ESPHOME,
    CONF_FRIENDLY_NAME,
    CONF_ID,
    CONF_INTERNAL,
    CONF_LEVEL,
    CONF_NAME,
    CONF_NAME_ADD_MAC_SUFFIX,
    CONF_PLATFORM,
    CONF_REFRESH,
    CONF_TIME,
    CONF_VERSION,
)
from esphome.core import CORE

from esphome.components.sec_touch import (
    CONF_ENABLED,
    CONF_FAN_NUMBER,
    CONF_FIELD_ENTITIES,
    CONF_LINK_PROBLEM,
    CONF_SWITCH_TIME,
    CONF_TIME_PROGRAMS,
    CONF_WRITE_FAILED,
    DOMAIN as SEC_TOUCH_DOMAIN,
    LIVE_STATE_KEYS,
    emit_page,
    esp32_only,
    sec_touch_fans,
    sec_touch_ns,
)
from esphome.components.sec_touch.button import CONF_PROGRAM_TEXT_UPDATE, CONF_SYNC_CLOCK
from esphome.components.sec_touch.select import CONF_MODE_SELECT
from esphome.components.sec_touch.sensor import CONF_CLOCK_DRIFT
from esphome.components.sec_touch.text_sensor import CONF_LABEL_TEXT, CONF_MODE_TEXT

from . import control_page

# The component's config key.
DOMAIN = "sec_touch_web"

DEPENDENCIES = [SEC_TOUCH_DOMAIN]

# The component whose REST API and /events the page uses.
WEB_SERVER = web_server.DOMAIN
WEB_SERVER_VERSION = 3

CONF_LANGUAGE = "language"
LANGUAGES = control_page.languages()
DEFAULT_LANGUAGE = "en"

CONF_STOCK_UI_QUERY = "stock_ui_query"
DEFAULT_STOCK_UI_QUERY = "ui=esphome"
# URL-unreserved characters (RFC 3986), so the marker needs no percent-encoding.
_QUERY_PART = r"[A-Za-z0-9._~-]+"

# The gzipped page in flash, and `<PAGE_ARRAY>_SIZE`; sec_touch_web.h declares both extern.
PAGE_ARRAY = "SEC_TOUCH_CONTROL_PAGE"

# The domain web_server puts in front of an entity's name, in its URLs and in the ids of /events.
FAN = "fan"
EVENT = "event"
SELECT = "select"
TEXT_SENSOR = "text_sensor"
BUTTON = "button"
SWITCH = "switch"
SENSOR = "sensor"
BINARY_SENSOR = "binary_sensor"
TIME = "time"

# Manifest keys for what has no config key of its own: the pair list, the panel entities, the summer ventilation
# switch (its platform entry is the entity) and a pair's switch times.
PAIRS = "pairs"
PANEL = "panel"
SUMMER_VENTILATION = "summer_ventilation"
SWITCH_TIMES = "switch_times"
# Per switch time, each field entity's config key and domain.
FIELD_DOMAINS = {CONF_TIME: TIME, CONF_LEVEL: SELECT, CONF_ENABLED: SWITCH}

SecTouchWeb = sec_touch_ns.class_("SecTouchWeb", cg.Component)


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
    esp32_only(DOMAIN),
)


def _sec_touch_entries(full_config, domain):
    """The sec_touch platform entries of `domain` in the validated config."""
    return [entry for entry in full_config.get(domain, []) if entry.get(CONF_PLATFORM) == SEC_TOUCH_DOMAIN]


def _shown_fans(full_config):
    """The sec_touch fans the page shows, by fan_number: every one web_server serves."""
    fans = [fan for fan in sec_touch_fans(full_config.get(FAN)) if not fan.get(CONF_INTERNAL)]
    return sorted(fans, key=lambda fan: fan[CONF_FAN_NUMBER])


class _EntityNames:
    """How web_server names an entity: by its device's name, if any, and its own name."""

    def __init__(self, full_config):
        core = full_config[CONF_ESPHOME]
        self._devices = {device[CONF_ID].id: device[CONF_NAME] for device in core.get(CONF_DEVICES, [])}
        self._friendly_name = core.get(CONF_FRIENDLY_NAME) or core[CONF_NAME]
        self._mac_suffix = core.get(CONF_NAME_ADD_MAC_SUFFIX, False)

    def device(self, entity):
        device_id = entity.get(CONF_DEVICE_ID)
        return self._devices[device_id.id] if device_id is not None else None

    def name(self, domain, entity):
        """`entity`'s name; one without a name takes its device's name, or else the friendly name."""
        if entity.get(CONF_NAME):
            return entity[CONF_NAME]
        if (device := self.device(entity)) is not None:
            return device
        if self._mac_suffix:
            # The friendly name gets the MAC suffix at runtime, so the build can't know the entity's name.
            raise cv.Invalid(
                f"{DOMAIN} can't name a {SEC_TOUCH_DOMAIN} {domain} without `{CONF_NAME}:` when "
                f"`{CONF_NAME_ADD_MAC_SUFFIX}` is on: give it a name"
            )
        return self._friendly_name

    def id(self, domain, entity):
        """`entity`'s id as web_server writes it, `<domain>/[<device name>/]<entity name>`: the path of its REST URL
        and its id in /events. None for a missing or internal entity, which web_server doesn't serve."""
        if entity is None or entity.get(CONF_INTERNAL):
            return None
        device = self.device(entity)
        return "/".join(part for part in (domain, device, self.name(domain, entity)) if part is not None)


def _put(target, key, entity_id):
    if entity_id is not None:
        target[key] = entity_id


def _pair(fan, full_config, names):
    """A shown pair's entry in the manifest."""
    fan_number = fan[CONF_FAN_NUMBER]
    pair = {CONF_FAN_NUMBER: fan_number, CONF_NAME: names.name(FAN, fan), FAN: names.id(FAN, fan)}
    _put(pair, CONF_WRITE_FAILED, names.id(EVENT, fan.get(CONF_WRITE_FAILED)))
    for select in _sec_touch_entries(full_config, SELECT):
        if select[CONF_FAN_NUMBER] == fan_number:
            _put(pair, CONF_MODE_SELECT, names.id(SELECT, select[CONF_MODE_SELECT]))
    for text in _sec_touch_entries(full_config, TEXT_SENSOR):
        if text[CONF_FAN_NUMBER] == fan_number:
            _put(pair, CONF_MODE_TEXT, names.id(TEXT_SENSOR, text.get(CONF_MODE_TEXT)))
            _put(pair, CONF_LABEL_TEXT, names.id(TEXT_SENSOR, text.get(CONF_LABEL_TEXT)))
    for program in full_config[SEC_TOUCH_DOMAIN].get(CONF_TIME_PROGRAMS, []):
        if program[CONF_FAN_NUMBER] != fan_number:
            continue
        _put(pair, CONF_REFRESH, names.id(BUTTON, program.get(CONF_REFRESH)))
        for live_state in LIVE_STATE_KEYS:
            _put(pair, live_state, names.id(TEXT_SENSOR, program.get(live_state)))
        pair[SWITCH_TIMES] = [
            {
                CONF_SWITCH_TIME: fields[CONF_SWITCH_TIME],
                **{field: names.id(domain, fields[field]) for field, domain in FIELD_DOMAINS.items()},
            }
            for fields in program[CONF_FIELD_ENTITIES]
        ]
    return pair


def _panel(full_config, names):
    """The manifest's panel entities: the hub's and those of the platforms without a pair."""
    panel = {}
    _put(panel, CONF_LINK_PROBLEM, names.id(BINARY_SENSOR, full_config[SEC_TOUCH_DOMAIN].get(CONF_LINK_PROBLEM)))
    for switch in _sec_touch_entries(full_config, SWITCH):
        _put(panel, SUMMER_VENTILATION, names.id(SWITCH, switch))
    for button in _sec_touch_entries(full_config, BUTTON):
        _put(panel, CONF_PROGRAM_TEXT_UPDATE, names.id(BUTTON, button.get(CONF_PROGRAM_TEXT_UPDATE)))
        _put(panel, CONF_SYNC_CLOCK, names.id(BUTTON, button.get(CONF_SYNC_CLOCK)))
    for sensor in _sec_touch_entries(full_config, SENSOR):
        _put(panel, CONF_CLOCK_DRIFT, names.id(SENSOR, sensor.get(CONF_CLOCK_DRIFT)))
    return panel


def manifest(full_config):
    """The page's manifest, built from the validated config: per shown pair and for the panel, the web_server id of
    each entity the YAML declares, under its config key."""
    names = _EntityNames(full_config)
    return {
        PAIRS: [_pair(fan, full_config, names) for fan in _shown_fans(full_config)],
        PANEL: _panel(full_config, names),
    }


def _final_validate(config):
    full_config = fv.full_config.get()
    server = full_config.get(WEB_SERVER)
    if server is None or server.get(CONF_VERSION) != WEB_SERVER_VERSION:
        raise cv.Invalid(f"{DOMAIN} needs `{WEB_SERVER}:` with `{CONF_VERSION}: {WEB_SERVER_VERSION}`")
    for fan in _shown_fans(full_config):
        if CONF_WRITE_FAILED not in fan:
            raise cv.Invalid(
                f"{DOMAIN} shows every {SEC_TOUCH_DOMAIN} fan that isn't internal and reports its failed writes: "
                f"add `{CONF_WRITE_FAILED}:` to the fan with {CONF_FAN_NUMBER} {fan[CONF_FAN_NUMBER]}"
            )
    manifest(full_config)
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_stock_ui_query(config[CONF_STOCK_UI_QUERY]))
    emit_page(PAGE_ARRAY, control_page.gzipped_page(manifest(CORE.config), config[CONF_LANGUAGE]))
