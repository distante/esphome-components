"""components/sec_touch_web: the stock UI query reaches the handler, and the bundled page is in flash."""

import re

import pytest

from esphome_run import FIXTURES_DIR, build_dir, run_esphome

DEFAULTS = FIXTURES_DIR / "valid" / "sec_touch_web_defaults.yaml"
OPTIONS = FIXTURES_DIR / "valid" / "sec_touch_web_options_captive_portal_sniffer.yaml"


@pytest.mark.parametrize(("fixture", "query"), [(DEFAULTS, "ui=esphome"), (OPTIONS, "stock-ui=1")])
def test_the_stock_ui_query_reaches_the_handler(fixture, query) -> None:
    result = run_esphome("compile", fixture, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(fixture) / "src" / "main.cpp").read_text()
    assert re.findall(r'control_page->set_stock_ui_query\("([^"]*)"\);', main_cpp) == [query]


def test_the_page_is_emitted_into_flash() -> None:
    result = run_esphome("compile", DEFAULTS, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(DEFAULTS) / "src" / "main.cpp").read_text()
    assert "SEC_TOUCH_CONTROL_PAGE[]" in main_cpp
    assert re.search(r"constexpr size_t SEC_TOUCH_CONTROL_PAGE_SIZE = [1-9]\d*", main_cpp)
