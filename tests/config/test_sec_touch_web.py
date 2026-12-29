"""components/sec_touch_web: the stock UI query reaches the handler, each page component's bundled page is in
flash, and the control page carries the manifest and strings of its YAML."""

import gzip
import json
import re

import pytest

from esphome.components import sec_touch_sniffer, sec_touch_web
from esphome.components.sec_touch_web import control_page

from esphome_run import FIXTURES_DIR, build_dir, run_esphome

DEFAULTS = FIXTURES_DIR / "valid" / "sec_touch_web_defaults.yaml"
OPTIONS = FIXTURES_DIR / "valid" / "sec_touch_web_options_captive_portal_sniffer.yaml"
MANIFEST = FIXTURES_DIR / "valid" / "sec_touch_web_manifest.yaml"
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


def bundled_const(page: str, name: str):
    found = re.findall(rf"^const {name} = (.*);$", page, re.M)
    assert len(found) == 1, f"one const {name} expected, found {len(found)}"
    return json.loads(found[0])


PAIR_1_DEVICE = "Kellerraum Zeitprogramm"


def test_the_manifest_lists_each_shown_pair_and_the_panel() -> None:
    page = bundled_control_page(MANIFEST)

    assert bundled_const(page, "MANIFEST") == {
        "pairs": [
            {
                "fan_number": 1,
                "name": "Kellerraum",
                "fan": "fan/Kellerraum",
                "write_failed": "event/Kellerraum write failed",
                "mode_select": "select/Kellerraum Mode Select",
                "mode_text": "text_sensor/Kellerraum Mode",
                "label_text": "text_sensor/Kellerraum Label",
                "refresh": f"button/{PAIR_1_DEVICE}/Refresh",
                "switch_time_in_effect": f"text_sensor/{PAIR_1_DEVICE}/Switch time in effect",
                "running_level": f"text_sensor/{PAIR_1_DEVICE}/Running level",
                "next_level": f"text_sensor/{PAIR_1_DEVICE}/Next level",
                "next_change": f"text_sensor/{PAIR_1_DEVICE}/Next change",
                "switch_times": [
                    {
                        "switch_time": n,
                        "time": f"time/{PAIR_1_DEVICE}/Switch time {n} time",
                        "level": f"select/{PAIR_1_DEVICE}/Switch time {n} level",
                        "enabled": f"switch/{PAIR_1_DEVICE}/Switch time {n} enabled",
                    }
                    for n in (2, 4)
                ],
            },
            {
                "fan_number": 2,
                "name": "Küche",
                "fan": "fan/Küche",
                "write_failed": "event/Küche write failed",
            },
        ],
        "panel": {
            "link_problem": "binary_sensor/Link Problem",
            "summer_ventilation": "switch/Lüftung",
            "program_text_update": "button/Program Labels Update",
            "sync_clock": "button/Sync Panel Clock",
            "clock_drift": "sensor/Panel Clock Drift",
        },
    }


@pytest.mark.parametrize(("fixture", "language"), [(DEFAULTS, sec_touch_web.DEFAULT_LANGUAGE), (MANIFEST, "de")])
def test_the_page_carries_the_chosen_language(fixture, language) -> None:
    page = bundled_control_page(fixture)

    assert bundled_const(page, "LANGUAGE") == language
    assert bundled_const(page, "STRINGS") == control_page.language_strings(language)
