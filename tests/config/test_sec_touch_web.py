"""components/sec_touch_web: the stock UI query reaches the handler, each page component's bundled page is in
flash, and the control page carries the manifest and strings of its YAML."""

import gzip
import re

import pytest

import esphome.config_validation as cv
from esphome.components import sec_touch_sniffer, sec_touch_web
from esphome.components.sec_touch import (
    CONF_ENABLED,
    CONF_FAN_NUMBER,
    CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL,
    CONF_LINK_PROBLEM,
    CONF_NEXT_CHANGE,
    CONF_NEXT_LEVEL,
    CONF_RUNNING_LEVEL,
    CONF_SWITCH_TIME,
    CONF_SWITCH_TIME_IN_EFFECT,
    CONF_SWITCH_TIMES,
    CONF_WRITE_FAILED,
    DEFAULT_GLOBAL_SETTINGS_UPDATE_INTERVAL,
)
from esphome.components.sec_touch.button import CONF_PROGRAM_TEXT_UPDATE, CONF_SYNC_CLOCK
from esphome.components.sec_touch.select import CONF_MODE_SELECT
from esphome.components.sec_touch.sensor import CONF_CLOCK_DRIFT
from esphome.components.sec_touch.text_sensor import CONF_LABEL_TEXT, CONF_MODE_TEXT
from esphome.components.sec_touch_web import (
    BINARY_SENSOR,
    BUTTON,
    EVENT,
    FAN,
    PAIRS,
    PANEL,
    SELECT,
    SENSOR,
    SUMMER_VENTILATION,
    SWITCH,
    TEXT_SENSOR,
    TIME,
    control_page,
)
from esphome.const import CONF_LEVEL, CONF_NAME, CONF_REFRESH, CONF_TIME

from bundled_page import bundled_const
from esphome_run import FIXTURES_DIR, build_dir, run_esphome

DEFAULTS = FIXTURES_DIR / "valid" / "sec_touch_web_defaults.yaml"
OPTIONS = FIXTURES_DIR / "valid" / "sec_touch_web_options_captive_portal_sniffer.yaml"
MANIFEST = FIXTURES_DIR / "valid" / "sec_touch_web_manifest.yaml"
INCLUDE_INTERNAL = FIXTURES_DIR / "valid" / "sec_touch_web_manifest_include_internal.yaml"
ESPHOME_NAME = FIXTURES_DIR / "valid" / "sec_touch_web_manifest_esphome_name.yaml"
MAC_SUFFIX = FIXTURES_DIR / "valid" / "sec_touch_web_manifest_mac_suffix.yaml"
NO_FANS = FIXTURES_DIR / "valid" / "sec_touch_web_no_fans.yaml"
# The query OPTIONS sets.
OPTIONS_STOCK_UI_QUERY = "stock-ui=1"


@pytest.mark.parametrize(
    ("fixture", "query"), [(DEFAULTS, sec_touch_web.DEFAULT_STOCK_UI_QUERY), (OPTIONS, OPTIONS_STOCK_UI_QUERY)]
)
def test_the_stock_ui_query_reaches_the_handler(fixture, query) -> None:
    result = run_esphome("compile", fixture, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(fixture) / "src" / "main.cpp").read_text()
    assert re.findall(r'control_page->set_stock_ui_query\("([^"]*)"\);', main_cpp) == [query]


@pytest.mark.parametrize("array", [sec_touch_web.PAGE_ARRAY, sec_touch_sniffer.PAGE_ARRAY])
def test_the_page_is_emitted_into_flash(array) -> None:
    result = run_esphome("compile", OPTIONS, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(OPTIONS) / "src" / "main.cpp").read_text()
    assert f"{array}[]" in main_cpp
    assert re.search(rf"constexpr size_t {array}_SIZE = [1-9]\d*", main_cpp)


def bundled_control_page(fixture) -> str:
    """The control page `fixture` puts into flash, unzipped."""
    result = run_esphome("compile", fixture, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(fixture) / "src" / "main.cpp").read_text()
    array = re.search(rf"{sec_touch_web.PAGE_ARRAY}\[\] PROGMEM = \{{([\d, ]*)\}};", main_cpp)
    return gzip.decompress(bytes(int(b) for b in array.group(1).split(","))).decode("utf-8")


PAIR_1_DEVICE = "Kellerraum Zeitprogramm"
DEFAULT_GLOBAL_SETTINGS_MS = cv.positive_time_period_milliseconds(
    DEFAULT_GLOBAL_SETTINGS_UPDATE_INTERVAL
).total_milliseconds


