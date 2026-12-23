/**************************************************************************/
/*  code_editor_navigation.cpp                                            */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/widgets/code_editor.h"

// A line number from outside may be past the text. The calls that need a line in the text get this one.
static int clamp_to_text(const CodeEdit *in_edit, int in_line) {
	return CLAMP(in_line, 0, in_edit->get_line_count() - 1);
}

// Puts the only caret on a line and column, in view of the user's next move.
static void place_caret(CodeEdit *in_edit, int in_line, int in_column) {
	in_edit->remove_secondary_carets();
	in_edit->deselect();
	in_edit->unfold_line(clamp_to_text(in_edit, in_line));
	in_edit->set_caret_line(in_line, false);
	in_edit->set_caret_column(in_column, false);
	in_edit->set_code_hint("");
}

void CodeTextEditor::adjust_viewport_to_caret() {
	call_on_all_layout_pending_finished(member_callable((TextEdit *)text_editor, &TextEdit::adjust_viewport_to_caret).bind(0));
}

void CodeTextEditor::center_viewport_to_caret() {
	call_on_all_layout_pending_finished(member_callable((TextEdit *)text_editor, &TextEdit::center_viewport_to_caret).bind(0));
}

void CodeTextEditor::center_viewport_to_caret_if_line_invisible(int in_line) {
	// The lines have no place on the screen until the layout is done.
	if (text_editor->is_layout_pending_in_tree()) {
		text_editor->call_on_all_layout_pending_finished(member_callable(this, &CodeTextEditor::center_viewport_to_caret_if_line_invisible).bind(0));
		return;
	}
	if (!text_editor->is_line_in_viewport(clamp_to_text(text_editor, in_line))) {
		text_editor->center_viewport_to_caret();
	}
}

void CodeTextEditor::trigger_history_save_on_navigate() {
	ScriptEditorNavigationMarker *marker = ScriptEditorNavigationMarker::get_singleton();
	if (marker->is_initializing() || !marker->is_locating()) {
		return;
	}
	call_on_all_layout_pending_finished(member_callable(this, &CodeTextEditor::_emit_request_save_new_history));
	// The call above may already have ended the locating.
	if (marker->is_locating()) {
		marker->locate_end();
	}
}

void CodeTextEditor::goto_line_without_history(int in_line, int in_column) {
	place_caret(text_editor, in_line, in_column);
	adjust_viewport_to_caret();
}

void CodeTextEditor::goto_line(int in_line, int in_column) {
	goto_line_without_history(in_line, in_column);
	trigger_history_save_on_navigate();
}

void CodeTextEditor::goto_line_selection(int in_line, int in_begin, int in_end_arg) {
	text_editor->remove_secondary_carets();
	text_editor->unfold_line(clamp_to_text(text_editor, in_line));
	text_editor->select(in_line, in_begin, in_line, in_end_arg);
	text_editor->set_code_hint("");
	adjust_viewport_to_caret();
	trigger_history_save_on_navigate();
}

void CodeTextEditor::goto_line_centered(int in_line, int in_column) {
	place_caret(text_editor, in_line, in_column);
	center_viewport_to_caret();
	trigger_history_save_on_navigate();
}

void CodeTextEditor::goto_line_and_center_if_necessary(int in_line, int in_column) {
	if (text_editor->is_line_in_viewport(clamp_to_text(text_editor, in_line))) {
		goto_line(in_line, in_column);
	} else {
		goto_line_centered(in_line, in_column);
	}
}

void CodeTextEditor::set_executing_line(int in_line) {
	text_editor->set_line_as_executing(in_line, true);
}

void CodeTextEditor::clear_executing_line() {
	text_editor->clear_executing_lines();
}

