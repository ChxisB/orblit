#!/usr/bin/env python3
"""Regenerate editor/import/unicode_ranges.inc from the Unicode block list.

Run it by hand when the Unicode version changes. The build never calls it.
"""
import os
import sys
from typing import Final
from urllib.request import urlopen

if __name__ == "__main__":
    sys.path.insert(1, os.path.join(os.path.dirname(__file__), "../../"))

from methods import generate_copyright_header

URL: Final[str] = "https://www.unicode.org/Public/18.0.0/ucd/Blocks.txt"

ROWS_PER_LINE: Final[int] = 2

# Blocks that hold no characters a font could cover on its own.
SKIPPED_BLOCKS: Final[frozenset[str]] = frozenset(
    {
        "High Surrogates",
        "High Private Use Surrogates",
        "Low Surrogates",
        "Variation Selectors",
        "Specials",
        "Egyptian Hieroglyph Format Controls",
        "Tags",
        "Variation Selectors Supplement",
    }
)

Block = tuple[str, str, str]


def read_blocks(lines: list[str]) -> list[Block]:
    """Return (first, last, name) for every block of Blocks.txt that is not in SKIPPED_BLOCKS."""
    blocks: list[Block] = []

    for line in lines:
        if line.startswith("#") or not line.strip():
            continue

        code_points, name = (field.strip() for field in line.split(";")[:2])
        if name in SKIPPED_BLOCKS:
            continue

        first, last = code_points.split("..")
        blocks.append((f"0x{first}", f"0x{last}", name))

    return blocks


def render_table(blocks: list[Block]) -> str:
    cells = [f'{{ {first}, {last}, U"{name}" }},' for first, last, name in blocks]
    cells.append("{ 0x10FFFF, 0x10FFFF, String() }")
    rows = ["\t" + " ".join(cells[i : i + ROWS_PER_LINE]) for i in range(0, len(cells), ROWS_PER_LINE)]
    return "static UniRange unicode_ranges[] = {\n" + "\n".join(rows) + "\n};\n"


def render_source(blocks: list[Block]) -> str:
    source = generate_copyright_header("unicode_ranges.inc")
    source += f"""
// This file was generated using the `dist/scripts/unicode_ranges_fetch.py` script.

#ifndef UNICODE_RANGES_INC
#define UNICODE_RANGES_INC

// Unicode Character Blocks
// Source: {URL}

struct UniRange {{
\tint32_t start;
\tint32_t end;
\tString name;
}};

// The rows are packed two to a line, which clang-format would split into one row per line.
// clang-format off
"""
    source += render_table(blocks)
    return source + "// clang-format on\n\n#endif // UNICODE_RANGES_INC\n"


def main() -> None:
    lines = [line.decode("utf-8") for line in urlopen(URL)]
    path = os.path.join(os.path.dirname(__file__), "../../editor/import/unicode_ranges.inc")
    with open(path, "w", newline="\n") as f:
        f.write(render_source(read_blocks(lines)))

    print("`unicode_ranges.inc` generated successfully.")


if __name__ == "__main__":
    main()
