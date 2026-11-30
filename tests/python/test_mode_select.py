"""select/__init__.py: the mode select's options, read from the C++ headers."""

from pathlib import Path

from esphome import loader

REPO = Path(__file__).resolve().parents[2]
SEC_TOUCH = REPO / "components" / "sec_touch"
# Makes esphome.components.sec_touch resolve to this repo, like external_components does.
loader.install_meta_finder(REPO / "components")

from esphome.components.sec_touch.header_reader import HeaderReader  # noqa: E402
from esphome.components.sec_touch.select import MODE_OPTIONS  # noqa: E402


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
