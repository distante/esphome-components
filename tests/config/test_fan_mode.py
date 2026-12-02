"""components/sec_touch/readme.md, "Split mode": split mode is the fan's default, and eleven-speed mode warns at
validation that it is deprecated."""

import re

from esphome.components.sec_touch.fan import ELEVEN_SPEED_MODE_DEPRECATED

from esphome_run import FIXTURES_DIR, build_dir, run_esphome

ELEVEN_SPEED_MODE_FIXTURE = FIXTURES_DIR / "valid" / "sec_touch_eleven_speed_mode.yaml"
# The fixture's fan in eleven-speed mode, and its fan in split mode.
ELEVEN_SPEED_FAN_NUMBER = 1
SPLIT_FAN_NUMBER = 2


def test_only_the_fan_in_eleven_speed_mode_warns() -> None:
    result = run_esphome("config", ELEVEN_SPEED_MODE_FIXTURE)

    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    assert output.count(ELEVEN_SPEED_MODE_DEPRECATED.format(fan_number=ELEVEN_SPEED_FAN_NUMBER)) == 1, output
    assert ELEVEN_SPEED_MODE_DEPRECATED.format(fan_number=SPLIT_FAN_NUMBER) not in output, output


def test_only_the_fan_in_eleven_speed_mode_is_built_without_split_mode() -> None:
    result = run_esphome("compile", ELEVEN_SPEED_MODE_FIXTURE, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(ELEVEN_SPEED_MODE_FIXTURE) / "src" / "main.cpp").read_text()
    assert re.findall(r"set_split_mode\((\w+)\)", main_cpp) == ["false", "true"]
