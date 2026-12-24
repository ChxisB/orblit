/**************************************************************************/
/*  font_style_names.h                                                    */

#pragma once

#include "core/string/ustring.h"

// Reads a face's weight, width and slant out of its style name, such as "Bold
// Italic". Both text systems use these, so a face reads the same in either.

struct FontStyleWord {
	const char *word;
	int value;
};

// The first word found wins, so the order is part of the result. "light" comes
// before "semilight", and "condensed" before "semicondensed", which therefore
// never match. Reordering the words changes what existing fonts report.
inline constexpr FontStyleWord FONT_WEIGHT_WORDS[] = {
	{ "thin", 100 },
	{ "hairline", 100 },
	{ "extralight", 200 },
	{ "ultralight", 200 },
	{ "light", 300 },
	{ "semilight", 350 },
	{ "regular", 400 },
	{ "medium", 500 },
	{ "semibold", 600 },
	{ "demibold", 600 },
	{ "bold", 700 },
	{ "extrabold", 800 },
	{ "ultrabold", 800 },
	{ "black", 900 },
	{ "heavy", 900 },
	{ "extrablack", 950 },
	{ "ultrablack", 950 },
};

// Percent of the normal width.
inline constexpr FontStyleWord FONT_STRETCH_WORDS[] = {
	{ "ultracondensed", 50 },
	{ "extracondensed", 63 },
	{ "condensed", 75 },
	{ "semicondensed", 87 },
	{ "semiexpanded", 113 },
	{ "expanded", 125 },
	{ "extraexpanded", 150 },
	{ "ultraexpanded", 200 },
};

template <int N>
[[nodiscard]] inline int find_font_style_value(const String &in_style, const FontStyleWord (&in_words)[N], int in_fallback) {
	// "Semi Bold" and "Semi-Bold" read as "semibold".
	const String joined = in_style.remove_chars(" -");
	for (const FontStyleWord &entry : in_words) {
		if (joined.contains(entry.word)) {
			return entry.value;
		}
	}
	return in_fallback;
}

// Takes a lower case style name, like the two tables above.
[[nodiscard]] inline int font_weight_from_style_name(const String &in_style) {
	return find_font_style_value(in_style, FONT_WEIGHT_WORDS, 400);
}

[[nodiscard]] inline int font_stretch_from_style_name(const String &in_style) {
	return find_font_style_value(in_style, FONT_STRETCH_WORDS, 100);
}

[[nodiscard]] inline bool is_italic_style_name(const String &in_style) {
	return in_style.contains("italic") || in_style.contains("oblique");
}
