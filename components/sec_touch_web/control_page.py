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
MANIFEST_MODULE = "manifest.mjs"
STRINGS_MODULE = "strings.mjs"


def _load_page_bundle():
    """sec_touch's page_bundle.py, loaded by path so this module runs without ESPHome."""
    path = Path(__file__).parent.parent / "sec_touch" / "page_bundle.py"
    spec = importlib.util.spec_from_file_location("sec_touch_page_bundle", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_page_bundle = _load_page_bundle()


def languages() -> list[str]:
    """The languages the page has strings for: one web/strings/<language>.json each."""
    return sorted(p.stem for p in STRINGS_DIR.glob("*.json"))


def language_strings(language: str) -> dict:
    """The page's strings in `language`."""
    return json.loads((STRINGS_DIR / f"{language}.json").read_text(encoding="utf-8"))


def _virtual_modules(manifest: dict, language: str) -> dict:
    """The page's virtual modules, for page_bundle."""
    return {
        MANIFEST_MODULE: lambda: _page_bundle.json_const_module(MANIFEST=manifest),
        STRINGS_MODULE: lambda: _page_bundle.json_const_module(LANGUAGE=language, STRINGS=language_strings(language)),
    }


def bundle_page(manifest: dict, language: str) -> str:
    """The control page with its modules, `manifest` and the strings of `language` inlined."""
    return _page_bundle.bundle_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))


def gzipped_page(manifest: dict, language: str) -> bytes:
    """The bundled control page, gzipped."""
    return _page_bundle.gzipped_page(WEB_DIR, PAGE_FILE, _virtual_modules(manifest, language))
