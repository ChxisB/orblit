/**************************************************************************/
/*  line_edit_editing.cpp                                                 */

#include "core/object/callable_mp.h"
#include "scene/ui/line_edit.h"
#include "systems/display/display_system.h"
#include "systems/text/text_system.h"

/* Moving the caret. */

void LineEdit::_swap_current_input_direction() {
	input_direction = input_direction == TEXT_DIRECTION_LTR ? TEXT_DIRECTION_RTL : TEXT_DIRECTION_LTR;
	set_caret_column(get_caret_column());
}

// Word breaks come in pairs of a word start and a word end.
int LineEdit::_get_previous_word_start(int in_column) const {
	const PackedInt32Array words = TS->shaped_text_get_word_breaks(text_rid);
	if (words.is_empty() || in_column <= words[0]) {
		return 0;
	}
	for (int i = words.size() - 2; i >= 0; i -= 2) {
		if (words[i] < in_column) {
			return words[i];
		}
	}
	return in_column;
}

int LineEdit::_get_next_word_end(int in_column) const {
	const PackedInt32Array words = TS->shaped_text_get_word_breaks(text_rid);
	if (words.is_empty() || in_column >= words[words.size() - 1]) {
		return text.length();
	}
	for (int i = 1; i < words.size(); i += 2) {
		if (words[i] > in_column) {
			return words[i];
		}
	}
	return in_column;
}

void LineEdit::_move_caret_to(int in_column, bool in_select) {
	const int previous_column = caret_column;
	shift_selection_check_pre(in_select);
	set_caret_column(in_column);
	shift_selection_check_post(in_select);
	_play_caret_moved_sound(caret_column != previous_column);
}

void LineEdit::_move_caret_left(bool in_select, bool in_move_by_word) {
	if (selection.enabled && !in_select) {
		set_caret_column(selection.begin);
		deselect();
		return;
	}

	if (in_move_by_word) {
		_move_caret_to(_get_previous_word_start(caret_column), in_select);
	} else if (caret_mid_grapheme_enabled) {
		_move_caret_to(caret_column - 1, in_select);
	} else {
		_move_caret_to(TS->shaped_text_prev_character_pos(text_rid, caret_column), in_select);
	}
	_reset_caret_blink_timer();
}

void LineEdit::_move_caret_right(bool in_select, bool in_move_by_word) {
	if (selection.enabled && !in_select) {
		set_caret_column(selection.end);
		deselect();
		return;
	}

	if (in_move_by_word) {
		_move_caret_to(_get_next_word_end(caret_column), in_select);
	} else if (caret_mid_grapheme_enabled) {
		_move_caret_to(caret_column + 1, in_select);
	} else {
		_move_caret_to(TS->shaped_text_next_character_pos(text_rid, caret_column), in_select);
	}
	_reset_caret_blink_timer();
}

void LineEdit::_move_caret_start(bool in_select) {
	_move_caret_to(0, in_select);
}

void LineEdit::_move_caret_end(bool in_select) {
	_move_caret_to(text.length(), in_select);
}

void LineEdit::_play_caret_moved_sound(bool in_valid) {
	if (in_valid) {
		play_theme_sound(theme_cache.caret_moved_sound);
	} else if (!last_key_is_echo) {
		// A held key repeats while the caret is stuck, and the rejected sound would play for each repeat.
		play_theme_sound(theme_cache.caret_move_rejected_sound);
	}
}

/* Selecting. */

void LineEdit::shift_selection_check_pre(bool in_shift) {
	if (!selection.enabled && in_shift) {
		selection.start_column = caret_column;
	}
	if (!in_shift) {
		deselect();
	}
}

void LineEdit::shift_selection_check_post(bool in_shift) {
	if (in_shift) {
		selection_fill_at_caret();
	}
}

void LineEdit::selection_fill_at_caret() {
	if (!selecting_enabled) {
		return;
	}

	selection.begin = MIN(caret_column, selection.start_column);
	selection.end = MAX(caret_column, selection.start_column);
	selection.enabled = selection.begin != selection.end;
	queue_accessibility_update();
}

void LineEdit::select_all() {
	if (!selecting_enabled) {
		return;
	}

	if (text.is_empty()) {
		set_caret_column(0);
		return;
	}

	selection.begin = 0;
	selection.end = text.length();
	selection.enabled = true;
	queue_accessibility_update();
	queue_redraw();
}

