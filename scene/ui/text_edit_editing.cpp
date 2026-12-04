/**************************************************************************/
/*  text_edit_editing.cpp                                                 */

#include "core/string/string_builder.h"
#include "scene/ui/text_edit.h"
#include "systems/display/display_system.h"

/* Scopes that group the edits of one command. */

TextEdit::EditScope::EditScope(TextEdit *in_edit) :
		edit(in_edit) {
	edit->begin_complex_operation();
	edit->begin_multicaret_edit();
}

TextEdit::EditScope::~EditScope() {
	edit->end_multicaret_edit();
	edit->end_complex_operation();
}

TextEdit::ActionScope::ActionScope(TextEdit *in_edit, EditAction in_action) :
		edit(in_edit) {
	edit->start_action(in_action);
	edit->begin_multicaret_edit();
}

TextEdit::ActionScope::~ActionScope() {
	edit->end_multicaret_edit();
	edit->end_action();
}

bool TextEdit::_is_caret_skipped(int in_target, int in_caret) const {
	if (in_target != -1) {
		return in_target != in_caret;
	}
	return multicaret_edit_ignore_caret(in_caret);
}

/* Inserting and removing text at the carets. */

void TextEdit::insert_text_at_caret(const String &in_text, int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!_is_caret_skipped(in_caret, i)) {
			_replace_selection_with_text(i, in_text);
		}
	}

	if (has_ime_text()) {
		_update_ime_text();
	}
}

void TextEdit::_replace_selection_with_text(int in_caret, const String &in_text) {
	delete_selection(in_caret);

	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);

	int end_line, end_column;
	_insert_text(line, column, in_text, &end_line, &end_column);
	_update_scrollbars();
	_offset_carets_after(line, column, end_line, end_column);
	_offset_underlines_after(line, column, end_line, end_column);

	set_caret_line(end_line, false, true, -1, in_caret);
	set_caret_column(end_column, in_caret == 0, in_caret);
}

void TextEdit::delete_selection(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!_is_caret_skipped(in_caret, i) && has_selection(i)) {
			_remove_selected_text(i);
		}
	}
}

// Leaves the caret where the selection began. Merging can drop carets, so the caret index is used as it was passed.
void TextEdit::_remove_selected_text(int in_caret) {
	const int from_line = get_selection_from_line(in_caret);
	const int from_column = get_selection_from_column(in_caret);
	const int to_line = get_selection_to_line(in_caret);
	const int to_column = get_selection_to_column(in_caret);

	_remove_text(from_line, from_column, to_line, to_column);
	// Carets that overlap this selection may stand on lines that are now gone.
	collapse_carets(from_line, from_column, to_line, to_column);
	_offset_carets_after(to_line, to_column, from_line, from_column);
	_offset_underlines_after(to_line, to_column, from_line, from_column);
	merge_overlapping_carets();

	deselect(in_caret);
	set_caret_line(from_line, false, false, -1, in_caret);
	set_caret_column(from_column, in_caret == 0, in_caret);
}

/* Typing and backspace. */

void TextEdit::_handle_unicode_input_internal(const uint32_t in_unicode, int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);
	if (!editable) {
		return;
	}

	const char32_t typed[2] = { (char32_t)in_unicode, 0 };

	ActionScope scope(this, EditAction::ACTION_TYPING);
	for (int i = 0; i < get_caret_count(); i++) {
		if (_is_caret_skipped(in_caret, i)) {
			continue;
		}
		if (overtype_mode && !has_selection(i)) {
			_erase_overtyped_character(i);
		}
		insert_text_at_caret(typed, i);
	}
}

void TextEdit::_erase_overtyped_character(int in_caret) {
	const int line = get_caret_line(in_caret);
	const int column = get_caret_column(in_caret);
	// There is nothing to overwrite behind the last character.
	if (column < get_line(line).length()) {
		_remove_text(line, column, line, column + 1);
	}
}

void TextEdit::_backspace_internal(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);
	if (!editable) {
		return;
	}

	if (has_selection(in_caret)) {
		delete_selection(in_caret);
		return;
	}

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (!_is_caret_skipped(in_caret, i)) {
			_erase_before_caret(i);
		}
	}
}

// At the start of a line, the line break goes and the line joins the one above.
void TextEdit::_erase_before_caret(int in_caret) {
	const int to_line = get_caret_line(in_caret);
	const int to_column = get_caret_column(in_caret);
	if (to_line == 0 && to_column == 0) {
		return;
	}

	const bool joins_lines = to_column == 0;
	const int from_line = joins_lines ? to_line - 1 : to_line;
	int from_column = to_column - 1;
	if (joins_lines) {
		from_column = text[from_line].length();
	} else if (!caret_mid_grapheme_enabled && backspace_deletes_composite_character_enabled) {
		from_column = get_previous_composite_character_column(to_line, to_column);
	}

	merge_gutters(from_line, to_line);

	_remove_text(from_line, from_column, to_line, to_column);
	collapse_carets(from_line, from_column, to_line, to_column);
	_offset_carets_after(to_line, to_column, from_line, from_column);
	_offset_underlines_after(to_line, to_column, from_line, from_column);

	set_caret_line(from_line, false, true, -1, in_caret);
	set_caret_column(from_column, in_caret == 0, in_caret);
}

