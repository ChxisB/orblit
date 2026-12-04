/**************************************************************************/
/*  text_edit_selection_modes.cpp                                         */

#include "core/input/input.h"
#include "scene/ui/text_edit.h"
#include "systems/display/display_system.h"

/* Selecting with the pointer. */

void TextEdit::_selection_mode_update() {
	switch (get_selection_mode()) {
		case SelectionMode::SELECTION_MODE_POINTER:
			_update_selection_mode_pointer();
			break;
		case SelectionMode::SELECTION_MODE_WORD:
			_update_selection_mode_word();
			break;
		case SelectionMode::SELECTION_MODE_LINE:
			_update_selection_mode_line();
			break;
		default:
			break;
	}
}

// The timer keeps the selection following the pointer while the view scrolls under a mouse that does not move.
void TextEdit::_click_selection_held() {
	const SelectionMode mode = get_selection_mode();
	const bool mode_follows_pointer = mode == SelectionMode::SELECTION_MODE_POINTER || mode == SelectionMode::SELECTION_MODE_WORD || mode == SelectionMode::SELECTION_MODE_LINE;
	if (!mode_follows_pointer || !Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
		click_select_held->stop();
		return;
	}
	_selection_mode_update();
}

// A double click or a line click selects a range first. Dragging then moves only the far end of the
// selection, and this range tells which of its ends stays where it is.
void TextEdit::_set_anchor_range(int in_caret, int in_begin_column, int in_end_column) {
	carets[in_caret].selection.word_begin_column = in_begin_column;
	carets[in_caret].selection.word_end_column = in_end_column;
}

bool TextEdit::_is_pointer_after_anchor(int in_caret, int in_line, int in_column) const {
	const int origin_line = get_selection_origin_line(in_caret);
	return in_line > origin_line || (in_line == origin_line && in_column >= carets[in_caret].selection.word_begin_column);
}

// The selection grows away from the anchor, so its fixed end is the begin of the anchor range when the
// pointer is after it and the end of the range when the pointer is before it.
int TextEdit::_get_fixed_anchor_column(int in_caret, int in_line, int in_column) const {
	const Selection &anchor = carets[in_caret].selection;
	return _is_pointer_after_anchor(in_caret, in_line, in_column) ? anchor.word_begin_column : anchor.word_end_column;
}

// At the first click the word under the pointer is taken even when the pointer is on its edge. While dragging, the
// pointer must be inside the word. Between two words the result is an empty range at the pointer.
Vector2i TextEdit::_get_pointed_word(int in_line, int in_column, bool in_initial) const {
	const int pointer_column = CLAMP(in_column, 0, text[in_line].length());
	const PackedInt32Array breaks = TS->shaped_text_get_word_breaks(text.get_line_data(in_line)->get_rid());
	for (int i = 0; i < breaks.size(); i += 2) {
		const bool inside = in_initial ? breaks[i] <= pointer_column && pointer_column <= breaks[i + 1] : breaks[i] < pointer_column && pointer_column < breaks[i + 1];
		if (inside) {
			return Vector2i(breaks[i], breaks[i + 1]);
		}
	}
	return Vector2i(pointer_column, pointer_column);
}

void TextEdit::_copy_selection_to_primary_clipboard() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	if (display->has_feature(DisplaySystemEnums::FEATURE_CLIPBOARD_PRIMARY)) {
		display->clipboard_set_primary(get_selected_text());
	}
}

void TextEdit::_update_selection_mode_pointer(bool in_initial) {
	const Point2i pointed = get_line_column_at_pos(get_local_mouse_pos());
	const int caret = get_caret_count() - 1;

	if (in_initial && !has_selection(caret)) {
		set_selection_origin_line(pointed.y, true, -1, caret);
		set_selection_origin_column(pointed.x, caret);
		// A switch to another mode later on starts from this column.
		_set_anchor_range(caret, pointed.x, pointed.x);
	} else {
		select(get_selection_origin_line(caret), _get_fixed_anchor_column(caret, pointed.y, pointed.x), pointed.y, pointed.x, caret);
	}
	adjust_viewport_to_caret(caret);

	// A click without a move selects nothing, so it is no drag.
	if (has_selection(caret)) {
		dragging_selection = true;
	}

	click_select_held->start();
	merge_overlapping_carets();
}

void TextEdit::_update_selection_mode_word(bool in_initial) {
	dragging_selection = true;

	const Point2i pointed = get_line_column_at_pos(get_local_mouse_pos());
	const int caret = get_caret_count() - 1;
	const Vector2i word = _get_pointed_word(pointed.y, pointed.x, in_initial);

	if (in_initial && !has_selection(caret)) {
		select(pointed.y, word.x, pointed.y, word.y, caret);
		_set_anchor_range(caret, word.x, word.y);
	} else {
		const Selection &anchor = carets[caret].selection;
		const int origin_line = get_selection_origin_line(caret);
		// The selection stays as it is while the pointer rests on the start of a word that was selected.
		const bool on_anchor_start = pointed.y == origin_line && pointed.x == anchor.word_begin_column && anchor.word_begin_column != anchor.word_end_column;
		if (!on_anchor_start) {
			const int caret_column = _is_pointer_after_anchor(caret, pointed.y, pointed.x) ? word.y : word.x;
			select(origin_line, _get_fixed_anchor_column(caret, pointed.y, pointed.x), pointed.y, caret_column, caret);
		}
	}
	adjust_viewport_to_caret(caret);

	_copy_selection_to_primary_clipboard();
	click_select_held->start();
	merge_overlapping_carets();
}

void TextEdit::_update_selection_mode_line(bool in_initial) {
	dragging_selection = true;

	const int line = get_line_column_at_pos(get_local_mouse_pos()).y;
	const int caret = get_caret_count() - 1;

	const int origin_line = in_initial && !has_selection(caret) ? line : get_selection_origin_line(caret);
	// Whole lines are selected: from the start of the origin line down, or from its end up.
	const bool dragging_down = line >= origin_line;
	const int end_line = dragging_down ? line + 1 : line;
	const int end_column = end_line < text.size() ? 0 : get_line(text.size() - 1).length();

	select(origin_line, dragging_down ? 0 : get_line(origin_line).length(), end_line, end_column, caret);
	adjust_viewport_to_caret(caret);

	if (in_initial) {
		_set_anchor_range(caret, 0, get_line(origin_line).length());
	}

	_copy_selection_to_primary_clipboard();
	click_select_held->start();
	merge_overlapping_carets();
}
