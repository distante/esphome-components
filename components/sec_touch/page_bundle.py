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

Flash is small, so the bundle drops what the browser doesn't need: JS comments and each line's leading indentation in
the module script, HTML comments in the markup and CSS comments in style blocks. String, template and regex literals
stay as they are; a JS form the stripper can't read (a string or regex left open) fails the build. HTML and CSS keep
their indentation.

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
# The parts of markup the stripper reads, tried in this order at each `<`: a style block (groups 1-3), an HTML
# comment, a script kept as it is, and a tag, whose quoted attribute values may hold `<!--` or `>`.
_MARKUP = re.compile(
    r"(<style>)(.*?)(</style>)|<!--.*?-->|<script\b.*?</script>"
    r"|<[a-zA-Z/][^\"'>]*(?:(?:\"[^\"]*\"|'[^']*')[^\"'>]*)*>",
    re.S,
)
_CSS_STRING_OR_COMMENT = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|/\*.*?\*/', re.S)
_WORD = re.compile(r"[\w$]+")
# The words after which a `/` starts a regex literal rather than a division.
_REGEX_AFTER_WORDS = {
    "await", "case", "delete", "do", "else", "in", "instanceof", "new", "of", "return", "throw", "typeof", "void",
    "yield",
}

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


def _quoted_end(source: str, start: int) -> int:
    """The index after the string literal that starts at `start`."""
    quote = source[start]
    i = start + 1
    while i < len(source):
        if source[i] == "\\":
            i += 2
            continue
        if source[i] == "\n":
            break
        if source[i] == quote:
            return i + 1
        i += 1
    raise ValueError(f"page script: string left open: {source[start:start + 40]!r}")


def _regex_end(source: str, start: int) -> int:
    """The index after the regex literal, flags included, that starts at `start`."""
    i = start + 1
    in_class = False
    while i < len(source) and source[i] != "\n":
        char = source[i]
        if char == "\\":
            i += 2
            continue
        if char == "[":
            in_class = True
        elif char == "]":
            in_class = False
        elif char == "/" and not in_class:
            return _WORD.match(source, i + 1).end() if _WORD.match(source, i + 1) else i + 1
        i += 1
    raise ValueError(f"page script: regex left open: {source[start:start + 40]!r}")


def _template_end(source: str, start: int) -> tuple[int, bool]:
    """From `start`, inside a template literal's text: the index after its closing backtick (True) or after the `${`
    that opens a substitution (False)."""
    i = start
    while i < len(source):
        if source[i] == "\\":
            i += 2
            continue
        if source[i] == "`":
            return i + 1, True
        if source.startswith("${", i):
            return i + 2, False
        i += 1
    raise ValueError(f"page script: template literal left open: {source[start - 1:start + 40]!r}")


def _squeeze_code(code: str) -> str:
    """Code between literals without leading or trailing spaces on its lines, blank lines or runs of spaces."""
    code = re.sub(r"[ \t]+\n", "\n", code)
    code = re.sub(r"\n[ \t]+", "\n", code)
    code = re.sub(r"\n{2,}", "\n", code)
    return re.sub(r"[ \t]{2,}", " ", code)


def strip_script(source: str) -> str:
    """`source`, a module script, without its comments and its lines' leading indentation. A `/` starts a regex where
    an expression may start: after an operator, an opening bracket, a keyword such as `return`, the start of a
    template substitution, or nothing. After an operand (a name, a property, a literal, a whole template, a postfix
    `++` or `--`) and after `)` or `]` it is a division, so a regex right after `if (...)` is read as code: one holding
    a quote, `//` or `/*` breaks the build or the page."""
    pieces = []
    code = []
    # For each open template substitution, how many `{` inside it are still open.
    substitutions = []
    regex_may_start = True
    after_dot = False

    def literal(text: str) -> None:
        pieces.append(_squeeze_code("".join(code)))
        code.clear()
        pieces.append(text)

    def template_text(start: int) -> tuple[int, bool]:
        """The index after the template text from `start`, and whether a `/` after it may start a regex: only at the
        start of a substitution, not after the whole literal."""
        end, closed = _template_end(source, start)
        literal(source[start - 1 : end])
        if not closed:
            substitutions.append(0)
        return end, not closed

    i = 0
    while i < len(source):
        char = source[i]
        if char in "\"'":
            end = _quoted_end(source, i)
            literal(source[i:end])
            i, regex_may_start = end, False
        elif char == "`":
            i, regex_may_start = template_text(i + 1)
        elif char == "}" and substitutions and substitutions[-1] == 0:
            substitutions.pop()
            i, regex_may_start = template_text(i + 1)
        elif source.startswith("//", i):
            end = source.find("\n", i)
            i = len(source) if end == -1 else end
        elif source.startswith("/*", i):
            end = source.find("*/", i + 2)
            if end == -1:
                raise ValueError("page script: block comment left open")
            code.append("\n" if "\n" in source[i:end] else " ")
            i = end + 2
        elif char == "/" and regex_may_start:
            end = _regex_end(source, i)
            literal(source[i:end])
            i, regex_may_start = end, False
        elif word := _WORD.match(source, i):
            code.append(word.group())
            # A word after `.` names a property, never a keyword.
            i, regex_may_start = word.end(), not after_dot and word.group() in _REGEX_AFTER_WORDS
            after_dot = False
        elif char in "+-" and source.startswith(char, i + 1) and not regex_may_start:
            # A postfix `++` or `--` ends its operand.
            code.append(char * 2)
            i += 2
        else:
            if char in "{}" and substitutions:
                substitutions[-1] += 1 if char == "{" else -1
            code.append(char)
            i += 1
            if not char.isspace():
                regex_may_start = char not in ")]"
                after_dot = char == "."
    literal("")
    return "".join(pieces).strip() + "\n"


def _strip_markup(html: str) -> str:
    """`html` without the HTML comments in its markup, and its style blocks without CSS comments. CSS strings,
    attribute values and scripts stay as they are."""

    def strip_css(css: str) -> str:
        return _CSS_STRING_OR_COMMENT.sub(lambda m: "" if m.group().startswith("/*") else m.group(), css)

    def part(match: re.Match) -> str:
        if match.group(1) is not None:
            return f"{match.group(1)}{strip_css(match.group(2))}{match.group(3)}"
        return "" if match.group().startswith("<!--") else match.group()

    return _MARKUP.sub(part, html)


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
        bodies.append(f"{body.strip()}\n")

    page_script = _module_body(scripts[0][1], page_file, page_file, virtual, resolve)
    script = "\n".join([*bodies, f"{page_script.strip()}\n"])

    names = _TOP_LEVEL_NAME.findall(script)
    duplicates = sorted({n for n in names if names.count(n) > 1})
    if duplicates:
        raise ValueError(f"page modules declare the same top-level names: {', '.join(duplicates)}")

    found = _SCRIPT.search(html)
    before, after = _strip_markup(html[: found.start()]), _strip_markup(html[found.end() :])
    return f"{before}{found.group(1)}\n{strip_script(script)}{found.group(3)}{after}"


def gzipped_page(web_dir: Path, page_file: str, virtual: VirtualModules | None = None) -> bytes:
    """The bundled page, gzipped. mtime=0 keeps the bytes the same for the same page."""
    return gzip.compress(bundle_page(web_dir, page_file, virtual).encode("utf-8"), mtime=0)