/* Clipboard. */

// Commands on an empty selection work on whole lines: those of every caret, or of the one caret named.
Vector<Point2i> TextEdit::_get_clipboard_line_ranges(int in_caret) const {
	if (in_caret == -1) {
		return get_line_ranges_from_carets(false, true);
	}
	Vector<Point2i> ranges;
	ranges.push_back(Point2i(get_caret_line(in_caret), get_caret_line(in_caret)));
	return ranges;
}

String TextEdit::_get_text_of_line_ranges(const Vector<Point2i> &in_ranges) const {
	StringBuilder lines_text;
	for (const Point2i &range : in_ranges) {
		for (int line = range.x; line <= range.y; line++) {
			lines_text += _base_get_text(line, 0, line, text[line].length());
			lines_text += "\n";
		}
	}
	return lines_text.as_string();
}

void TextEdit::_copy_internal(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);
	if (has_selection(in_caret)) {
		DisplaySystem::get_singleton()->clipboard_set(get_selected_text(in_caret));
		cut_copy_line = "";
		return;
	}

	if (!empty_selection_clipboard_enabled) {
		return;
	}

	const String lines_text = _get_text_of_line_ranges(_get_clipboard_line_ranges(in_caret));
	DisplaySystem::get_singleton()->clipboard_set(lines_text);
	// Paste puts the text back as whole lines only when one caret copied it.
	cut_copy_line = get_caret_count() == 1 ? lines_text : String();
}

void TextEdit::_cut_internal(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);

	_copy_internal(in_caret);

	if (!editable) {
		return;
	}

	if (has_selection(in_caret)) {
		delete_selection(in_caret);
		return;
	}

	if (!empty_selection_clipboard_enabled) {
		return;
	}

	EditScope scope(this);
	// Each removal moves the lines below it up, and the ranges still to come move with them.
	int shift = 0;
	for (const Point2i &range : _get_clipboard_line_ranges(in_caret)) {
		const int first_line = range.x + shift;
		const int last_line = range.y + shift;
		// Removing the last line of the range first keeps carets that sit on it.
		remove_line_at(last_line);
		if (first_line != last_line) {
			remove_text(first_line, 0, last_line, 0);
		}
		shift -= range.y - range.x + 1;
	}
}

// A line copied or cut without a selection is pasted above the caret line, whatever the column is.
bool TextEdit::_is_whole_line_paste(const String &in_clipboard) const {
	if (get_caret_count() != 1 || has_selection(0) || cut_copy_line.is_empty()) {
		return false;
	}
	// The system can add '\r' characters to the clipboard text.
	return cut_copy_line == in_clipboard.remove_char('\r');
}

void TextEdit::_paste_internal(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);
	if (!editable) {
		return;
	}

	const String clipboard = DisplaySystem::get_singleton()->clipboard_get();
	if (clipboard.is_empty()) {
		return;
	}

	if (_is_whole_line_paste(clipboard)) {
		insert_text(clipboard, get_caret_line(), 0);
		_update_scrollbars();
		adjust_viewport_to_caret(0);
		return;
	}

	// When the clipboard has exactly one line for each caret, every caret takes its own line.
	const Vector<String> clipboard_lines = clipboard.split("\n");
	const bool line_per_caret = in_caret == -1 && get_caret_count() > 1 && clipboard_lines.size() == get_caret_count();

	EditScope scope(this);
	const Vector<int> carets_in_order = get_sorted_carets();
	for (int rank = 0; rank < carets_in_order.size(); rank++) {
		const int caret = carets_in_order[rank];
		if (in_caret != -1 && in_caret != caret) {
			continue;
		}
		if (has_selection(caret)) {
			delete_selection(caret);
		}
		insert_text_at_caret(line_per_caret ? clipboard_lines[rank] : clipboard, caret);
	}
}

void TextEdit::_paste_primary_clipboard_internal(int in_caret) {
	RETURN_IF(in_caret >= get_caret_count() || in_caret < -1);
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (!is_editable() || !display->has_feature(DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY)) {
		return;
	}

	const String pasted = display->clipboard_get_primary();

	// A middle click first puts the only caret where the pointer is.
	if (get_caret_count() == 1) {
		const Point2i pointed = get_line_column_at_pos(get_local_mouse_pos());
		deselect();
		set_caret_line(pointed.y, true, false, -1);
		set_caret_column(pointed.x);
	}

	if (!pasted.is_empty()) {
		insert_text_at_caret(pasted);
	}

	grab_focus();
}
