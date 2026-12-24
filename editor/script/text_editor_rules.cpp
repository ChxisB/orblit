/**************************************************************************/
/*  text_editor_rules.cpp                                                 */

#include "text_editor_rules.h"

#include "scene/ui/code_edit.h"

namespace {

bool has_breakpoint_between(const CodeEdit *in_text, int in_from, int in_to) {
	for (int line = in_from; line <= in_to; line++) {
		if (in_text->is_line_breakpointed(line)) {
			return true;
		}
	}
	return false;
}

void clear_breakpoints_between(CodeEdit *io_text, int in_from, int in_to) {
	for (int line = in_from; line <= in_to; line++) {
		io_text->set_line_as_breakpoint(line, false);
	}
}

} // namespace

namespace TextEditorRules {

String menu_line_preview(const String &in_line) {
	constexpr int MAX_LENGTH = 50;
	return in_line.replace("\t", "  ").strip_edges().left(MAX_LENGTH);
}

bool range_holds(const TextRange &in_range, int in_line, int in_column) {
	if (in_line < in_range.from_line || in_line > in_range.to_line) {
		return false;
	}
	const bool before_start = in_line == in_range.from_line && in_column < in_range.from_column;
	const bool past_end = in_line == in_range.to_line && in_column > in_range.to_column;
	return !before_start && !past_end;
}

int breakpoint_after(const Vector<int32_t> &in_lines, int in_line) {
	for (const int32_t breakpoint : in_lines) {
		if (breakpoint > in_line) {
			return breakpoint;
		}
	}
	return in_lines[0];
}

int breakpoint_before(const Vector<int32_t> &in_lines, int in_line) {
	for (int i = in_lines.size() - 1; i >= 0; i--) {
		if (in_lines[i] < in_line) {
			return in_lines[i];
		}
	}
	return in_lines[in_lines.size() - 1];
}

void toggle_breakpoints_at_carets(CodeEdit *io_text) {
	int handled_to = -1;
	for (const int caret : io_text->get_sorted_carets()) {
		int from = io_text->get_selection_from_line(caret);
		// A line that two carets share belongs to the first one.
		from += from == handled_to ? 1 : 0;
		const int to = io_text->get_selection_to_line(caret);
		if (to < from) {
			continue;
		}

		if (has_breakpoint_between(io_text, from, to)) {
			clear_breakpoints_between(io_text, from, to);
		} else if (io_text->get_caret_line(caret) != handled_to) {
			io_text->set_line_as_breakpoint(io_text->get_caret_line(caret), true);
		}
		handled_to = to;
	}
}

} // namespace TextEditorRules