Dictionary CodeTextEditor::get_edit_state() {
	Dictionary state;
	state.merge(get_navigation_state());

	// Marks of the lines. The folds and marks are kept per line number.
	state["folded_lines"] = text_editor->get_folded_lines();
	state["breakpoints"] = text_editor->get_breakpointed_lines();
	state["bookmarks"] = text_editor->get_bookmarked_lines();

	const Ref<EditorSyntaxHighlighter> highlighter = text_editor->get_syntax_highlighter();
	state["syntax_highlighter"] = highlighter->_get_name();
	return state;
}

Dictionary CodeTextEditor::get_previous_state() {
	return previous_state;
}

void CodeTextEditor::store_previous_state() {
	previous_state = get_navigation_state();
}

bool CodeTextEditor::is_previewing_navigation_change() const {
	return preview_navigation_change;
}

void CodeTextEditor::set_preview_navigation_change(bool in_preview) {
	if (preview_navigation_change == in_preview) {
		return;
	}
	preview_navigation_change = in_preview;
	if (!in_preview) {
		emit_signal("navigation_preview_ended");
	}
}

// Selects the range of a saved state. It was saved in the order it was made, so it may run backwards.
static void restore_selection(CodeEdit *in_edit, Dictionary &in_state) {
	const bool backwards = in_state["row"] < in_state["selection_to_line"] || in_state["column"] < in_state["selection_to_column"];
	if (backwards) {
		in_edit->select(in_state["selection_to_line"], in_state["selection_to_column"], in_state["selection_from_line"], in_state["selection_from_column"]);
	} else {
		in_edit->select(in_state["selection_from_line"], in_state["selection_from_column"], in_state["selection_to_line"], in_state["selection_to_column"]);
	}
}

// Marks the saved lines that are still in the text.
template <typename Mark>
static void restore_marked_lines(const CodeEdit *in_edit, Dictionary &in_state, const char *in_key, const Mark &in_mark) {
	if (!in_state.has(in_key)) {
		return;
	}
	const PackedInt32Array lines = in_state[in_key];
	for (const int &line : lines) {
		if (line < in_edit->get_line_count()) {
			in_mark(line);
		}
	}
}

void CodeTextEditor::set_edit_state(const Dictionary &in_state_arg) {
	Dictionary state = in_state_arg;

	// The row goes first, setting it moves the column to 0.
	const bool keep_in_view = state.get("ensure_caret_visible", false);
	text_editor->set_caret_line(state["row"], !keep_in_view);
	text_editor->set_caret_column(state["column"], !keep_in_view);
	if (keep_in_view) {
		center_viewport_to_caret_if_line_invisible(state["row"]);
	} else {
		text_editor->set_v_scroll(state["scroll_position"]);
		text_editor->set_h_scroll(state["h_scroll_position"]);
	}

	if (state.get("selection", false)) {
		restore_selection(text_editor, state);
	} else {
		text_editor->deselect();
	}

	CodeEdit *edit = text_editor;
	restore_marked_lines(edit, state, "folded_lines", [edit](int in_line) { edit->fold_line(in_line); });
	restore_marked_lines(edit, state, "breakpoints", [edit](int in_line) { edit->set_line_as_breakpoint(in_line, true); });
	restore_marked_lines(edit, state, "bookmarks", [edit](int in_line) { edit->set_line_as_bookmarked(in_line, true); });

	if (previous_state.is_empty()) {
		previous_state = in_state_arg;
	}
}

Dictionary CodeTextEditor::get_navigation_state() {
	Dictionary state;

	// The scroll is in pixels, the caret in text positions.
	state["scroll_position"] = text_editor->get_v_scroll();
	state["h_scroll_position"] = text_editor->get_h_scroll();
	state["column"] = text_editor->get_caret_column();
	state["row"] = text_editor->get_caret_line();

	const bool selected = text_editor->has_selection();
	state["selection"] = selected;
	if (selected) {
		state["selection_from_line"] = text_editor->get_selection_from_line();
		state["selection_from_column"] = text_editor->get_selection_from_column();
		state["selection_to_line"] = text_editor->get_selection_to_line();
		state["selection_to_column"] = text_editor->get_selection_to_column();
	}
	return state;
}