def test_the_manifest_lists_each_shown_pair_and_the_panel() -> None:
    page = bundled_control_page(MANIFEST)

    assert bundled_const(page, control_page.MANIFEST_CONST) == {
        PAIRS: [
            {
                CONF_FAN_NUMBER: 1,
                CONF_NAME: "Kellerraum",
                FAN: f"{FAN}/Kellerraum",
                CONF_WRITE_FAILED: f"{EVENT}/Kellerraum write failed",
                CONF_MODE_SELECT: f"{SELECT}/Kellerraum Mode Select",
                CONF_MODE_TEXT: f"{TEXT_SENSOR}/Kellerraum Mode",
                CONF_LABEL_TEXT: f"{TEXT_SENSOR}/Kellerraum Label",
                CONF_REFRESH: f"{BUTTON}/{PAIR_1_DEVICE}/Refresh",
                CONF_SWITCH_TIME_IN_EFFECT: f"{TEXT_SENSOR}/{PAIR_1_DEVICE}/Switch time in effect",
                CONF_RUNNING_LEVEL: f"{TEXT_SENSOR}/{PAIR_1_DEVICE}/Running level",
                CONF_NEXT_LEVEL: f"{TEXT_SENSOR}/{PAIR_1_DEVICE}/Next level",
                CONF_NEXT_CHANGE: f"{TEXT_SENSOR}/{PAIR_1_DEVICE}/Next change",
                CONF_SWITCH_TIMES: [
                    {
                        CONF_SWITCH_TIME: n,
                        CONF_TIME: f"{TIME}/{PAIR_1_DEVICE}/Switch time {n} time",
                        CONF_LEVEL: f"{SELECT}/{PAIR_1_DEVICE}/Switch time {n} level",
                        CONF_ENABLED: f"{SWITCH}/{PAIR_1_DEVICE}/Switch time {n} enabled",
                    }
                    for n in (2, 4)
                ],
            },
            {
                CONF_FAN_NUMBER: 2,
                CONF_NAME: "Küche",
                FAN: f"{FAN}/Küche",
                CONF_WRITE_FAILED: f"{EVENT}/Küche write failed",
                CONF_MODE_TEXT: f"{TEXT_SENSOR}/Küche Mode",
                CONF_SWITCH_TIMES: [],
            },
        ],
        PANEL: {
            CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL: 45000,
            CONF_LINK_PROBLEM: f"{BINARY_SENSOR}/Link Problem",
            SUMMER_VENTILATION: f"{SWITCH}/Lüftung",
            CONF_PROGRAM_TEXT_UPDATE: f"{BUTTON}/Program Labels Update",
            CONF_SYNC_CLOCK: f"{BUTTON}/Sync Panel Clock",
            CONF_CLOCK_DRIFT: f"{SENSOR}/Panel Clock Drift",
        },
    }


def test_with_include_internal_the_manifest_lists_internal_entities() -> None:
    page = bundled_control_page(INCLUDE_INTERNAL)

    assert bundled_const(page, control_page.MANIFEST_CONST) == {
        PAIRS: [
            {
                CONF_FAN_NUMBER: 1,
                CONF_NAME: "Bad",
                FAN: f"{FAN}/Bad",
                CONF_WRITE_FAILED: f"{EVENT}/Bad write failed",
                CONF_MODE_SELECT: f"{SELECT}/Bad Mode Select",
                CONF_MODE_TEXT: f"{TEXT_SENSOR}/Bad Anzeige/Bad Anzeige",
            },
        ],
        PANEL: {CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL: DEFAULT_GLOBAL_SETTINGS_MS},
    }


def test_without_a_friendly_name_an_unnamed_entity_takes_the_esphome_name() -> None:
    page = bundled_control_page(ESPHOME_NAME)

    assert bundled_const(page, control_page.MANIFEST_CONST) == {
        PAIRS: [
            {
                CONF_FAN_NUMBER: 1,
                CONF_NAME: "sec-touch-web-esphome-name",
                FAN: f"{FAN}/sec-touch-web-esphome-name",
                CONF_WRITE_FAILED: f"{EVENT}/Kellerraum write failed",
                CONF_MODE_TEXT: f"{TEXT_SENSOR}/Kellerraum Mode",
            },
        ],
        PANEL: {
            CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL: DEFAULT_GLOBAL_SETTINGS_MS,
            SUMMER_VENTILATION: f"{SWITCH}/sec-touch-web-esphome-name",
        },
    }


def test_with_the_mac_suffix_an_unnamed_entity_on_a_device_takes_the_device_name() -> None:
    page = bundled_control_page(MAC_SUFFIX)

    assert bundled_const(page, control_page.MANIFEST_CONST) == {
        PAIRS: [
            {
                CONF_FAN_NUMBER: 1,
                CONF_NAME: "Küche",
                FAN: f"{FAN}/Küche",
                CONF_WRITE_FAILED: f"{EVENT}/Küche write failed",
                CONF_MODE_TEXT: f"{TEXT_SENSOR}/Küche Anzeige/Küche Anzeige",
            },
        ],
        PANEL: {CONF_GLOBAL_SETTINGS_UPDATE_INTERVAL: DEFAULT_GLOBAL_SETTINGS_MS},
    }


@pytest.mark.parametrize("fixture", [MANIFEST, INCLUDE_INTERNAL, NO_FANS])
def test_the_mode_write_reaches_each_shown_pairs_fan(fixture) -> None:
    page = bundled_control_page(fixture)

    main_cpp = (build_dir(fixture) / "src" / "main.cpp").read_text()
    shown = [pair[CONF_FAN_NUMBER] for pair in bundled_const(page, control_page.MANIFEST_CONST)[PAIRS]]
    assert [int(n) for n in re.findall(r"->set_fan\((\d+), \w+\);", main_cpp)] == shown


@pytest.mark.parametrize(("fixture", "language"), [(DEFAULTS, sec_touch_web.DEFAULT_LANGUAGE), (MANIFEST, "de")])
def test_the_page_carries_the_chosen_language(fixture, language) -> None:
    page = bundled_control_page(fixture)

    assert bundled_const(page, control_page.LANGUAGE_CONST) == language
    assert bundled_const(page, control_page.STRINGS_CONST) == control_page.language_strings(language)


def test_the_default_language_has_strings() -> None:
    assert sec_touch_web.DEFAULT_LANGUAGE in sec_touch_web.LANGUAGES
