#!/usr/bin/env python3
"""Regenerate core/string/char_range.cpp from the Unicode Character Database.

Run it by hand when the Unicode version changes. The build never calls it.
"""
import os
import sys
from typing import Final
from urllib.request import urlopen

if __name__ == "__main__":
    sys.path.insert(1, os.path.join(os.path.dirname(__file__), "../../"))

from methods import generate_copyright_header

URL: Final[str] = "https://www.unicode.org/Public/18.0.0/ucd/DerivedCoreProperties.txt"

# Which C++ table each Unicode property fills. The table names are used by char_utils.h.
PROPERTY_TABLES: Final[dict[str, str]] = {
    "XID_Start": "xid_start",
    "XID_Continue": "xid_continue",
    "Uppercase": "uppercase_letter",
    "Lowercase": "lowercase_letter",
    "Alphabetic": "unicode_letter",
}

RANGES_PER_LINE: Final[int] = 4

Range = tuple[int, int]


def join_touching(ranges: list[Range]) -> list[Range]:
    """Join ranges that follow each other without a gap, so lookups search fewer rows."""
    if len(ranges) < 2:
        return list(ranges)

    joined: list[Range] = []
    run_start, run_end = ranges[0]
    for start, end in ranges[1:]:
        if run_end + 1 != start:
            joined.append((run_start, run_end))
            run_start = start
        run_end = end
    joined.append((run_start, run_end))
    return joined


def read_tables(lines: list[str]) -> dict[str, list[Range]]:
    """Collect the ranges of every property in PROPERTY_TABLES from DerivedCoreProperties.txt."""
    tables: dict[str, list[Range]] = {name: [] for name in PROPERTY_TABLES.values()}

    for line in lines:
        if line.startswith("#") or not line.strip():
            continue

        code_points, property_field = line.split(";")[:2]
        property_name = property_field.split("#")[0].strip()
        table = PROPERTY_TABLES.get(property_name)
        if table is None:
            continue

        first, _, last = code_points.strip().partition("..")
        tables[table].append((int(first, 16), int(last or first, 16)))

    # Underscore is not in XID_Start, but identifiers may start with it.
    tables["xid_start"].append((0x5F, 0x5F))
    tables["xid_start"].sort(key=lambda r: r[0])

    return {name: join_touching(ranges) for name, ranges in tables.items()}


def render_table(name: str, ranges: list[Range]) -> str:
    cells = [f"{{ 0x{start:x}, 0x{end:x} }}," for start, end in ranges]
    rows = [
        "\t" + " ".join(cells[i : i + RANGES_PER_LINE]) for i in range(0, len(cells), RANGES_PER_LINE)
    ]
    body = "\n".join(rows)
    return f"\nconst int {name}_size = {len(ranges)};\nconst CharRange {name}[{name}_size] = {{\n{body}\n}};\n"


def render_source(tables: dict[str, list[Range]]) -> str:
    source = generate_copyright_header("char_range.cpp")
    source += f"""
// This file was generated using the `dist/scripts/char_range_fetch.py` script.

#include "core/string/char_utils.h"

// Unicode Derived Core Properties
// Source: {URL}

// The rows are packed four to a line, which clang-format would split into one row per line.
// clang-format off
"""
    for name in PROPERTY_TABLES.values():
        source += render_table(name, tables[name])
    return source + "// clang-format on\n"


def main() -> None:
    lines = [line.decode("utf-8") for line in urlopen(URL)]
    path = os.path.join(os.path.dirname(__file__), "../../core/string/char_range.cpp")
    with open(path, "w", newline="\n") as f:
        f.write(render_source(read_tables(lines)))

    print("`char_range.cpp` generated successfully.")


if __name__ == "__main__":
    main()
