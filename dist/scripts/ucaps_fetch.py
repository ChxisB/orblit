#!/usr/bin/env python3
"""Regenerate core/string/ucaps.h from the Unicode Character Database.

Run it by hand when the Unicode version changes. The build never calls it.
"""
import os
import sys
from typing import Final
from urllib.request import urlopen

if __name__ == "__main__":
    sys.path.insert(1, os.path.join(os.path.dirname(__file__), "../../"))

from methods import generate_copyright_header

URL: Final[str] = "https://www.unicode.org/Public/18.0.0/ucd/UnicodeData.txt"

ROWS_PER_LINE: Final[int] = 4

# UnicodeData.txt columns that hold the simple uppercase and lowercase mappings.
UPPERCASE_COLUMN: Final[int] = 12
LOWERCASE_COLUMN: Final[int] = 13

Row = tuple[str, str]

# The lookup code is C++ text that does not change between Unicode versions.
LOOKUP_CODE: Final[str] = """\
// Returns the mapped code point, or in_char when the table has no row for it.
template <int N>
inline int find_case_mapping(const int (&in_rows)[N][2], int in_char) {
	int first = 0;
	int last = N - 1;
	while (first <= last) {
		const int middle = first + (last - first) / 2;
		const int code_point = in_rows[middle][0];
		if (in_char == code_point) {
			return in_rows[middle][1];
		}
		if (in_char < code_point) {
			last = middle - 1;
		} else {
			first = middle + 1;
		}
	}
	return in_char;
}

// ASCII is by far the most common input and has a closed form, so it skips the search.
inline int unicode_to_upper_case(int in_char) {
	if (in_char < 0x80) {
		return (in_char >= 'a' && in_char <= 'z') ? in_char - ('a' - 'A') : in_char;
	}
	return find_case_mapping(upper_case_rows, in_char);
}

inline int unicode_to_lower_case(int in_char) {
	if (in_char < 0x80) {
		return (in_char >= 'A' && in_char <= 'Z') ? in_char + ('a' - 'A') : in_char;
	}
	return find_case_mapping(lower_case_rows, in_char);
}
"""


def read_case_rows(lines: list[str]) -> tuple[list[Row], list[Row]]:
    """Return the (upper, lower) mapping rows in file order, which is code point order."""
    upper_rows: list[Row] = []
    lower_rows: list[Row] = []

    for line in lines:
        columns = line.split(";")
        code_point = f"0x{columns[0].strip()}"
        upper = columns[UPPERCASE_COLUMN].strip()
        lower = columns[LOWERCASE_COLUMN].strip()
        if upper:
            upper_rows.append((code_point, f"0x{upper}"))
        if lower:
            lower_rows.append((code_point, f"0x{lower}"))

    return upper_rows, lower_rows


def render_table(name: str, rows: list[Row]) -> str:
    cells = [f"{{ {code_point}, {mapped} }}," for code_point, mapped in rows]
    lines = ["\t" + " ".join(cells[i : i + ROWS_PER_LINE]) for i in range(0, len(cells), ROWS_PER_LINE)]
    return f"static constexpr int {name}[][2] = {{\n" + "\n".join(lines) + "\n};\n"


def render_source(upper_rows: list[Row], lower_rows: list[Row]) -> str:
    source = generate_copyright_header("ucaps.h")
    source += """
#pragma once

// This file was generated using the `dist/scripts/ucaps_fetch.py` script.

// Simple case mappings from UnicodeData.txt. Every row is { code point, mapped code point }.
// Rows are sorted by code point so that a lookup can binary search.

// The rows are packed four to a line, which clang-format would split into one row per line.
// clang-format off
"""
    source += render_table("upper_case_rows", upper_rows) + "\n"
    source += render_table("lower_case_rows", lower_rows)
    return source + "// clang-format on\n\n" + LOOKUP_CODE


def main() -> None:
    lines = [line.decode("utf-8") for line in urlopen(URL)]
    path = os.path.join(os.path.dirname(__file__), "../../core/string/ucaps.h")
    with open(path, "w", newline="\n") as f:
        f.write(render_source(*read_case_rows(lines)))

    print("`ucaps.h` generated successfully.")


if __name__ == "__main__":
    main()
