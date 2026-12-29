"""sec_touch_web/control_page.py: the control page bundled with its build-time manifest and one language's strings."""

import json
from pathlib import Path
import sys

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch_web"))

from bundled_page import bundled_const  # noqa: E402
from control_page import (  # noqa: E402
    LANGUAGE_CONST,
    MANIFEST_CONST,
    STRINGS_CONST,
    bundle_page,
    languages,
    language_strings,
)

MANIFEST = {"pairs": [{"fan_number": 1, "name": "Küche", "fan": "fan/Küche"}], "panel": {}}


def test_every_language_has_the_same_strings() -> None:
    keys = {language: set(language_strings(language)) for language in languages()}

    assert len(keys) > 1
    assert all(k == keys[languages()[0]] for k in keys.values()), keys


@pytest.mark.parametrize("language", languages())
def test_only_the_chosen_language_is_bundled(language) -> None:
    page = bundle_page(MANIFEST, language)

    assert bundled_const(page, LANGUAGE_CONST) == language
    assert bundled_const(page, STRINGS_CONST) == language_strings(language)
    for other in languages():
        if other == language:
            continue
        differing = [v for k, v in language_strings(other).items() if v != language_strings(language)[k]]
        assert differing, f"{other} and {language} have the same strings"
        assert not any(json.dumps(v, ensure_ascii=False) in page for v in differing)


def test_the_manifest_is_bundled() -> None:
    assert bundled_const(bundle_page(MANIFEST, languages()[0]), MANIFEST_CONST) == MANIFEST
