/**************************************************************************/
/*  text_editor_base_view.cpp                                             */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/text_editor_rules.h"
#include "editor/settings/editor_settings.h"

namespace {

bool has_fold_at(const CodeEdit *in_text, int in_line) {
	return in_text->can_fold_line(in_line) || in_text->is_line_folded(in_line);
}

// A right click moves the caret, unless it lands in the selection so that the menu can act on it.
void move_caret_to_click(CodeEdit *io_text, const Point2i &in_at) {
	io_text->remove_secondary_carets();
	if (io_text->has_selection()) {
		const TextEditorRules::TextRange selection = {
			io_text->get_selection_from_line(),
			io_text->get_selection_from_column(),
			io_text->get_selection_to_line(),
			io_text->get_selection_to_column(),
		};
		if (!TextEditorRules::range_holds(selection, in_at.y, in_at.x)) {
			io_text->deselect();
		}
	}
	if (!io_text->has_selection()) {
		io_text->set_caret_line(in_at.y, true, false, -1);
		io_text->set_caret_column(in_at.x);
	}
}

} // namespace

void TextEditorBase::_text_edit_gui_input(const Ref<InputEvent> &in_ev) {
	const Ref<InputEventMouseButton> click = in_ev;
	if (click.is_valid() && click->get_button_index() == MouseButton::RIGHT) {
		_handle_right_click(click);
	}

	const Ref<InputEventKey> key = in_ev;
	if (key.is_valid() && key->is_pressed() && key->is_action("ui_menu", true)) {
		_open_context_menu_at_caret();
	}
}

void TextEditorBase::_handle_right_click(const Ref<InputEventMouseButton> &in_click) {
	CodeEdit *text = code_editor->get_text_editor();
	text->apply_ime();

	const Point2i at = text->get_line_column_at_pos(in_click->get_global_position() - text->get_global_position());
	text->set_move_caret_on_right_click_enabled(GET_EDITOR_SETTING("text_editor/behavior/navigation/move_caret_on_right_click"));
	if (text->is_move_caret_on_right_click_enabled()) {
		move_caret_to_click(text, at);
	}

	// The menu opens on release.
	if (!in_click->is_pressed()) {
		_make_context_menu(text->has_selection(), has_fold_at(text, at.y), get_local_mouse_position());
	}
}

void TextEditorBase::_open_context_menu_at_caret() {
	CodeEdit *text = code_editor->get_text_editor();
	const int line = text->get_caret_line();
	text->adjust_viewport_to_caret();
	const Transform2D to_local = get_global_transform().inverse() * text->get_global_transform();
	_make_context_menu(text->has_selection(0), has_fold_at(text, line), to_local.xform(text->get_caret_draw_pos(0)));
	context_menu->grab_focus();
}

void TextEditorBase::_focus_text_deferred() {
	member_callable((Control *)code_editor->get_text_editor(), &Control::grab_focus).call_deferred(false);
}

void TextEditorBase::_jump_to_line(int in_line) {
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	goto_line_centered(in_line);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

void TextEditorBase::_jump_to_bookmark(bool in_forward) {
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	if (in_forward) {
		code_editor->goto_next_bookmark();
	} else {
		code_editor->goto_prev_bookmark();
	}
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

Control *TextEditorBase::get_base_editor() const {
	return code_editor->get_text_editor();
}

void TextEditorBase::ensure_focus() {
	code_editor->get_text_editor()->grab_focus();
}

void TextEditorBase::update_settings() {
	code_editor->update_editor_settings();
}

void TextEditorBase::set_find_replace_bar(FindReplaceBar *in_bar) {
	code_editor->set_find_replace_bar(in_bar);
}

void TextEditorBase::convert_indent() {
	code_editor->get_text_editor()->convert_indent();
}

void TextEditorBase::trim_trailing_whitespace() {
	code_editor->trim_trailing_whitespace();
}

void TextEditorBase::trim_final_newlines() {
	code_editor->trim_final_newlines();
}

void TextEditorBase::insert_final_newline() {
	code_editor->insert_final_newline();
}

void TextEditorBase::goto_line(int in_line, int in_column) {
	code_editor->goto_line(in_line, in_column);
}

void TextEditorBase::goto_line_without_history(int in_line, int in_column) {
	code_editor->goto_line_without_history(in_line, in_column);
}

void TextEditorBase::goto_line_selection(int in_line, int in_begin, int in_end_arg) {
	code_editor->goto_line_selection(in_line, in_begin, in_end_arg);
}

void TextEditorBase::goto_line_centered(int in_line, int in_column) {
	code_editor->goto_line_centered(in_line, in_column);
}

void TextEditorBase::goto_line_and_center_if_necessary(int in_line, int in_column) {
	code_editor->goto_line_and_center_if_necessary(in_line, in_column);
}

void TextEditorBase::trigger_history_save_on_navigate() {
	code_editor->trigger_history_save_on_navigate();
}

void TextEditorBase::set_executing_line(int in_line) {
	code_editor->set_executing_line(in_line);
}

void TextEditorBase::clear_executing_line() {
	code_editor->clear_executing_line();
}

Variant TextEditorBase::get_edit_state() {
	return code_editor->get_edit_state();
}

Variant TextEditorBase::get_navigation_state() {
	return code_editor->get_navigation_state();
}