void LineEdit::select(int in_from, int in_to) {
	if (!selecting_enabled) {
		return;
	}

	if (in_from == 0 && in_to == 0) {
		deselect();
		return;
	}

	const int length = text.length();
	const int from = CLAMP(in_from, 0, length);
	// A negative or too large end means the end of the text.
	const int to = in_to < 0 || in_to > length ? length : in_to;
	if (from >= to) {
		return;
	}

	selection.enabled = true;
	selection.begin = from;
	selection.end = to;
	selection.creating = false;
	selection.double_click = false;
	queue_accessibility_update();
	queue_redraw();
}

void LineEdit::deselect() {
	selection.begin = 0;
	selection.end = 0;
	selection.start_column = 0;
	selection.enabled = false;
	selection.creating = false;
	selection.double_click = false;
	queue_accessibility_update();
	queue_redraw();
}

bool LineEdit::has_selection() const {
	return selection.enabled;
}

String LineEdit::get_selected_text() {
	if (!selection.enabled) {
		return String();
	}
	return text.substr(selection.begin, selection.end - selection.begin);
}

int LineEdit::get_selection_from_column() const {
	RETURN_VALUE_IF(!selection.enabled, -1);
	return selection.begin;
}

int LineEdit::get_selection_to_column() const {
	RETURN_VALUE_IF(!selection.enabled, -1);
	return selection.end;
}

void LineEdit::selection_delete() {
	if (selection.enabled) {
		delete_text(selection.begin, selection.end);
	}
	deselect();
}

/* Removing text. */

void LineEdit::_backspace(DeleteSpan in_span) {
	if (!editable) {
		return;
	}

	if (selection.enabled) {
		selection_delete();
		return;
	}

	if (caret_column == 0) {
		play_theme_sound(theme_cache.text_change_rejected_sound);
		return;
	}

	switch (in_span) {
		case DeleteSpan::LINE_EDGE:
			text = text.substr(caret_column);
			_shape();
			set_caret_column(0);
			_text_changed();
			break;
		case DeleteSpan::WHOLE_WORD: {
			const int word_start = _get_previous_word_start(caret_column);
			delete_text(word_start, caret_column);
			set_caret_column(word_start);
		} break;
		case DeleteSpan::CHARACTER:
			delete_char();
			break;
	}
}

void LineEdit::_delete(DeleteSpan in_span) {
	if (!editable) {
		return;
	}

	if (selection.enabled) {
		selection_delete();
		return;
	}

	if (caret_column == text.length()) {
		play_theme_sound(theme_cache.text_change_rejected_sound);
		return;
	}

	switch (in_span) {
		case DeleteSpan::LINE_EDGE:
			text = text.substr(0, caret_column);
			_shape();
			_text_changed();
			break;
		case DeleteSpan::WHOLE_WORD:
			delete_text(caret_column, _get_next_word_end(caret_column));
			set_caret_column(caret_column);
			break;
		case DeleteSpan::CHARACTER:
			if (caret_mid_grapheme_enabled) {
				set_caret_column(caret_column + 1);
				delete_char();
			} else {
				const int start_column = caret_column;
				set_caret_column(TS->shaped_text_next_character_pos(text_rid, caret_column));
				delete_text(start_column, caret_column);
			}
			break;
	}
}

// Removes the character before the caret, or the whole composite character when that is enabled.
void LineEdit::delete_char() {
	if (text.is_empty() || caret_column == 0) {
		return;
	}

	int removed_length = 1;
	if (!caret_mid_grapheme_enabled && backspace_deletes_composite_character_enabled) {
		removed_length = caret_column - get_previous_composite_character_column(caret_column);
	}
	text = text.left(caret_column - removed_length) + text.substr(caret_column);
	_shape();

	set_caret_column(get_caret_column() - removed_length);

	_text_changed();
}

void LineEdit::delete_text(int in_from_column, int in_to_column) {
	RETURN_IF_MSG(in_from_column < 0 || in_from_column > in_to_column || in_to_column > text.length(),
			vformat("Positional parameters (from: %d, to: %d) are inverted or outside the text length (%d).", in_from_column, in_to_column, text.length()));

	text = text.left(in_from_column) + text.substr(in_to_column);
	_shape();

	set_caret_column(caret_column - CLAMP(caret_column - in_from_column, 0, in_to_column - in_from_column));

	_queue_text_changed(true);
}

/* Inserting text. */

