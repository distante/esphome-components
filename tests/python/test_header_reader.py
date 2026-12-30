"""sec_touch/header_reader.py: the declaration forms it reads, on small headers written by each test."""

from pathlib import Path
import sys

import pytest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "components" / "sec_touch"))

from header_reader import HeaderReader  # noqa: E402


def read(tmp_path: Path, source: str) -> HeaderReader:
    header = tmp_path / "x.h"
    header.write_text(source, encoding="utf-8")
    reader = HeaderReader()
    reader.read(header)
    return reader


def test_reads_a_string_view_constant_as_a_string(tmp_path: Path) -> None:
    reader = read(tmp_path, 'constexpr std::string_view SOME_PATH = "/some/path";\n')

    assert reader.get(reader.strings, "SOME_PATH") == "/some/path"


def test_a_string_view_constant_must_be_a_literal(tmp_path: Path) -> None:
    with pytest.raises(ValueError, match="SOME_PATH"):
        read(tmp_path, 'constexpr std::string_view SOME_PATH = OTHER;\n')


def test_reads_an_array_of_string_literals_as_a_string_table(tmp_path: Path) -> None:
    reader = read(tmp_path, 'inline constexpr std::array<const char *, 2> SOME_NAMES = {"a b",\n  "c"};\n')

    assert reader.get(reader.string_tables, "SOME_NAMES") == ["a b", "c"]


def test_an_array_of_strings_must_hold_its_declared_count(tmp_path: Path) -> None:
    with pytest.raises(ValueError, match="SOME_NAMES declares 3 entries, found 2"):
        read(tmp_path, 'constexpr std::array<const char *, 3> SOME_NAMES = {"a", "b"};\n')


def test_an_array_of_strings_holds_only_literals(tmp_path: Path) -> None:
    with pytest.raises(ValueError, match="SOME_NAMES"):
        read(tmp_path, 'constexpr std::array<const char *, 2> SOME_NAMES = {"a", OTHER};\n')


def test_reads_an_enum_class_as_its_member_names_in_order(tmp_path: Path) -> None:
    reader = read(tmp_path, "enum class Some : uint8_t {\n  /// First.\n  FIRST,\n  SECOND,\n};\n")

    assert reader.get(reader.enums, "Some") == ["FIRST", "SECOND"]


def test_an_enum_with_set_values_is_not_read(tmp_path: Path) -> None:
    reader = read(tmp_path, "enum class Some : uint8_t { FIRST = 1, SECOND };\n")

    with pytest.raises(ValueError, match="no Some"):
        reader.get(reader.enums, "Some")


@pytest.mark.parametrize("int_type", ["uint32_t", "unsigned long", "const unsigned long"])
def test_reads_a_wider_unsigned_int_constant(tmp_path: Path, int_type: str) -> None:
    reader = read(tmp_path, f"constexpr {int_type} SOME_MS = 2000;\n")

    assert reader.get(reader.ints, "SOME_MS") == 2000


def test_reads_a_product_of_int_literals_and_known_constants(tmp_path: Path) -> None:
    reader = read(tmp_path, "constexpr int PER = 60;\nconstexpr uint32_t PER_MINUTE = PER * 1000;\n")

    assert reader.get(reader.ints, "PER_MINUTE") == 60000


def test_a_product_with_a_factor_it_cannot_read_raises_once_used(tmp_path: Path) -> None:
    reader = read(tmp_path, "constexpr int PER_MINUTE = static_cast<int>(PER) * 1000;\n")

    with pytest.raises(ValueError, match="PER_MINUTE"):
        reader.get(reader.ints, "PER_MINUTE")
