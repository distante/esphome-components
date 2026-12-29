"""sec_touch_web/control_page.py: the control page bundled with its build-time manifest and one language's strings."""

import json
from pathlib import Path
import re
import sys

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch_web"))

from control_page import (  # noqa: E402
    STRINGS_DIR,
    bundle_page,
    languages,
    language_strings,
)

MANIFEST = {"pairs": [{"fan_number": 1, "name": "Küche", "fan": "fan/Küche"}], "panel": {}}


def const(page: str, name: str):
    """The JSON value of the bundled `const <name> = ...;` line."""
    found = re.findall(rf"^const {name} = (.*);$", page, re.M)
    assert len(found) == 1, f"one const {name} expected, found {len(found)}"
    return json.loads(found[0])


def test_every_language_has_the_same_strings() -> None:
    keys = {language: set(language_strings(language)) for language in languages()}

    assert len(keys) > 1
    assert all(k == keys[languages()[0]] for k in keys.values()), keys


def test_languages_are_the_string_files() -> None:
    assert languages() == sorted(p.stem for p in STRINGS_DIR.glob("*.json"))


@pytest.mark.parametrize("language", languages())
def test_only_the_chosen_language_is_bundled(language) -> None:
    page = bundle_page(MANIFEST, language)

    assert const(page, "LANGUAGE") == language
    assert const(page, "STRINGS") == language_strings(language)
    for other in languages():
        if other == language:
            continue
        differing = [v for k, v in language_strings(other).items() if v != language_strings(language)[k]]
        assert differing, f"{other} and {language} have the same strings"
        assert not any(json.dumps(v, ensure_ascii=False) in page for v in differing)


def test_the_manifest_is_bundled() -> None:
    assert const(bundle_page(MANIFEST, languages()[0]), "MANIFEST") == MANIFEST


def test_a_name_cannot_close_the_script() -> None:
    manifest = {"pairs": [{"fan_number": 1, "name": "</script><!--", "fan": "fan/</script><!--"}], "panel": {}}

    page = bundle_page(manifest, languages()[0])

    assert page.count("</script") == 1
    assert "<!--" not in page.split("<script", 1)[1]
    assert const(page, "MANIFEST") == manifest
