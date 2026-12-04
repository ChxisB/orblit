/**************************************************************************/
/*  text_edit_history.cpp                                                 */

#include "scene/ui/text_edit.h"

/* Actions: typing, backspacing and deleting each form one undo step. */

void TextEdit::start_action(EditAction in_action_arg) {
	if (current_action == in_action_arg) {
		// Carrying on with the same action cancels an end that was queued for it.
		if (current_action != EditAction::ACTION_NONE) {
			pending_action_end = false;
		}
		return;
	}

	if (current_action != EditAction::ACTION_NONE) {
		in_action = false;
		pending_action_end = false;
		end_complex_operation();
	}
	if (in_action_arg != EditAction::ACTION_NONE) {
		in_action = true;
		begin_complex_operation();
	}
	current_action = in_action_arg;
}

void TextEdit::end_action() {
	if (current_action == EditAction::ACTION_NONE) {
		return;
	}
	// The group is closed by the next edit or undo, so that edits right after this one can join it.
	pending_action_end = true;
	queue_accessibility_update();
}

TextEdit::EditAction TextEdit::get_current_action() const {
	return current_action;
}

bool TextEdit::is_insert_text_operation() const {
	return current_op.type == TextOperation::TYPE_INSERT || current_action == EditAction::ACTION_TYPING;
}

/* Complex operations: a group of edits that is undone and redone as one. */

void TextEdit::begin_complex_operation() {
	_push_current_op();
	// Only the outermost call starts a group. Calls inside it are counted so they can be closed in pairs.
	if (complex_operation_count == 0) {
		next_operation_is_complex = true;
		current_op.start_carets = carets;
	}
	complex_operation_count++;
}

void TextEdit::end_complex_operation() {
	_push_current_op();
	queue_accessibility_update();

	complex_operation_count = MAX(complex_operation_count - 1, 0);
	if (complex_operation_count > 0 || undo_stack.is_empty()) {
		return;
	}

	// The last entry of the group knows where the carets ended up.
	TextOperation &last_entry = undo_stack.back()->get();
	last_entry.end_carets = carets;
	if (last_entry.chain_forward) {
		// A group of one entry is both ends of its chain, so it needs no links.
		last_entry.chain_forward = false;
	} else {
		last_entry.chain_backward = true;
	}
}

/* The history of edits. */

uint32_t TextEdit::get_version() const {
	return current_op.version;
}

uint32_t TextEdit::get_saved_version() const {
	return saved_version;
}

void TextEdit::tag_saved_version() {
	saved_version = get_version();
}

void TextEdit::clear_undo_history() {
	saved_version = 0;
	current_op.type = TextOperation::TYPE_NONE;
	undo_stack_pos = nullptr;
	undo_stack.clear();
}

bool TextEdit::has_undo() const {
	if (undo_stack_pos != nullptr) {
		return undo_stack_pos != undo_stack.front();
	}
	const bool has_unpushed_entry = current_op.type != TextOperation::TYPE_NONE;
	return !undo_stack.is_empty() || has_unpushed_entry;
}

bool TextEdit::has_redo() const {
	return undo_stack_pos != nullptr;
}

// Stack position: null means nothing is undone. Otherwise it is the entry that was undone last, and every entry after it can be redone.

void TextEdit::undo() {
	if (!editable) {
		return;
	}
	_close_pending_edit();
	if (!_has_entry_to_undo()) {
		return;
	}

	undo_stack_pos = undo_stack_pos == nullptr ? undo_stack.back() : undo_stack_pos->prev();
	deselect();
	_apply_entry_backward();

	// The last entry of a complex operation is chained back to its first entry, and they are undone together.
	if (undo_stack_pos->get().chain_backward) {
		while (true) {
			BREAK_IF(!undo_stack_pos->prev());
			undo_stack_pos = undo_stack_pos->prev();
			_apply_entry_backward();
			if (undo_stack_pos->get().chain_forward) {
				break;
			}
		}
	}

	_update_scrollbars();
	const LocalVector<Caret> &restored_carets = undo_stack_pos->get().start_carets;
	const bool carets_moved = _carets_differ_from(restored_carets);
	carets = restored_carets;
	_finish_history_step(carets_moved);
}

