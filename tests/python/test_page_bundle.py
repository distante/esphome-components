"""sec_touch/page_bundle.py: a page and the ES modules it imports, inlined into one gzipped HTML file."""

import gzip
import json
from pathlib import Path
import re
import sys

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch"))

from page_bundle import bundle_page, gzipped_page, json_const_module  # noqa: E402

PAGE = "page.html"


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

    assert page.count("// ── c.mjs ──") == 1
    assert page.index("// ── c.mjs ──") < page.index("// ── a.mjs ──") < page.index("// ── b.mjs ──")
    assert page.index("// ── b.mjs ──") < page.index(f"// ── {PAGE} ──") < page.index("a(b());")
    assert "import" not in page
    assert "export" not in page
    assert page.startswith("<p>before</p>")
    assert page.endswith("</script><p>after</p>\n")


def test_serves_a_virtual_module_from_memory(tmp_path: Path) -> None:
    write_page(tmp_path, 'import { VALUE } from "./virtual.mjs";\nconsole.log(VALUE);\n')

    page = bundle_page(tmp_path, PAGE, {"virtual.mjs": lambda: "export const VALUE = 42;\n"})

    assert "// ── virtual.mjs ──\nconst VALUE = 42;" in page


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
    assert json.loads(re.search(r"^const A = (.*);$", page, re.M).group(1)) == "</script><!--"