// Cuts the text to the room that max_length leaves, and reports what did not fit.
void LineEdit::_limit_to_max_length(String &io_text) {
	if (max_length <= 0) {
		return;
	}

	const int room = max_length - text.length();
	if (io_text.length() > room) {
		play_theme_sound(theme_cache.text_change_rejected_sound);
		emit_signal(CACHED_NAME("text_change_rejected"), io_text.substr(room));
		io_text = io_text.substr(0, room);
	}
}

void LineEdit::insert_text_at_caret(String in_text) {
	_limit_to_max_length(in_text);

	text = text.substr(0, caret_column) + in_text + text.substr(caret_column);
	_shape();

	const TextSystem::Direction direction = TS->shaped_text_get_dominant_direction_in_range(text_rid, caret_column, caret_column + in_text.length());
	if (direction != TextSystem::DIRECTION_AUTO) {
		input_direction = (TextDirection)direction;
	}
	set_caret_column(caret_column + in_text.length());

	// The composition is drawn at the caret, so it moves with it.
	if (!ime_text.is_empty()) {
		_shape();
	}
}

/* The clipboard. */

void LineEdit::copy_text() {
	if (selection.enabled && !pass) {
		DisplaySystem::get_singleton()->clipboard_set(get_selected_text());
	}
}

void LineEdit::cut_text() {
	if (editable && selection.enabled && !pass) {
		DisplaySystem::get_singleton()->clipboard_set(get_selected_text());
		selection_delete();
	}
}

void LineEdit::paste_text() {
	if (!editable) {
		return;
	}

	// A line edit cannot show escape characters such as a new line or a tab.
	const String pasted_text = DisplaySystem::get_singleton()->clipboard_get().strip_escapes();
	if (pasted_text.is_empty()) {
		return;
	}

	const int previous_length = text.length();
	if (selection.enabled) {
		selection_delete();
	}
	insert_text_at_caret(pasted_text);
	_queue_text_changed(text.length() != previous_length);
}

/* Undo and redo. */

bool LineEdit::has_undo() const {
	if (undo_stack_pos == nullptr) {
		return undo_stack.size() > 1;
	}
	return undo_stack_pos != undo_stack.front();
}

bool LineEdit::has_redo() const {
	return undo_stack_pos != nullptr && undo_stack_pos != undo_stack.back();
}

void LineEdit::undo() {
	if (!editable || !has_undo()) {
		return;
	}

	if (undo_stack_pos == nullptr) {
		undo_stack_pos = undo_stack.back();
	}

	deselect();
	undo_stack_pos = undo_stack_pos->prev();
	_restore_undo_state();
}

void LineEdit::redo() {
	if (!editable || !has_redo()) {
		return;
	}

	deselect();
	undo_stack_pos = undo_stack_pos->next();
	_restore_undo_state();
}

void LineEdit::_restore_undo_state() {
	const TextOperation operation = undo_stack_pos->get();
	text = operation.text;
	scroll_offset = operation.scroll_offset;

	_shape();
	set_caret_column(operation.caret_column);

	_emit_text_change();
}

void LineEdit::_create_undo_state() {
	TextOperation operation;
	operation.text = text;
	operation.caret_column = caret_column;
	operation.scroll_offset = scroll_offset;
	undo_stack.push_back(operation);
}

void LineEdit::_clear_undo_stack() {
	undo_stack.clear();
	undo_stack_pos = nullptr;
	_create_undo_state();
}

// Drops the states after the current one, because a new edit replaces what could have been redone.
void LineEdit::_clear_redo() {
	_create_undo_state();
	if (undo_stack_pos == nullptr) {
		return;
	}

	undo_stack_pos = undo_stack_pos->next();
	while (undo_stack_pos) {
		List<TextOperation>::Element *dropped = undo_stack_pos;
		undo_stack_pos = undo_stack_pos->next();
		undo_stack.erase(dropped);
	}
	_create_undo_state();
}

/* Telling others about changes. */

void LineEdit::_text_changed() {
	_emit_text_change();
	_clear_redo();
}

void LineEdit::_emit_text_change() {
	emit_signal(SCENE_NAME(text_changed), text);
	play_theme_sound(theme_cache.text_changed_sound);

	text_changed_dirty = false;
}

// Several edits in one frame share one text_changed signal. When nothing changed, no signal is
// scheduled, yet the field still counts as announced until the next signal goes out.
void LineEdit::_queue_text_changed(bool in_changed) {
	if (text_changed_dirty) {
		return;
	}

	if (is_inside_stage() && in_changed) {
		member_callable(this, &LineEdit::_text_changed).call_deferred();
	}
	text_changed_dirty = true;
}