void TextEdit::redo() {
	if (!editable) {
		return;
	}
	_close_pending_edit();
	if (!has_redo()) {
		return;
	}

	deselect();
	_apply_entry_forward();

	// The first entry of a complex operation is chained forward to its last entry, and they are redone together.
	if (undo_stack_pos->get().chain_forward) {
		while (true) {
			BREAK_IF(!undo_stack_pos->next());
			undo_stack_pos = undo_stack_pos->next();
			_apply_entry_forward();
			if (undo_stack_pos->get().chain_backward) {
				break;
			}
		}
	}

	_update_scrollbars();
	const LocalVector<Caret> &restored_carets = undo_stack_pos->get().end_carets;
	const bool carets_moved = _carets_differ_from(restored_carets);
	carets = restored_carets;
	undo_stack_pos = undo_stack_pos->next();
	_finish_history_step(carets_moved);
}

// Makes sure that every edit made so far is on the stack before the history is walked.
void TextEdit::_close_pending_edit() {
	if (in_action) {
		pending_action_end = true;
	}
	_push_current_op();
}

bool TextEdit::_has_entry_to_undo() const {
	if (undo_stack_pos == nullptr) {
		return !undo_stack.is_empty();
	}
	return undo_stack_pos != undo_stack.front();
}

// Reverses the entry at the stack position.
void TextEdit::_apply_entry_backward() {
	const TextOperation entry = undo_stack_pos->get();
	_do_text_op(entry, true);
	current_op.version = entry.prev_version;
}

// Repeats the entry at the stack position.
void TextEdit::_apply_entry_forward() {
	const TextOperation entry = undo_stack_pos->get();
	_do_text_op(entry, false);
	current_op.version = entry.version;
}

bool TextEdit::_carets_differ_from(const LocalVector<Caret> &in_carets) const {
	if (get_caret_count() != (int)in_carets.size()) {
		return true;
	}
	for (int i = 0; i < get_caret_count(); i++) {
		if (carets[i].line != in_carets[i].line || carets[i].column != in_carets[i].column) {
			return true;
		}
	}
	return false;
}

void TextEdit::_finish_history_step(bool in_carets_moved) {
	_unhide_carets();
	if (in_carets_moved) {
		_caret_changed();
		_selection_changed();
	}
	adjust_viewport_to_caret();
	queue_accessibility_update();
}

/* Recording edits. */

// Records an edit that was just made. The entry says what changed, and this adds the versions and the carets.
void TextEdit::_record_edit(TextOperation in_entry) {
	in_entry.version = ++version;
	// An edit inside a group keeps the carets from before the group began.
	in_entry.start_carets = next_operation_is_complex ? current_op.start_carets : carets;
	in_entry.end_carets = carets;
	in_entry.prev_version = get_version();
	_push_current_op();
	current_op = in_entry;
}

// Moves the entry that is being built onto the stack.
void TextEdit::_push_current_op() {
	if (pending_action_end) {
		// Ending the action closes its group, and that pushes the entry.
		start_action(EditAction::ACTION_NONE);
		return;
	}
	if (current_op.type == TextOperation::TYPE_NONE) {
		return;
	}

	// The first entry of a group starts its chain.
	if (next_operation_is_complex) {
		current_op.chain_forward = true;
		next_operation_is_complex = false;
	}

	undo_stack.push_back(current_op);
	current_op.type = TextOperation::TYPE_NONE;
	current_op.text = "";
	current_op.chain_forward = false;

	if (undo_stack.size() > undo_stack_max_size) {
		undo_stack.pop_front();
	}
}

void TextEdit::_do_text_op(const TextOperation &in_op, bool in_reverse) {
	RETURN_IF(in_op.type == TextOperation::TYPE_NONE);

	// Undoing an insert removes the text again, and undoing a removal inserts it.
	const bool inserts_text = (in_op.type == TextOperation::TYPE_INSERT) != in_reverse;
	if (!inserts_text) {
		_base_remove_text(in_op.from_line, in_op.from_column, in_op.to_line, in_op.to_column);
		return;
	}

	int end_line = -1;
	int end_column = -1;
	_base_insert_text(in_op.from_line, in_op.from_column, in_op.text, end_line, end_column);
	// The text has to end where it ended when the entry was recorded.
	RETURN_IF(end_line != in_op.to_line);
	RETURN_IF(end_column != in_op.to_column);
}

// Drops the entries that were undone, because a new edit replaces them.
void TextEdit::_clear_redo() {
	if (undo_stack_pos == nullptr) {
		return;
	}

	_push_current_op();

	while (undo_stack_pos) {
		List<TextOperation>::Element *dropped = undo_stack_pos;
		undo_stack_pos = undo_stack_pos->next();
		undo_stack.erase(dropped);
	}
}
