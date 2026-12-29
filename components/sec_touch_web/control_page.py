"""The control page (web/control_page.html), bundled by sec_touch's page_bundle.py with two virtual modules built
at every bundle:

- `manifest.mjs`: `MANIFEST`, the entities of each shown pair and of the panel, as the component's to_code reads
  them from the full config.
- `strings.mjs`: `LANGUAGE` and `STRINGS`, the page's text in the one language the YAML picks, from
  web/strings/<language>.json.

Plain standard library, no ESPHome imports, like page_bundle.py.
"""

import importlib.util
import json
from pathlib import Path

WEB_DIR = Path(__file__).parent / "web"
PAGE_FILE = "control_page.html"
STRINGS_DIR = WEB_DIR / "strings"
SEC_TOUCH_DIR = Path(__file__).parent.parent / "sec_touch"
MANIFEST_MODULE = "manifest.mjs"
STRINGS_MODULE = "strings.mjs"
# The consts the virtual modules export.
MANIFEST_CONST = "MANIFEST"
LANGUAGE_CONST = "LANGUAGE"
STRINGS_CONST = "STRINGS"


def _load_sec_touch_module(name: str):
    """A module of sec_touch's, loaded by path: this file runs both as part of the ESPHome component and on its own
    (tests/python), where `esphome.components.sec_touch` doesn't resolve."""
    spec = importlib.util.spec_from_file_location(f"sec_touch_{name}", SEC_TOUCH_DIR / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_page_bundle = _load_sec_touch_module("page_bundle")


def languages() -> list[str]:
    """The languages the page has strings for: one web/strings/<language>.json each."""
    return sorted(p.stem for p in STRINGS_DIR.glob("*.json"))


def language_strings(language: str) -> dict:
    return json.loads((STRINGS_DIR / f"{language}.json").read_text(encoding="utf-8"))


def _virtual_modules(manifest: dict, language: str) -> dict:
    return {
        MANIFEST_MODULE: lambda: _page_bundle.json_const_module(**{MANIFEST_CONST: manifest}),
        STRINGS_MODULE: lambda: _page_bundle.json_const_module(
            **{LANGUAGE_CONST: language, STRINGS_CONST: language_strings(language)}
        ),
    }


def bundle_page(manifest: dict, language: str) -> str:
    """The control page with its modules, `manifest` and the strings of `language` inlined."""
    return _page_bundle.bundle_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))


def gzipped_page(manifest: dict, language: str) -> bytes:
    return _page_bundle.gzipped_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))
