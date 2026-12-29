"""Bundles a page into one gzipped HTML file for flash.

A page (web/<page>.html) imports plain ES modules from its web/ folder so `node --test` can test them. The device
serves a single file, so the build inlines those modules into the page's module script: dependencies first, each
once, with their `import` lines and `export` keywords removed. Only the forms the pages use are supported, and
anything else fails the build rather than shipping a page that breaks in the browser:

- `import { a, b } from "./name.mjs";` (may span lines; no `as` renames)
- `export function`, `export async function`, `export const`, `export let`, `export class`

A virtual module has no file in web/: the caller passes a function that returns its source, built at every bundle
(the sniffer's catalogue from C++ headers, for example). Only the page may import one; the tested modules take its
contents as an argument.

Plain standard library, no ESPHome imports: it runs both as part of an ESPHome component and on its own
(tests/python, the page preview in the readme).
"""

from collections.abc import Callable, Mapping
import gzip
import json
from pathlib import Path
import re

_SCRIPT = re.compile(r'(<script type="module">)(.*?)(</script>)', re.S)
_IMPORT = re.compile(r'^import\s*\{([^}]*)\}\s*from\s*"\./([\w.-]+\.mjs)";[ \t]*\n?', re.M)
_EXPORT = re.compile(r"^export (?=(?:async )?function |const |let |class )", re.M)
_LEFTOVER = re.compile(r"^[ \t]*(?:import|export)\b", re.M)
_TOP_LEVEL_NAME = re.compile(r"^(?:async )?(?:function\*?|const|let|class) (\w+)", re.M)

VirtualModules = Mapping[str, Callable[[], str]]


def json_const_module(**consts) -> str:
    """The source of a virtual module that exports each keyword as a `const` holding its value as JSON.

    `<` is written as \\u003c (the same string to JSON and JS) so no value can close the page's inline script with
    `</script` or open an HTML comment with `<!--`.
    """
    lines = []
    for name, value in consts.items():
        literal = json.dumps(value, ensure_ascii=False).replace("<", "\\u003c")
        lines.append(f"export const {name} = {literal};\n")
    return "".join(lines)


def _module_body(source: str, name: str, page_file: str, virtual: VirtualModules, resolve) -> str:
    """The source with its imports resolved through `resolve` and removed, and `export` dropped."""
    for names, dependency in _IMPORT.findall(source):
        if " as " in names:
            raise ValueError(f"{name}: `as` renames are not supported by the page bundle")
        if dependency in virtual and name != page_file:
            raise ValueError(f"{name}: only {page_file} may import {dependency}; take its contents as an argument")
        resolve(dependency)
    body = _EXPORT.sub("", _IMPORT.sub("", source))
    leftover = _LEFTOVER.search(body)
    if leftover is not None:
        line = body[leftover.start() :].splitlines()[0]
        raise ValueError(f"{name}: unsupported import or export form for the page bundle: {line.strip()}")
    return body


def bundle_page(web_dir: Path, page_file: str, virtual: VirtualModules | None = None) -> str:
    """`page_file` from `web_dir` with every module it imports inlined into its module script."""
    virtual = virtual or {}
    html = (web_dir / page_file).read_text(encoding="utf-8")
    scripts = _SCRIPT.findall(html)
    if len(scripts) != 1:
        raise ValueError(f"{page_file} must have exactly one <script type=\"module\">, found {len(scripts)}")

    bodies = []
    done = set()
    in_progress = set()

    def resolve(module: str):
        if module in done:
            return
        if module in in_progress:
            raise ValueError(f"{module}: import cycle in the page modules")
        in_progress.add(module)
        if module in virtual:
            source = virtual[module]()
        else:
            source = (web_dir / module).read_text(encoding="utf-8")
        body = _module_body(source, module, page_file, virtual, resolve)
        in_progress.discard(module)
        done.add(module)
        bodies.append(f"// ── {module} ──\n{body.strip()}\n")

    page_script = _module_body(scripts[0][1], page_file, page_file, virtual, resolve)
    script = "\n".join([*bodies, f"// ── {page_file} ──\n{page_script.strip()}\n"])

    names = _TOP_LEVEL_NAME.findall(script)
    duplicates = sorted({n for n in names if names.count(n) > 1})
    if duplicates:
        raise ValueError(f"page modules declare the same top-level names: {', '.join(duplicates)}")

    return _SCRIPT.sub(lambda m: f"{m.group(1)}\n{script}{m.group(3)}", html, count=1)


def gzipped_page(web_dir: Path, page_file: str, virtual: VirtualModules | None = None) -> bytes:
    """The bundled page, gzipped. mtime=0 keeps the bytes the same for the same page."""
    return gzip.compress(bundle_page(web_dir, page_file, virtual).encode("utf-8"), mtime=0)
