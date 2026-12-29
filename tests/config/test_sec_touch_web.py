"""components/sec_touch_web: the stock UI query reaches the handler, and each page component's bundled page is in
flash."""

import re

import pytest

from esphome.components import sec_touch_sniffer, sec_touch_web

from esphome_run import FIXTURES_DIR, build_dir, run_esphome

DEFAULTS = FIXTURES_DIR / "valid" / "sec_touch_web_defaults.yaml"
OPTIONS = FIXTURES_DIR / "valid" / "sec_touch_web_options_captive_portal_sniffer.yaml"
# The query OPTIONS sets.
OPTIONS_STOCK_UI_QUERY = "stock-ui=1"


@pytest.mark.parametrize(
    ("fixture", "query"), [(DEFAULTS, sec_touch_web.DEFAULT_STOCK_UI_QUERY), (OPTIONS, OPTIONS_STOCK_UI_QUERY)]
)
def test_the_stock_ui_query_reaches_the_handler(fixture, query) -> None:
    result = run_esphome("compile", fixture, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(fixture) / "src" / "main.cpp").read_text()
    assert re.findall(r'control_page->set_stock_ui_query\("([^"]*)"\);', main_cpp) == [query]


@pytest.mark.parametrize("array", [sec_touch_web.PAGE_ARRAY, sec_touch_sniffer.PAGE_ARRAY])
def test_the_page_is_emitted_into_flash(array) -> None:
    result = run_esphome("compile", OPTIONS, "--only-generate")
    assert result.returncode == 0, result.stdout + result.stderr

    main_cpp = (build_dir(OPTIONS) / "src" / "main.cpp").read_text()
    assert f"{array}[]" in main_cpp
    assert re.search(rf"constexpr size_t {array}_SIZE = [1-9]\d*", main_cpp)
