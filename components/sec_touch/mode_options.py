"""The options of a pair's mode select, read from the C++ headers: Off, Normal, then the presets in
fan/_fan_mode.cpp FanModeList order. The mode select (select/__init__.py) offers them; the control page
(../sec_touch_web/control_page.py) shows them without Off and Normal as its mode buttons.

Plain standard library, no ESPHome imports, so control_page.py can load it by path like header_reader.py.
"""

from pathlib import Path

# The headers that declare the option names.
HEADER_FILES = [Path(__file__).parent / "fan_level.h", Path(__file__).parent / "fan" / "fan_display.h"]

_OPTION_NAMES = [
    "MODE_TEXT_OFF",
    "NORMAL_PRESET_NAME",
    "BURST_NAME",
    "AUTOMATIC_HUMIDITY_NAME",
    "AUTOMATIC_CO2_NAME",
    "AUTOMATIC_TIME_NAME",
    "SLEEP_NAME",
]


def read_headers(reader, paths=HEADER_FILES):
    """`reader`, a header_reader.HeaderReader, once it has read each of `paths`."""
    for path in paths:
        reader.read(path)
    return reader


def mode_options(reader) -> list[str]:
    """The options, from `reader`, a header_reader.HeaderReader that has read at least HEADER_FILES."""
    return [reader.get(reader.strings, name) for name in _OPTION_NAMES]
