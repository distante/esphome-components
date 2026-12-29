"""components/sec_touch/readme.md, "Write failures": a pair's write_failed event sits on its fan, and the fan's level
and mode writes and the pair's time-program writes all fire it."""

import re

from esphome_run import FIXTURES_DIR, build_dir, run_esphome

FIXTURE = FIXTURES_DIR / "valid" / "sec_touch_fan_write_failed.yaml"


def test_each_event_goes_to_its_fan_and_its_pairs_time_program() -> None:
    result = run_esphome("compile", FIXTURE, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(FIXTURE) / "src" / "main.cpp").read_text()
    wired = re.findall(r"(\w+)->set_write_failed_event\((\w+)\);", main_cpp)
    assert sorted(wired) == [
        ("pair_1_fan", "pair_1_write_failed"),
        ("pair_1_time_program", "pair_1_write_failed"),
        ("pair_2_fan", "pair_2_write_failed"),
    ]
