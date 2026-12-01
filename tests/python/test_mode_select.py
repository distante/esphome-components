"""select/__init__.py: the mode select's options, read from the C++ headers."""

from pathlib import Path

from esphome.components import sec_touch
from esphome.components.sec_touch.header_reader import HeaderReader
from esphome.components.sec_touch.select import MODE_OPTIONS

SEC_TOUCH = Path(sec_touch.__file__).parent


def fan_display_string(name: str) -> str:
    reader = HeaderReader()
    reader.read(SEC_TOUCH / "fan" / "fan_display.h")
    return reader.get(reader.strings, name)


def test_the_options_hold_the_off_mode_text() -> None:
    assert fan_display_string("MODE_TEXT_OFF") in MODE_OPTIONS


def test_not_connected_is_no_option() -> None:
    assert fan_display_string("MODE_TEXT_NOT_CONNECTED") not in MODE_OPTIONS


def test_no_option_is_listed_twice() -> None:
    assert len(MODE_OPTIONS) == len(set(MODE_OPTIONS))
