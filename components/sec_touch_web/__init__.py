import re

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import web_server
from esphome.components.binary_sensor import DOMAIN as BINARY_SENSOR
from esphome.components.button import DOMAIN as BUTTON
from esphome.components.fan import DOMAIN as FAN
from esphome.components.select import DOMAIN as SELECT
from esphome.components.sensor import DOMAIN as SENSOR
from esphome.components.switch import DOMAIN as SWITCH
from esphome.components.text_sensor import DOMAIN as TEXT_SENSOR
from esphome.const import (
    CONF_DEVICE_ID,
    CONF_DEVICES,
    CONF_ESPHOME,
    CONF_FILTERS,
    CONF_FRIENDLY_NAME,
    CONF_ID,
    CONF_INCLUDE_INTERNAL,
    CONF_INTERNAL,
    CONF_LEVEL,
    CONF_NAME,
    CONF_NAME_ADD_MAC_SUFFIX,
    CONF_OUTPUT_ID,
    CONF_REFRESH,
    CONF_TIME,
    CONF_VERSION,
)
from esphome.core import CORE

from esphome.components.sec_touch import (
    CONF_ENABLED,
    CONF_FAN_NUMBER,
    CONF_FIELD_ENTITIES,
    CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL,
    CONF_LINK_PROBLEM,
    CONF_RUNNING_LEVEL,
    CONF_SWITCH_TIME,
    CONF_SWITCH_TIME_IN_EFFECT,
    CONF_SWITCH_TIMES,
    CONF_TIME_PROGRAMS,
    CONF_WRITE_FAILED,
    DOMAIN as SEC_TOUCH_DOMAIN,
    LIVE_STATE_KEYS,
    WRITE_FAILED_DOMAIN as EVENT,
    emit_page,
    esp32_only,
    sec_touch_entries,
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

# web_server puts "time" in front of a time entity's name, in its URLs and in the ids of /events, where the other
# domains use their component's DOMAIN; datetime's DOMAIN is "datetime".
TIME = "time"

# Manifest keys for what has no config key of its own.
PAIRS = "pairs"
PANEL = "panel"
SUMMER_VENTILATION = "summer_ventilation"

FIELD_DOMAINS = {CONF_TIME: TIME, CONF_LEVEL: SELECT, CONF_ENABLED: SWITCH}

# The live-state texts the page matches against their raw words: the level names, the switch time name prefix.
RAW_LIVE_STATE_KEYS = (CONF_RUNNING_LEVEL, CONF_SWITCH_TIME_IN_EFFECT)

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


class _EntityNames:
    """Which entities web_server serves, and the id it gives each: by its device's name, if any, and its own name."""

    def __init__(self, full_config):
        core = full_config[CONF_ESPHOME]
        self._devices = {device[CONF_ID].id: device[CONF_NAME] for device in core.get(CONF_DEVICES, [])}
        self._app_name = core.get(CONF_FRIENDLY_NAME) or core[CONF_NAME]
        self._mac_suffix = core.get(CONF_NAME_ADD_MAC_SUFFIX, False)
        self._include_internal = full_config[WEB_SERVER].get(CONF_INCLUDE_INTERNAL, False)

    def served(self, entity):
        """Whether web_server serves `entity`: one that isn't internal, or any with `include_internal:` on."""
        return self._include_internal or not entity.get(CONF_INTERNAL)

    def device(self, entity):
        device_id = entity.get(CONF_DEVICE_ID)
        return self._devices[device_id.id] if device_id is not None else None

    def name(self, domain, entity, place):
        """`entity`'s name; one without a name takes its device's name, or else the friendly name, or else the
        esphome name. `place` says where the YAML declares it, for the error."""
        if entity.get(CONF_NAME):
            return entity[CONF_NAME]
        if (device := self.device(entity)) is not None:
            return device
        if self._mac_suffix:
            # The friendly name gets the MAC suffix at runtime, so the build can't know the entity's name.
            raise cv.Invalid(
                f"{DOMAIN} can't name the {SEC_TOUCH_DOMAIN} {domain} `{place}` without `{CONF_NAME}:` when "
                f"`{CONF_NAME_ADD_MAC_SUFFIX}` is on: give it a name"
            )
        return self._app_name

    def id(self, domain, entity, place):
        """`entity`'s id as web_server writes it, `<domain>/[<device name>/]<entity name>`: the path of its REST URL
        and its id in /events. None for a missing entity or one web_server doesn't serve."""
        if entity is None or not self.served(entity):
            return None
        device = self.device(entity)
        return "/".join(part for part in (domain, device, self.name(domain, entity, place)) if part is not None)


def _shown_fans(full_config, names):
    """The sec_touch fans the page shows, by fan_number: every one web_server serves."""
    fans = [fan for fan in sec_touch_fans(full_config.get(FAN)) if names.served(fan)]
    return sorted(fans, key=lambda fan: fan[CONF_FAN_NUMBER])


def _pair_entry(entries, fan_number):
    """The first of `entries` (config entries with a fan_number) for pair `fan_number`; empty when none is."""
    return next((entry for entry in entries if entry[CONF_FAN_NUMBER] == fan_number), {})


def _pair_text_sensor(full_config, fan_number):
    """The sec_touch text_sensor entry of pair `fan_number`; empty when the YAML has none."""
    return _pair_entry(sec_touch_entries(full_config.get(TEXT_SENSOR)), fan_number)


def _pair_time_program(full_config, fan_number):
    """The `time_programs:` entry of pair `fan_number`; empty when the YAML has none."""
    return _pair_entry(full_config[SEC_TOUCH_DOMAIN].get(CONF_TIME_PROGRAMS, []), fan_number)


def _put(target, field, names, domain, entity, scope=None):
    """Sets `target[field]` to `entity`'s id when web_server serves it. `scope` and `field` say where the YAML
    declares it."""
    place = field if scope is None else f"{scope} {field}"
    if (entity_id := names.id(domain, entity, place)) is not None:
        target[field] = entity_id


def _pair(fan, full_config, names):
    fan_number = fan[CONF_FAN_NUMBER]
    scope = f"{CONF_FAN_NUMBER} {fan_number}"
    pair = {CONF_FAN_NUMBER: fan_number, CONF_NAME: names.name(FAN, fan, f"{scope} {FAN}")}
    _put(pair, FAN, names, FAN, fan, scope)
    _put(pair, CONF_WRITE_FAILED, names, EVENT, fan.get(CONF_WRITE_FAILED), scope)
    for select in sec_touch_entries(full_config.get(SELECT)):
        if select[CONF_FAN_NUMBER] == fan_number:
            _put(pair, CONF_MODE_SELECT, names, SELECT, select[CONF_MODE_SELECT], scope)
    text = _pair_text_sensor(full_config, fan_number)
    _put(pair, CONF_MODE_TEXT, names, TEXT_SENSOR, text.get(CONF_MODE_TEXT), scope)
    _put(pair, CONF_LABEL_TEXT, names, TEXT_SENSOR, text.get(CONF_LABEL_TEXT), scope)
    program = _pair_time_program(full_config, fan_number)
    if program:
        _put(pair, CONF_REFRESH, names, BUTTON, program.get(CONF_REFRESH), scope)
        for live_state in LIVE_STATE_KEYS:
            _put(pair, live_state, names, TEXT_SENSOR, program.get(live_state), scope)
        pair[CONF_SWITCH_TIMES] = []
        for fields in program[CONF_FIELD_ENTITIES]:
            switch_time = fields[CONF_SWITCH_TIME]
            entry = {CONF_SWITCH_TIME: switch_time}
            for field, domain in FIELD_DOMAINS.items():
                _put(entry, field, names, domain, fields[field], f"{scope} {CONF_SWITCH_TIME} {switch_time}")
            pair[CONF_SWITCH_TIMES].append(entry)
    return pair


def _panel(full_config, names):
    """The manifest's panel entities, the hub's and those of the platforms without a pair, and the hub's global
    settings poll interval in ms: how long the page waits for the panel to read back a panel entity."""
    hub = full_config[SEC_TOUCH_DOMAIN]
    panel = {CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL: hub[CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL].total_milliseconds}
    _put(panel, CONF_LINK_PROBLEM, names, BINARY_SENSOR, hub.get(CONF_LINK_PROBLEM))
    for switch in sec_touch_entries(full_config.get(SWITCH)):
        _put(panel, SUMMER_VENTILATION, names, SWITCH, switch)
    for button in sec_touch_entries(full_config.get(BUTTON)):
        _put(panel, CONF_PROGRAM_TEXT_UPDATE, names, BUTTON, button.get(CONF_PROGRAM_TEXT_UPDATE))
        _put(panel, CONF_SYNC_CLOCK, names, BUTTON, button.get(CONF_SYNC_CLOCK))
    for sensor in sec_touch_entries(full_config.get(SENSOR)):
        _put(panel, CONF_CLOCK_DRIFT, names, SENSOR, sensor.get(CONF_CLOCK_DRIFT))
    return panel


def manifest(full_config):
    """The page's manifest, built from the validated config: per shown pair and for the panel, the web_server id of
    each entity the YAML declares and web_server serves, under its config key. A pair shows when web_server serves
    its fan."""
    names = _EntityNames(full_config)
    return {
        PAIRS: [_pair(fan, full_config, names) for fan in _shown_fans(full_config, names)],
        PANEL: _panel(full_config, names),
    }


def _final_validate(config):
    full_config = fv.full_config.get()
    server = full_config.get(WEB_SERVER)
    if server is None or server.get(CONF_VERSION) != WEB_SERVER_VERSION:
        raise cv.Invalid(f"{DOMAIN} needs `{WEB_SERVER}:` with `{CONF_VERSION}: {WEB_SERVER_VERSION}`")
    names = _EntityNames(full_config)
    for fan in _shown_fans(full_config, names):
        write_failed = fan.get(CONF_WRITE_FAILED)
        if write_failed is None or not names.served(write_failed):
            raise cv.Invalid(
                f"{DOMAIN} shows every {SEC_TOUCH_DOMAIN} fan web_server serves and reports its failed writes: "
                f"the fan with {CONF_FAN_NUMBER} {fan[CONF_FAN_NUMBER]} needs a `{CONF_WRITE_FAILED}:` web_server "
                "serves"
            )
        mode_text = _pair_text_sensor(full_config, fan[CONF_FAN_NUMBER]).get(CONF_MODE_TEXT)
        if mode_text is None or not names.served(mode_text):
            raise cv.Invalid(
                f"{DOMAIN} reads each shown pair's mode, and Not Connected, from its `{CONF_MODE_TEXT}:`, as "
                f"{WEB_SERVER}'s fan JSON carries no preset_mode: the pair with {CONF_FAN_NUMBER} "
                f"{fan[CONF_FAN_NUMBER]} needs a `{CONF_MODE_TEXT}:` {WEB_SERVER} serves"
            )
        if mode_text.get(CONF_FILTERS):
            raise cv.Invalid(
                f"{DOMAIN} matches each shown pair's `{CONF_MODE_TEXT}:` against its raw words, so it takes no "
                f"`{CONF_FILTERS}:`: remove them from the pair with {CONF_FAN_NUMBER} {fan[CONF_FAN_NUMBER]}"
            )
        program = _pair_time_program(full_config, fan[CONF_FAN_NUMBER])
        for live_state in RAW_LIVE_STATE_KEYS:
            entity = program.get(live_state)
            if entity is not None and names.served(entity) and entity.get(CONF_FILTERS):
                raise cv.Invalid(
                    f"{DOMAIN} matches each shown pair's time program `{live_state}:` against its raw words, so "
                    f"it takes no `{CONF_FILTERS}:`: remove them from the pair with {CONF_FAN_NUMBER} "
                    f"{fan[CONF_FAN_NUMBER]}"
                )
    # A delta or throttle filter hides the drift published after a sync; any other filter changes the clock shown.
    for sensor in sec_touch_entries(full_config.get(SENSOR)):
        drift = sensor.get(CONF_CLOCK_DRIFT)
        if drift is not None and names.served(drift) and drift.get(CONF_FILTERS):
            raise cv.Invalid(
                f"{DOMAIN} reads the panel clock and Sync's outcome from the raw `{CONF_CLOCK_DRIFT}:`, so it takes no "
                f"`{CONF_FILTERS}:`: remove them"
            )
    link_problem = full_config[SEC_TOUCH_DOMAIN].get(CONF_LINK_PROBLEM)
    if link_problem is not None and names.served(link_problem) and link_problem.get(CONF_FILTERS):
        raise cv.Invalid(
            f"{DOMAIN} reads the link state from the raw `{CONF_LINK_PROBLEM}:`, so it takes no `{CONF_FILTERS}:`: "
            "remove them"
        )
    manifest(full_config)
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_stock_ui_query(config[CONF_STOCK_UI_QUERY]))
    names = _EntityNames(CORE.config)
    for fan in _shown_fans(CORE.config, names):
        cg.add(var.set_fan(fan[CONF_FAN_NUMBER], await cg.get_variable(fan[CONF_OUTPUT_ID])))
    emit_page(PAGE_ARRAY, control_page.gzipped_page(manifest(CORE.config), config[CONF_LANGUAGE]))
