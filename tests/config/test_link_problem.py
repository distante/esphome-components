"""components/sec_touch/readme.md, "Panel link problem": the default link_problem_after never passes the cap.

Reads the config `esphome config` prints, so the check covers what codegen gets.
"""

from esphome.components import sec_touch
import esphome.config_validation as cv
import yaml

from esphome_run import FIXTURES_DIR, run_esphome


def test_the_default_for_a_huge_update_interval_is_the_cap() -> None:
    result = run_esphome("config", FIXTURES_DIR / "valid" / "sec_touch_update_interval_huge.yaml")
    assert result.returncode == 0, result.stdout + result.stderr
    hub = yaml.safe_load(result.stdout)["sec_touch"]

    after = cv.positive_time_period_milliseconds(hub[sec_touch.CONF_LINK_PROBLEM_AFTER])

    assert after == sec_touch.LINK_PROBLEM_AFTER_CAP
