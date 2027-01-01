"""sec_touch_web/control_page.py: the control page bundled with its build-time manifest and one language's strings."""

import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

import pytest

from esphome.components.sec_touch.select import MODE_OPTIONS

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch_web"))

from bundled_page import bundled_const  # noqa: E402
from control_page import (  # noqa: E402
    HEADER_FILES,
    LANGUAGE_CONST,
    MANIFEST_CONST,
    PROTOCOL_CONST,
    STRINGS_CONST,
    WEB_DIR,
    bundle_page,
    languages,
    language_strings,
    parse_protocol,
)

MANIFEST = {"pairs": [{"fan_number": 1, "name": "Küche", "fan": "fan/Küche"}], "panel": {}}


def test_every_language_has_the_same_strings() -> None:
    keys = {language: set(language_strings(language)) for language in languages()}

    assert len(keys) > 1
    assert all(k == keys[languages()[0]] for k in keys.values()), keys


@pytest.mark.parametrize("language", languages())
def test_only_the_chosen_language_is_bundled(language) -> None:
    page = bundle_page(MANIFEST, language)
    # The device's own words, such as the mode text Off, are in the protocol in every language.
    page_without_protocol = re.sub(rf"^const {PROTOCOL_CONST} = .*;$", "", page, flags=re.M)

    assert bundled_const(page, LANGUAGE_CONST) == language
    assert bundled_const(page, STRINGS_CONST) == language_strings(language)
    for other in languages():
        if other == language:
            continue
        differing = [v for k, v in language_strings(other).items() if v != language_strings(language)[k]]
        assert differing, f"{other} and {language} have the same strings"
        assert not any(json.dumps(v, ensure_ascii=False) in page_without_protocol for v in differing)


def test_the_manifest_is_bundled() -> None:
    assert bundled_const(bundle_page(MANIFEST, languages()[0]), MANIFEST_CONST) == MANIFEST


# ── protocol.mjs ──


@pytest.fixture
def headers(tmp_path: Path) -> dict:
    """Copies of the headers the protocol is read from, by file name, for a test to edit."""
    copies = {}
    for header in HEADER_FILES:
        copies[header.name] = Path(shutil.copy(header, tmp_path / header.name))
    return copies


