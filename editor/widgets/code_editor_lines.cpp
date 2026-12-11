/**************************************************************************/
/*  code_editor_lines.cpp                                                 */

#include "editor/widgets/code_editor.h"

using CodeEditorRules::CaseChange;
using CodeEditorRules::CommentScan;
using CodeEditorRules::IndentScan;

void CodeTextEditor::trim_trailing_whitespace() {
	const int line_count = text_editor->get_line_count();
	bool edit_started = false;
	for (int i = 0; i < line_count; i++) {
		const String line = text_editor->get_line(i);
		const int blank_start = CodeEditorRules::get_trailing_blank_start(line);
		if (blank_start < 0) {
			continue;
		}
		// One undo step for all the lines.
		if (!edit_started) {
			text_editor->begin_complex_operation();
			edit_started = true;
		}
		text_editor->remove_text(i, blank_start, i, line.length());
	}

	if (edit_started) {
		text_editor->merge_overlapping_carets();
		text_editor->end_complex_operation();
	}
}

void CodeTextEditor::trim_final_newlines() {
	const int last_line = text_editor->get_line_count() - 1;
	const CodeEdit *edit = text_editor;
	const int tail_start = CodeEditorRules::get_empty_tail_start(last_line, [edit](int in_line) { return edit->get_line(in_line).is_empty(); });
	if (tail_start >= last_line) {
		return;
	}

	text_editor->begin_complex_operation();
	text_editor->remove_text(tail_start, 0, last_line, 0);
	text_editor->merge_overlapping_carets();
	text_editor->end_complex_operation();
	text_editor->queue_redraw();
}

void CodeTextEditor::insert_final_newline() {
	const int last_line = text_editor->get_line_count() - 1;
	const String line = text_editor->get_line(last_line);
	if (CodeEditorRules::needs_final_newline(line)) {
		text_editor->insert_text("\n", last_line, line.length(), false);
	}
}

// Changes the case of the selection of one caret, line by line.
static void change_selection_case(CodeEdit *in_edit, int in_caret, CaseChange in_change) {
	const int first_line = in_edit->get_selection_from_line(in_caret);
	const int last_line = in_edit->get_selection_to_line(in_caret);
	const int first_column = in_edit->get_selection_from_column(in_caret);
	const int last_column = in_edit->get_selection_to_column(in_caret);

	for (int line = first_line; line <= last_line; line++) {
		const String text = in_edit->get_line(line);
		const int from = line == first_line ? first_column : 0;
		const int to = line == last_line ? last_column : text.length();
		in_edit->set_line(line, CodeEditorRules::change_case_in_range(text, from, to, in_change));
	}
}

void CodeTextEditor::convert_case(CaseStyle in_case) {
	if (!text_editor->has_selection()) {
		return;
	}
	// The order of the enum is the order of this list.
	static constexpr CaseChange CASE_CHANGES[] = { CaseChange::UPPER, CaseChange::LOWER, CaseChange::CAPITALIZE };

	text_editor->begin_complex_operation();
	text_editor->begin_multicaret_edit();
	for (int caret = 0; caret < text_editor->get_caret_count(); caret++) {
		const bool skipped = text_editor->multicaret_edit_ignore_caret(caret) || !text_editor->has_selection(caret);
		if (!skipped) {
			change_selection_case(text_editor, caret, CASE_CHANGES[in_case]);
		}
	}
	text_editor->end_multicaret_edit();
	text_editor->end_complex_operation();
}

void CodeTextEditor::set_indent_using_spaces(bool in_use_spaces) {
	text_editor->set_indent_using_spaces(in_use_spaces);
	indentation_txt->set_text(in_use_spaces ? TTR("Spaces", "Indentation") : TTR("Tabs", "Indentation"));
}

static bool is_blank_line(const CodeEdit *in_edit, int in_line) {
	return in_edit->get_line(in_line).strip_edges().is_empty();
}

// True when the text of the line starts with the delimiter, as part of a comment.
static bool starts_with_comment(const CodeEdit *in_edit, int in_line, const String &in_delimiter) {
	// The delimiter itself is not "in comment", so the character after it is checked.
	const int column = in_edit->get_first_non_whitespace_column(in_line) + in_delimiter.length();
	const int delimiter_index = in_edit->is_in_comment(in_line, column);
	// The start key is "##" and not "#" when a line has more than one comment delimiter.
	return delimiter_index != -1 && in_edit->get_delimiter_start_key(delimiter_index).begins_with(in_delimiter);
}

