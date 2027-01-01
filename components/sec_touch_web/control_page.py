"""The control page (web/control_page.html), bundled by sec_touch's page_bundle.py with the virtual modules below,
built at every bundle:

- `manifest.mjs`: `MANIFEST`, the entities of each shown pair and of the panel, and the panel's global settings poll
  interval, as the component's to_code reads them from the full config.
- `strings.mjs`: `LANGUAGE` and `STRINGS`, the page's text in the one language the YAML picks, from
  web/strings/<language>.json.
- `protocol.mjs`: `PROTOCOL`, what the page writes, matches the device's words against and counts time in, read
  from HEADER_FILES by sec_touch's header_reader.py; its docstring lists the declaration forms it can read.

Plain standard library, no ESPHome imports, like page_bundle.py.
"""

import importlib.util
import json
from pathlib import Path

WEB_DIR = Path(__file__).parent / "web"
PAGE_FILE = "control_page.html"
STRINGS_DIR = WEB_DIR / "strings"
SEC_TOUCH_DIR = Path(__file__).parent.parent / "sec_touch"
MANIFEST_MODULE = "manifest.mjs"
STRINGS_MODULE = "strings.mjs"
PROTOCOL_MODULE = "protocol.mjs"
# The consts the virtual modules export.
MANIFEST_CONST = "MANIFEST"
LANGUAGE_CONST = "LANGUAGE"
STRINGS_CONST = "STRINGS"
PROTOCOL_CONST = "PROTOCOL"
# The WriteFailure member that only time-program writes report, for the page's writes.mjs failWrite.
_TIME_PROGRAM_FAILURE = "MASK_UNREADABLE"
# The WriteFailure member of a write the panel didn't keep, for the page's summer ventilation toast.
_NOT_KEPT_FAILURE = "NOT_KEPT"
# The name prefix of the live-state entities' state words in time_program_live_words.h.
_LIVE_STATE_WORD_PREFIX = "LIVE_STATE_"


def _load_sec_touch_module(name: str):
    """A module of sec_touch's, loaded by path: this file runs both as part of the ESPHome component and on its own
    (tests/python), where `esphome.components.sec_touch` doesn't resolve."""
    spec = importlib.util.spec_from_file_location(f"sec_touch_{name}", SEC_TOUCH_DIR / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_page_bundle = _load_sec_touch_module("page_bundle")
HeaderReader = _load_sec_touch_module("header_reader").HeaderReader
_mode_options = _load_sec_touch_module("mode_options")
HEADER_FILES = [
    Path(__file__).parent / "control_paths.h",
    *_mode_options.HEADER_FILES,
    SEC_TOUCH_DIR / "property_write.h",
    SEC_TOUCH_DIR / "time_program_live_words.h",
    SEC_TOUCH_DIR / "time_units.h",
    SEC_TOUCH_DIR / "scan_outcome.h",
]


def languages() -> list[str]:
    """The languages the page has strings for: one web/strings/<language>.json each."""
    return sorted(p.stem for p in STRINGS_DIR.glob("*.json"))


def language_strings(language: str) -> dict:
    return json.loads((STRINGS_DIR / f"{language}.json").read_text(encoding="utf-8"))


def parse_protocol(header_files=HEADER_FILES) -> dict:
    """The contents of protocol.mjs, read from `header_files`."""
    header = _mode_options.read_headers(HeaderReader(), header_files)
    normal_mode = header.get(header.strings, "NORMAL_PRESET_NAME")
    mode_text_off = header.get(header.strings, "MODE_TEXT_OFF")
    failures = header.get(header.string_tables, "WRITE_FAILURE_NAMES")
    failure_members = header.get(header.enums, "WriteFailure")
    return {
        "modePath": header.get(header.strings, "CONTROL_MODE_PATH"),
        "modeFanNumberKey": header.get(header.strings, "CONTROL_MODE_FAN_NUMBER_KEY"),
        "modeKey": header.get(header.strings, "CONTROL_MODE_MODE_KEY"),
        "offLevel": header.get(header.ints, "OFF_LEVEL"),
        "minNormalLevel": header.get(header.ints, "MIN_NORMAL_LEVEL"),
        "maxNormalLevel": header.get(header.ints, "MAX_NORMAL_LEVEL"),
        "levelNames": {str(level): name for level, name in header.get(header.pair_tables, "LEVEL_NAMES")},
        "modes": [mode for mode in _mode_options.mode_options(header) if mode not in (mode_text_off, normal_mode)],
        "normalMode": normal_mode,
        "automaticTimeMode": header.get(header.strings, "AUTOMATIC_TIME_NAME"),
        "modeTextOff": mode_text_off,
        "modeTextNotConnected": header.get(header.strings, "MODE_TEXT_NOT_CONNECTED"),
        "modeTextUnknown": header.get(header.strings, "MODE_TEXT_UNKNOWN"),
        "failures": failures,
        "timeProgramFailure": failures[failure_members.index(_TIME_PROGRAM_FAILURE)],
        "notKeptFailure": failures[failure_members.index(_NOT_KEPT_FAILURE)],
        "switchTimePrefix": header.get(header.strings, "SWITCH_TIME_NAME_PREFIX"),
        "liveStateWords": [word for name, word in header.strings.items() if name.startswith(_LIVE_STATE_WORD_PREFIX)],
        "msPerS": header.get(header.ints, "MS_PER_S"),
        "msPerMinute": header.get(header.ints, "MS_PER_MINUTE"),
        "minutesPerHour": header.get(header.ints, "MINUTES_PER_HOUR"),
        "hoursPerDay": header.get(header.ints, "HOURS_PER_DAY"),
        "lateClockReadMs": header.get(header.ints, "LATE_CLOCK_READ_MS"),
        "taskTimeoutMs": header.get(header.ints, "TASK_TIMEOUT_MS"),
    }


def _virtual_modules(manifest: dict, language: str) -> dict:
    return {
        MANIFEST_MODULE: lambda: _page_bundle.json_const_module(**{MANIFEST_CONST: manifest}),
        STRINGS_MODULE: lambda: _page_bundle.json_const_module(
            **{LANGUAGE_CONST: language, STRINGS_CONST: language_strings(language)}
        ),
        PROTOCOL_MODULE: lambda: _page_bundle.json_const_module(**{PROTOCOL_CONST: parse_protocol()}),
    }


def bundle_page(manifest: dict, language: str) -> str:
    """The control page with its modules, `manifest` and the strings of `language` inlined."""
    return _page_bundle.bundle_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))


def gzipped_page(manifest: dict, language: str) -> bytes:
    return _page_bundle.gzipped_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))
