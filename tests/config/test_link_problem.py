"""components/sec_touch/readme.md, "Panel link problem": the default link_problem_after.

Reads the config `esphome config` prints, so the check covers what codegen gets.
"""

from esphome.components import sec_touch
import esphome.config_validation as cv
from esphome.const import CONF_UPDATE_INTERVAL
from esphome.core import TimePeriodMilliseconds
import yaml

from esphome_run import FIXTURES_DIR, run_esphome


def _hub(fixture: str) -> dict:
    result = run_esphome("config", FIXTURES_DIR / "valid" / fixture)
    assert result.returncode == 0, result.stdout + result.stderr
    return yaml.safe_load(result.stdout)["sec_touch"]


def _link_problem_after(hub: dict) -> TimePeriodMilliseconds:
    return cv.positive_time_period_milliseconds(hub[sec_touch.CONF_LINK_PROBLEM_AFTER])


def test_the_default_for_the_default_update_interval_is_the_floor() -> None:
    assert _link_problem_after(_hub("sec_touch_hub_only.yaml")) == sec_touch.LINK_PROBLEM_AFTER_FLOOR


def test_the_default_for_a_long_update_interval_is_two_polls() -> None:
    hub = _hub("sec_touch_update_interval_long.yaml")
    interval = cv.positive_time_period_milliseconds(hub[CONF_UPDATE_INTERVAL])

    assert _link_problem_after(hub) == TimePeriodMilliseconds(milliseconds=sec_touch.LINK_PROBLEM_AFTER_POLLS * interval.total_milliseconds)


def test_the_default_for_update_interval_never_is_the_floor() -> None:
    assert _link_problem_after(_hub("sec_touch_update_interval_never.yaml")) == sec_touch.LINK_PROBLEM_AFTER_FLOOR


def test_the_default_for_a_huge_update_interval_is_the_cap() -> None:
    assert _link_problem_after(_hub("sec_touch_update_interval_huge.yaml")) == sec_touch.LINK_PROBLEM_AFTER_CAP