static void remove_comment(CodeEdit *in_edit, int in_line, const String &in_delimiter) {
	const int column = in_edit->get_line(in_line).find(in_delimiter);
	if (column != -1) {
		in_edit->remove_text(in_line, column, in_line, column + in_delimiter.length());
	}
}

static void toggle_comment_on_lines(CodeEdit *in_edit, Point2i in_lines, bool in_in_selection, const String &in_delimiter) {
	const int first = in_lines.x;
	int last = in_lines.y;
	// The fold of a folded last line goes with it.
	if (in_edit->is_line_folded(last)) {
		last += in_edit->get_next_visible_line_offset_from(last + 1, 1) - 1;
	}

	CommentScan scan;
	for (int line = first; line <= last && !scan.is_settled(); line++) {
		const bool blank = is_blank_line(in_edit, line);
		scan.add_line(blank, !blank && starts_with_comment(in_edit, line, in_delimiter));
	}
	const bool commented = scan.is_commented();

	CodeEditorRules::CommentColumnInput column_input;
	column_input.multiline_selection = first != last && in_in_selection;
	if (!commented && column_input.multiline_selection) {
		IndentScan indent;
		for (int line = first; line <= last; line++) {
			indent.add_line(is_blank_line(in_edit, line), in_edit->get_first_non_whitespace_column(line));
		}
		column_input.smallest_indent = indent.get_smallest();
	}

	for (int line = first; line <= last; line++) {
		if (scan.is_all_empty()) {
			in_edit->insert_text(in_delimiter, line, 0);
		} else if (commented) {
			remove_comment(in_edit, line, in_delimiter);
		} else {
			column_input.line_length = in_edit->get_line(line).length();
			column_input.first_text_column = in_edit->get_first_non_whitespace_column(line);
			in_edit->insert_text(in_delimiter, line, CodeEditorRules::get_comment_column(column_input));
		}
	}
}

void CodeTextEditor::toggle_inline_comment(const String &delimiter) {
	text_editor->begin_complex_operation();
	text_editor->begin_multicaret_edit();

	const Vector<Point2i> line_ranges = text_editor->get_line_ranges_from_carets();
	const Vector<Point2i> selection_ranges = text_editor->get_line_ranges_from_carets(true);
	for (const Point2i &range : line_ranges) {
		toggle_comment_on_lines(text_editor, range, selection_ranges.has(range), delimiter);
	}

	text_editor->end_multicaret_edit();
	text_editor->end_complex_operation();
}

static bool has_bookmark_between(const CodeEdit *in_edit, int in_first, int in_last) {
	for (int line = in_first; line <= in_last; line++) {
		if (in_edit->is_line_bookmarked(line)) {
			return true;
		}
	}
	return false;
}

void CodeTextEditor::toggle_bookmark() {
	int previous_last = -1;
	for (const int &caret : text_editor->get_sorted_carets()) {
		// Two carets on one line must not toggle it twice.
		const int selection_first = text_editor->get_selection_from_line(caret);
		const int first = selection_first == previous_last ? selection_first + 1 : selection_first;
		const int last = text_editor->get_selection_to_line(caret);
		if (last < first) {
			continue;
		}

		if (has_bookmark_between(text_editor, first, last)) {
			for (int line = first; line <= last; line++) {
				text_editor->set_line_as_bookmarked(line, false);
			}
		} else if (text_editor->get_caret_line(caret) != previous_last) {
			text_editor->set_line_as_bookmarked(text_editor->get_caret_line(caret), true);
		}
		previous_last = last;
	}
}

void CodeTextEditor::goto_next_bookmark() {
	const int line = CodeEditorRules::get_next_bookmark_line(text_editor->get_bookmarked_lines(), text_editor->get_caret_line());
	if (line >= 0) {
		goto_line_centered(line);
	}
}

void CodeTextEditor::goto_prev_bookmark() {
	const int line = CodeEditorRules::get_previous_bookmark_line(text_editor->get_bookmarked_lines(), text_editor->get_caret_line());
	if (line >= 0) {
		goto_line_centered(line);
	}
}

void CodeTextEditor::remove_all_bookmarks() {
	text_editor->clear_bookmarked_lines();
}
