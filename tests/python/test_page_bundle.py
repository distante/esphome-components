"""sec_touch/page_bundle.py: a page and the ES modules it imports, inlined into one gzipped HTML file."""

import gzip
from pathlib import Path
import re
import subprocess
import sys

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch"))

from bundled_page import bundled_const  # noqa: E402
from page_bundle import bundle_page, gzipped_page, json_const_module  # noqa: E402

PAGE = "page.html"
# A control page manifest with a pair and every panel entity, so the bundled page holds every module.
CONTROL_MANIFEST = {
    "pairs": [{"fan_number": 1, "name": "Küche", "fan": "fan/Küche", "switch_times": []}],
    "panel": {"global_settings_update_interval": 30000, "clock_drift": "sensor/Drift"},
}


def write_page(web_dir: Path, script: str) -> None:
    web_dir.mkdir(exist_ok=True)
    (web_dir / PAGE).write_text(f'<p>before</p><script type="module">\n{script}</script><p>after</p>\n', encoding="utf-8")


def write_module(web_dir: Path, name: str, source: str) -> None:
    (web_dir / name).write_text(source, encoding="utf-8")


def test_inlines_each_module_once_dependencies_first(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { a } from "./a.mjs";\nimport { b } from "./b.mjs";\na(b());\n')
    write_module(tmp_path, "a.mjs", 'import { c } from "./c.mjs";\nexport function a(x) { return c(x); }\n')
    write_module(tmp_path, "b.mjs", 'import {\n  c,\n} from "./c.mjs";\nexport const b = () => c(1);\n')
    write_module(tmp_path, "c.mjs", "export function c(x) { return x; }\n")

    page = bundle_page(tmp_path, PAGE)

    assert page.count("function c(") == 1
    assert page.index("function c(") < page.index("function a(") < page.index("const b =") < page.index("a(b());")
    assert "import" not in page
    assert "export" not in page
    assert page.startswith("<p>before</p>")
    assert page.endswith("</script><p>after</p>\n")


def test_serves_a_virtual_module_from_memory(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { VALUE } from "./virtual.mjs";\nconsole.log(VALUE);\n')

    page = bundle_page(tmp_path, PAGE, {"virtual.mjs": lambda: "export const VALUE = 42;\n"})

    assert "\nconst VALUE = 42;\nconsole.log(VALUE);" in page


def test_only_the_page_may_import_a_virtual_module(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { helper } from "./helper.mjs";\nhelper();\n')
    write_module(tmp_path, "helper.mjs", 'import { VALUE } from "./virtual.mjs";\nexport function helper() { return VALUE; }\n')

    with pytest.raises(ValueError, match=r"helper\.mjs.*only page\.html may import virtual\.mjs"):
        bundle_page(tmp_path, PAGE, {"virtual.mjs": lambda: "export const VALUE = 42;\n"})


def test_refuses_an_as_rename(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { a as b } from "./a.mjs";\nb();\n')
    write_module(tmp_path, "a.mjs", "export function a() {}\n")

    with pytest.raises(ValueError, match=r"page\.html: `as` renames"):
        bundle_page(tmp_path, PAGE)


def test_refuses_an_export_form_it_cannot_strip(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { a } from "./a.mjs";\na();\n')
    write_module(tmp_path, "a.mjs", "function a() {}\nexport { a };\n")

    with pytest.raises(ValueError, match=r"a\.mjs: unsupported import or export form.*export \{ a \};"):
        bundle_page(tmp_path, PAGE)


def test_refuses_an_import_cycle(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { a } from "./a.mjs";\na();\n')
    write_module(tmp_path, "a.mjs", 'import { b } from "./b.mjs";\nexport function a() { b(); }\n')
    write_module(tmp_path, "b.mjs", 'import { a } from "./a.mjs";\nexport function b() { a(); }\n')

    with pytest.raises(ValueError, match=r"a\.mjs: import cycle"):
        bundle_page(tmp_path, PAGE)


def test_refuses_a_top_level_name_two_modules_declare(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { a } from "./a.mjs";\nconst shared = 1;\na(shared);\n')
    write_module(tmp_path, "a.mjs", "const shared = 2;\nexport function a() { return shared; }\n")

    with pytest.raises(ValueError, match="same top-level names: shared"):
        bundle_page(tmp_path, PAGE)


@pytest.mark.parametrize("scripts", [0, 2])
def test_refuses_a_page_without_exactly_one_module_script(tmp_path: Path, scripts: int) -> None:
    (tmp_path / PAGE).write_text('<script type="module">\n</script>\n' * scripts, encoding="utf-8")

    with pytest.raises(ValueError, match=rf'exactly one <script type="module">, found {scripts}'):
        bundle_page(tmp_path, PAGE)


def test_the_gzipped_page_is_the_bundled_page_and_the_same_at_every_build(tmp_path: Path) -> None:
    write_page(tmp_path, 'console.log("page");\n')

    first = gzipped_page(tmp_path, PAGE)

    assert gzip.decompress(first).decode("utf-8") == bundle_page(tmp_path, PAGE)
    # The gzip header's MTIME field (RFC 1952): zero, so the build's clock never changes the bytes.
    assert first[4:8] == bytes(4)


def test_a_json_const_module_exports_each_value_as_one_const() -> None:
    module = json_const_module(A={"x": [1, "ä"]}, B="b")

    assert module == 'export const A = {"x": [1, "ä"]};\nexport const B = "b";\n'


def test_a_json_const_cannot_close_the_module_script(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { A } from "./a.mjs";\nconsole.log(A);\n')

    page = bundle_page(tmp_path, PAGE, {"a.mjs": lambda: json_const_module(A="</script><!--")})

    assert page.count("</script") == 1
    assert "<!--" not in page
    assert bundled_const(page, "A") == "</script><!--"


# ── stripping comments and indentation ──

TRICKY_MODULE = r"""// a line comment
/* a block
   comment */
export function tricky(a, b) {
    const url = "http://x/*y*/";  // trailing
    const single = '//not a comment, /* nor this */';
    const multi = `line one
    // kept in the template ${"a" /* inner comment */ + `nested // ${a / b}`}
      indented`;
    const words = "{one} {two}".replace(/\{(\w+)\}/g, (all, word) => word.toUpperCase());
    const digits = [/^\d+$/.test("42"), /[/]/.source, /\//.source];
    const divided = (a) / b / 2;
    return [url, single, multi, words, digits, divided, typeof /y/];
}
"""


def run_node(script: str) -> str:
    command = ["node", "--input-type=module", "-e", script]
    return subprocess.run(command, capture_output=True, text=True, check=True).stdout


def module_script(page: str) -> str:
    return re.search(r'<script type="module">(.*?)</script>', page, re.S).group(1)


def test_the_bundle_strips_js_comments_and_indentation_but_keeps_what_the_code_does(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { tricky } from "./tricky.mjs";\nconsole.log(JSON.stringify(tricky(8, 2)));\n')
    write_module(tmp_path, "tricky.mjs", TRICKY_MODULE)

    script = module_script(bundle_page(tmp_path, PAGE))

    module = (tmp_path / "tricky.mjs").as_uri()
    source = f'import {{ tricky }} from "{module}";\nconsole.log(JSON.stringify(tricky(8, 2)));'
    assert run_node(script) == run_node(source)
    for comment in ("a line comment", "a block", "trailing", "inner comment"):
        assert comment not in script
    assert "    // kept in the template" in script
    assert "\n      indented`" in script
    assert not [line for line in script.splitlines() if line.startswith((" ", "\t")) and "template" not in line
                and "indented" not in line]


@pytest.mark.parametrize(
    "expression",
    [
        # A regex that starts a second substitution of the same template.
        '`${a} ${/[//]/.test("/")}`',
        # A division after a whole template literal.
        "`8` / b",
        # A division after a postfix increment.
        "a++ / b",
        # A division after a property named like a keyword.
        "({ of: a }).of / b",
    ],
)
def test_the_bundle_reads_a_slash_after_each_operand_form_right(tmp_path: Path, expression: str) -> None:
    source = f"export function odd(a, b) {{\n  const value = {expression}; // a note\n  return value;\n}}\n"
    write_page(tmp_path, 'import { odd } from "./odd.mjs";\nconsole.log(JSON.stringify(odd(8, 2)));\n')
    write_module(tmp_path, "odd.mjs", source)

    script = module_script(bundle_page(tmp_path, PAGE))

    module = (tmp_path / "odd.mjs").as_uri()
    assert run_node(script) == run_node(f'import {{ odd }} from "{module}";\nconsole.log(JSON.stringify(odd(8, 2)));')
    assert "a note" not in script


def test_the_bundle_strips_html_and_css_comments_but_not_css_strings(tmp_path: Path) -> None:
    (tmp_path / PAGE).write_text(
        '<!-- page note -->\n<style>\n  /* style note */\n  a::after { content: "/* kept */"; }\n</style>\n'
        '<script type="module">\nconsole.log(1);\n</script>\n<!-- end note -->\n',
        encoding="utf-8",
    )

    page = bundle_page(tmp_path, PAGE)

    for comment in ("page note", "style note", "end note"):
        assert comment not in page
    assert 'content: "/* kept */";' in page


def test_the_bundle_keeps_comment_marks_inside_css_and_attribute_values(tmp_path: Path) -> None:
    (tmp_path / PAGE).write_text(
        '<style>\n  a::after { content: "<!-- css -->"; }\n</style>\n'
        "<p title=\"<!-- double -->\" data-x='<!-- single -->'>text<!-- note --></p>\n"
        '<script type="module">\nconsole.log(1);\n</script>\n',
        encoding="utf-8",
    )

    page = bundle_page(tmp_path, PAGE)

    for kept in ('content: "<!-- css -->";', 'title="<!-- double -->"', "data-x='<!-- single -->'"):
        assert kept in page
    assert "note" not in page


@pytest.mark.parametrize("page", ["control_en", "control_de", "sniffer"])
def test_the_real_pages_bundle_to_a_module_script_that_parses(tmp_path: Path, page: str) -> None:
    if page == "sniffer":
        sys.path.insert(0, str(REPO / "components" / "sec_touch_sniffer"))
        from sniffer_page import bundle_page as bundle  # noqa: PLC0415

        html = bundle()
    else:
        sys.path.insert(0, str(REPO / "components" / "sec_touch_web"))
        from control_page import bundle_page as bundle  # noqa: PLC0415

        html = bundle(CONTROL_MANIFEST, page.removeprefix("control_"))
    script = tmp_path / "page.mjs"
    script.write_text(module_script(html), encoding="utf-8")

    subprocess.run(["node", "--check", str(script)], capture_output=True, text=True, check=True)
    assert not re.search(r"^\s*//", script.read_text(encoding="utf-8"), re.M)
