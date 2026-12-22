/**************************************************************************/
/*  script_text_editor_rules.cpp                                          */

#include "script_text_editor_rules.h"

namespace ScriptTextRules {

Delimiter split_delimiter(const String &in_text) {
	Delimiter delimiter;
	delimiter.open = in_text.get_slicec(' ', 0);
	if (in_text.get_slice_count(" ") > 1) {
		delimiter.close = in_text.get_slicec(' ', 1);
	}
	return delimiter;
}

String function_name(const String &in_entry) {
	return in_entry.get_slicec(':', 0);
}

int function_line(const String &in_entry) {
	return in_entry.get_slicec(':', 1).to_int() - 1;
}

String unqualified_name(const String &in_name) {
	const int last_dot = in_name.rfind_char('.');
	return last_dot == -1 ? in_name : in_name.substr(last_dot + 1);
}

bool span_contains(int in_line, int in_column, const Span &in_span) {
	const bool after_start = in_line > in_span.start_line || (in_line == in_span.start_line && in_column >= in_span.start_column);
	const bool before_end = in_line < in_span.end_line || (in_line == in_span.end_line && in_column <= in_span.end_column);
	return after_start && before_end;
}

bool has_ignore_annotation(const String &in_previous_line) {
	return in_previous_line.contains("@warning_ignore");
}

IgnoreEdit extend_ignore_annotation(const String &in_previous_line, const String &in_code, const String &in_quote) {
	IgnoreEdit edit;
	edit.column = in_previous_line.find_char(')');
	edit.text = ", " + in_code.quote(in_quote);
	return edit;
}

String new_ignore_line(const String &in_code, const String &in_quote, const IndentStyle &in_indent) {
	const int steps = in_indent.level / in_indent.size;
	const String indent = in_indent.spaces ? String(" ").repeat(in_indent.size * steps) : String("\t").repeat(steps);
	return indent + "@warning_ignore(" + in_code.quote(in_quote) + ")";
}

} // namespace ScriptTextRules
