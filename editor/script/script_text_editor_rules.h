/**************************************************************************/
/*  script_text_editor_rules.h                                            */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/math/math_funcs.h"
#include "core/string/ustring.h"

// Rules of the script text editor that need no widget. The editor feeds them plain values and
// applies what they return, so each rule can be tested alone.
namespace ScriptTextRules {

// A delimiter of a language is written "open" or "open close". An empty close means the
// delimiter ends with the line.
struct Delimiter {
	String open;
	String close;
};

Delimiter split_delimiter(const String &in_text);

// The language lists a function as "name:line", with the line counted from one.
String function_name(const String &in_entry);
int function_line(const String &in_entry);

// Drops the names of the inner classes in front of a function. The inner class may sit in another
// inner class, so the cut is made at the last dot.
String unqualified_name(const String &in_name);

// A range of a warning or an error, in positions of the text counted from zero.
struct Span {
	int start_line = 0;
	int start_column = 0;
	int end_line = 0;
	int end_column = 0;
};

// The language counts from one and may name lines past the end. Such a range stops at the end of
// the last line that exists, and in_line_length says how long a line is.
template <typename LineLength>
Span clamp_span(int in_start_line, int in_start_column, int in_end_line, int in_end_column, int in_line_count, LineLength in_line_length) {
	Span span;
	span.start_line = CLAMP(in_start_line - 1, 0, in_line_count - 1);
	span.start_column = in_start_column - 1;
	span.end_line = CLAMP(in_end_line - 1, 0, in_line_count - 1);
	span.end_column = in_end_column - 1;
	if (in_end_line - 1 >= in_line_count - 1) {
		span.end_column = in_line_length(span.end_line);
	}
	return span;
}

// Both ends of the range count as inside. The lines and columns are counted the same way in the
// position and in the range.
bool span_contains(int in_line, int in_column, const Span &in_span);

// A line the language proved type safe gets the safe number color. The stretch carries on over the
// comments and blank lines that follow it, which in_is_filler tells apart.
template <typename IsFiller>
Vector<bool> safe_number_lines(int in_line_count, const HashSet<int> &in_safe_lines, IsFiller in_is_filler) {
	Vector<bool> flags;
	bool after_safe = false;
	for (int line = 0; line < in_line_count; line++) {
		if (in_safe_lines.has(line + 1)) {
			after_safe = true;
			flags.push_back(true);
		} else if (after_safe && in_is_filler(line)) {
			flags.push_back(true);
		} else {
			after_safe = false;
			flags.push_back(false);
		}
	}
	return flags;
}

// Ignoring a warning from the panel adds its code to the @warning_ignore on the line above, or puts
// a new annotation line in.
bool has_ignore_annotation(const String &in_previous_line);

struct IgnoreEdit {
	String text;
	int column = 0;
};

IgnoreEdit extend_ignore_annotation(const String &in_previous_line, const String &in_code, const String &in_quote);

struct IndentStyle {
	int level = 0;
	int size = 4;
	bool spaces = true;
};

String new_ignore_line(const String &in_code, const String &in_quote, const IndentStyle &in_indent);

} // namespace ScriptTextRules