def edit(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    assert old in text, f"fixture edit: {old!r} not in {path.name}"
    path.write_text(text.replace(old, new, 1), encoding="utf-8")


def test_the_protocol_holds_what_the_page_writes_and_matches() -> None:
    protocol = parse_protocol()

    assert protocol["modePath"].startswith("/")
    assert protocol["offLevel"] < protocol["maxNormalLevel"]
    assert protocol["levelNames"][str(protocol["offLevel"])]
    assert protocol["normalMode"] not in protocol["modes"]
    assert protocol["automaticTimeMode"] in protocol["modes"]
    assert protocol["modeTextOff"] and protocol["modeTextNotConnected"]
    assert protocol["failures"]


def test_the_protocol_is_read_from_the_headers(headers: dict) -> None:
    edit(headers["control_paths.h"], '"/sec_touch/mode"', '"/elsewhere"')
    edit(headers["control_paths.h"], '"fan_number"', '"pair"')
    edit(headers["control_paths.h"], '"mode"', '"option"')
    edit(headers["fan_level.h"], 'SLEEP_NAME = "Sleep"', 'SLEEP_NAME = "Nap"')
    edit(headers["fan_level.h"], 'NORMAL_PRESET_NAME = "Normal"', 'NORMAL_PRESET_NAME = "Usual"')
    edit(headers["fan_level.h"], 'AUTOMATIC_TIME_NAME = "Automatic Time"', 'AUTOMATIC_TIME_NAME = "Clock"')
    edit(headers["fan_level.h"], "MIN_NORMAL_LEVEL = 1;", "MIN_NORMAL_LEVEL = 2;")
    edit(headers["fan_level.h"], "MAX_NORMAL_LEVEL = 6;", "MAX_NORMAL_LEVEL = 5;")
    edit(headers["fan_display.h"], 'MODE_TEXT_OFF = "Off"', 'MODE_TEXT_OFF = "Aus"')
    edit(headers["fan_display.h"], 'MODE_TEXT_NOT_CONNECTED = "Not Connected"', 'MODE_TEXT_NOT_CONNECTED = "Gone"')
    edit(headers["fan_display.h"], 'MODE_TEXT_UNKNOWN = "Unknown"', 'MODE_TEXT_UNKNOWN = "Huh"')
    edit(headers["property_write.h"], '"not_kept"', '"kept_old"')
    edit(headers["property_write.h"], '"mask_unreadable"', '"mask_lost"')
    edit(headers["time_program_live_words.h"], '"switch time "', '"slot "')
    edit(headers["time_program_live_words.h"], '"not running"', '"idle"')

    protocol = parse_protocol(headers.values())

    assert protocol["modePath"] == "/elsewhere"
    assert protocol["modeFanNumberKey"] == "pair"
    assert protocol["modeKey"] == "option"
    assert protocol["modes"][-1] == "Nap"
    assert protocol["normalMode"] == "Usual"
    assert protocol["automaticTimeMode"] == "Clock"
    assert protocol.get("minNormalLevel") == 2
    assert protocol["maxNormalLevel"] == 5
    assert protocol["modeTextOff"] == "Aus"
    assert protocol["modeTextNotConnected"] == "Gone"
    assert protocol["modeTextUnknown"] == "Huh"
    assert "kept_old" in protocol["failures"]
    assert protocol["timeProgramFailure"] == "mask_lost"
    assert protocol.get("switchTimePrefix") == "slot "
    assert protocol.get("liveStateWords") == ["none", "idle", "conflict"]


def test_the_time_units_and_panel_timings_are_read_from_the_headers(headers: dict) -> None:
    edit(headers["time_units.h"], "MS_PER_S = 1000;", "MS_PER_S = 1024;")
    edit(headers["time_units.h"], "SECONDS_PER_MINUTE = 60;", "SECONDS_PER_MINUTE = 50;")
    edit(headers["time_units.h"], "MINUTES_PER_HOUR = 60;", "MINUTES_PER_HOUR = 61;")
    edit(headers["time_units.h"], "HOURS_PER_DAY = 24;", "HOURS_PER_DAY = 25;")
    edit(headers["time_units.h"], "LATE_CLOCK_READ_MS = 2 * MS_PER_S;", "LATE_CLOCK_READ_MS = 3 * MS_PER_S;")
    edit(headers["scan_outcome.h"], "TASK_TIMEOUT_MS = 2000;", "TASK_TIMEOUT_MS = 2500;")

    protocol = parse_protocol(headers.values())

    assert protocol.get("msPerS") == 1024
    assert protocol.get("msPerMinute") == 50 * 1024
    assert protocol.get("minutesPerHour") == 61
    assert protocol.get("hoursPerDay") == 25
    assert protocol.get("lateClockReadMs") == 3 * 1024
    assert protocol.get("taskTimeoutMs") == 2500


def test_the_named_failures_are_the_write_failure_names_entries_of_their_enum_members(headers: dict) -> None:
    edit(headers["property_write.h"], "  NOT_KEPT,", "  MASK_UNREADABLE,")
    edit(headers["property_write.h"], "  MASK_UNREADABLE,\n};", "  NOT_KEPT,\n};")

    protocol = parse_protocol(headers.values())

    assert protocol["timeProgramFailure"] == protocol["failures"][2]
    assert protocol.get("notKeptFailure") == protocol["failures"][3]


def test_the_modes_are_the_mode_select_options_without_off_and_normal() -> None:
    protocol = parse_protocol()

    assert protocol["modes"] == [
        option for option in MODE_OPTIONS if option not in (protocol["modeTextOff"], protocol["normalMode"])
    ]


def test_the_modes_keep_the_mode_select_order_whatever_their_levels(headers: dict) -> None:
    edit(headers["fan_level.h"], "AUTOMATIC_HUMIDITY_LEVEL = 8;", "AUTOMATIC_HUMIDITY_LEVEL = 9;")
    edit(headers["fan_level.h"], "AUTOMATIC_CO2_LEVEL = 9;", "AUTOMATIC_CO2_LEVEL = 8;")

    assert parse_protocol(headers.values())["modes"] == parse_protocol()["modes"]


def test_a_header_it_cannot_read_fails_the_page_build(headers: dict) -> None:
    edit(headers["control_paths.h"], 'CONTROL_MODE_PATH = "/sec_touch/mode"', "CONTROL_MODE_PATH = OTHER")

    with pytest.raises(ValueError, match=re.escape("CONTROL_MODE_PATH")):
        parse_protocol(headers.values())


def test_the_protocol_is_bundled() -> None:
    assert bundled_const(bundle_page(MANIFEST, languages()[0]), PROTOCOL_CONST) == parse_protocol()


@pytest.mark.parametrize("language", languages())
def test_every_language_names_every_mode_and_failure(language) -> None:
    protocol = parse_protocol()
    strings = language_strings(language)

    assert set(strings["modes"]) == {protocol["normalMode"], *protocol["modes"]}
    assert set(strings["failures"]) == set(protocol["failures"])


def test_the_js_fixture_protocol_has_the_protocol_keys() -> None:
    fixture = (WEB_DIR / "fixture_protocol.mjs").as_uri()
    script = f'import("{fixture}").then((m) => console.log(JSON.stringify(Object.keys(m.FIXTURE_PROTOCOL))))'
    keys = subprocess.run(["node", "-e", script], capture_output=True, text=True, check=True).stdout

    assert set(json.loads(keys)) == set(parse_protocol())
