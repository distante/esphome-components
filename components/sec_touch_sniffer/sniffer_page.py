"""The sniffer page (web/sniffer_page.html), bundled by sec_touch's page_bundle.py with one virtual module.

`catalogue.mjs` is built at every bundle from C++ headers: the known-property catalogue (.specs/sniffer.md) from
sec_touch's protocol_ids.h and fan_level.h, the units a time of day is checked against from sec_touch's time_units.h,
the write probe's value rules from sec_touch's data_message.h, and the default discover range, the goal names and the
cap on a scan's ID list from this component's property_slots.h and scan_goal.h.

sec_touch's header_reader.py reads the headers; its docstring lists the declaration forms it can read. Anything the
catalogue uses that it cannot read fails the build.
"""

import importlib.util
import json
from pathlib import Path

WEB_DIR = Path(__file__).parent / "web"
PAGE_FILE = "sniffer_page.html"
HEADER_DIR = Path(__file__).parent.parent / "sec_touch"
SNIFFER_HEADER_DIR = Path(__file__).parent
CATALOGUE_MODULE = "catalogue.mjs"

PROTOCOL_IDS_FILE = "protocol_ids.h"
FAN_LEVEL_FILE = "fan_level.h"
PROPERTY_SLOTS_FILE = "property_slots.h"
SCAN_GOAL_FILE = "scan_goal.h"
DATA_MESSAGE_FILE = "data_message.h"
TIME_UNITS_FILE = "time_units.h"
# NUL: the SET frames a probe's value with `%s`, so the value ends at its first NUL. The wire bytes come from
# data_message.h.
NUL_BYTE = 0


def _load_sec_touch_module(name: str):
    """A module of sec_touch's, loaded by path: this file runs both as part of the ESPHome component and on its own
    (tests/python, the page preview in the readme), where `esphome.components.sec_touch` doesn't resolve."""
    spec = importlib.util.spec_from_file_location(f"sec_touch_{name}", HEADER_DIR / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


HeaderReader = _load_sec_touch_module("header_reader").HeaderReader
_page_bundle = _load_sec_touch_module("page_bundle")


def _names_by(header: HeaderReader, name: str, key_type: type) -> dict:
    """{key: name} from the header's table `name` of {key, name} pairs, failing on a wrong type or a repeated key."""
    entries = header.get(header.pair_tables, name)
    where = f"{header.defined_in[name]}: {name}"
    names = {}
    for key, text in entries:
        if not isinstance(key, key_type) or not isinstance(text, str):
            raise ValueError(f"{where}: entry {{{key}, {text}}} has the wrong types")
        if str(key) in names:
            raise ValueError(f"{where}: {key} appears twice")
        names[str(key)] = text
    return names


def parse_catalogue(header_dir: Path = HEADER_DIR, sniffer_header_dir: Path = SNIFFER_HEADER_DIR) -> dict:
    """The contents of catalogue.mjs, read from the headers the module docstring names."""
    header = HeaderReader()
    header.read(header_dir / FAN_LEVEL_FILE)
    header.read(header_dir / PROTOCOL_IDS_FILE)
    header.read(header_dir / DATA_MESSAGE_FILE)
    header.read(header_dir / TIME_UNITS_FILE)
    header.read(sniffer_header_dir / PROPERTY_SLOTS_FILE)
    header.read(sniffer_header_dir / SCAN_GOAL_FILE)
    return {
        "levelIds": header.get(header.int_arrays, "FAN_LEVEL_IDS"),
        "labelIds": header.get(header.int_arrays, "FAN_LABEL_IDS"),
        "summerVentilationId": header.get(header.ints, "SUMMER_VENTILATION_PROPERTY_ID"),
        "dateId": header.get(header.ints, "DATE_PROPERTY_ID"),
        "clockId": header.get(header.ints, "CLOCK_PROPERTY_ID"),
        "timeProgramEnabledIds": header.get(header.int_arrays, "TIME_PROGRAM_ENABLED_IDS"),
        "timeProgramTimeIds": header.get(header.int_arrays, "TIME_PROGRAM_TIME_IDS"),
        "timeProgramLevelIds": header.get(header.int_arrays, "TIME_PROGRAM_LEVEL_IDS"),
        "switchTimeCount": header.get(header.ints, "SWITCH_TIME_COUNT"),
        "maxSwitchTimeLevel": header.get(header.ints, "MAX_SWITCH_TIME_LEVEL"),
        "timeUnits": {
            "hoursPerDay": header.get(header.ints, "HOURS_PER_DAY"),
            "minutesPerHour": header.get(header.ints, "MINUTES_PER_HOUR"),
            "secondsPerMinute": header.get(header.ints, "SECONDS_PER_MINUTE"),
        },
        "enabledMaskNames": {
            "none": header.get(header.strings, "ENABLED_MASK_NONE_NAME"),
            "separator": header.get(header.strings, "ENABLED_MASK_SEPARATOR"),
            "suffix": header.get(header.strings, "ENABLED_MASK_SUFFIX"),
        },
        "levelNames": _names_by(header, "LEVEL_NAMES", int),
        "labelNames": header.get(header.string_tables, "NAME_MAPPING"),
        "summerVentilationNames": _names_by(header, "SUMMER_VENTILATION_NAMES", str),
        "discoverRange": {
            "from": header.get(header.ints, "DEFAULT_DISCOVER_FROM"),
            "to": header.get(header.ints, "DEFAULT_DISCOVER_TO"),
        },
        "goals": {
            "discover": header.get(header.strings, "SCAN_GOAL_DISCOVER_NAME"),
            "check": header.get(header.strings, "SCAN_GOAL_CHECK_NAME"),
        },
        "scanListCap": header.get(header.ints, "MAX_SCAN_LIST_IDS"),
        "probeValueCap": header.get(header.ints, "SET_VALUE_CAP"),
        "probeForbiddenBytes": [
            NUL_BYTE,
            header.get(header.ints, "WIRE_TAB"),
            header.get(header.ints, "WIRE_STX"),
            header.get(header.ints, "WIRE_ETX"),
        ],
    }


def catalogue_module(header_dir: Path = HEADER_DIR) -> str:
    """The source of the virtual catalogue.mjs: one `CATALOGUE` const, built from the headers at every call.

    `<` is written as \\u003c (the same string to JSON and JS) so no name can close the page's inline script with
    `</script` or open an HTML comment with `<!--`.
    """
    catalogue = json.dumps(parse_catalogue(header_dir), ensure_ascii=False).replace("<", "\\u003c")
    return f"export const CATALOGUE = {catalogue};\n"


def _virtual_modules(header_dir: Path) -> dict:
    """The page's virtual modules, for page_bundle."""
    return {CATALOGUE_MODULE: lambda: catalogue_module(header_dir)}


def bundle_page(web_dir: Path = WEB_DIR, header_dir: Path = HEADER_DIR) -> str:
    """The sniffer page with its modules and the catalogue inlined."""
    return _page_bundle.bundle_page(web_dir, PAGE_FILE, _virtual_modules(header_dir))


def gzipped_page(web_dir: Path = WEB_DIR, header_dir: Path = HEADER_DIR) -> bytes:
    """The bundled sniffer page, gzipped."""
    return _page_bundle.gzipped_page(web_dir, PAGE_FILE, _virtual_modules(header_dir))
