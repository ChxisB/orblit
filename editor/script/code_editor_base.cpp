/**************************************************************************/
/*  code_editor_base.cpp                                                  */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_base.h"
#include "editor/script/text_editor_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/split_container.h"

CodeEditorBase::CodeEditorBase() {
	code_editor->set_code_complete_func(_code_complete_scripts, this);
	code_editor->connect("show_warnings_panel", member_callable(this, &CodeEditorBase::_show_warnings_panel));

	CodeEdit *text = code_editor->get_text_editor();
	text->set_symbol_lookup_on_click_enabled(true);
	text->connect("breakpoint_toggled", member_callable(this, &CodeEditorBase::_breakpoint_toggled));

	_build_warnings_panel();

	// Subclasses put the editor and the warnings panel in this box.
	editor_box = heap_new(VSplitContainer);
	add_child(editor_box);
	editor_box->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	editor_box->set_v_size_flags(SIZE_EXPAND_FILL);
}

void CodeEditorBase::_build_warnings_panel() {
	warnings_panel = heap_new(RichTextLabel);
	warnings_panel->hide();
	warnings_panel->set_h_size_flags(SIZE_EXPAND_FILL);
	warnings_panel->set_custom_minimum_size(Size2(0, 100 * EDSCALE));

	// Its links take clicks, and its text can be selected and copied.
	warnings_panel->set_focus_mode(FOCUS_CLICK);
	warnings_panel->set_selection_enabled(true);
	warnings_panel->set_context_menu_enabled(true);
	warnings_panel->set_meta_underline(true);
	warnings_panel->connect("meta_clicked", member_callable(this, &CodeEditorBase::_warning_clicked));
}

void CodeEditorBase::_show_warnings_panel(bool in_show) {
	warnings_panel->set_visible(in_show);
}

bool CodeEditorBase::_warning_clicked(const Variant &in_line) {
	if (in_line.get_type() != Variant::INT) {
		return false;
	}
	goto_line_centered(in_line.operator int64_t());
	return true;
}

void CodeEditorBase::_code_complete_scripts(void *in_ud, const String &in_code_arg, List<EditorLanguage::CompletionOption> *out_options, bool &out_force) {
	static_cast<CodeEditorBase *>(in_ud)->_code_complete_script(in_code_arg, out_options, out_force);
}

void CodeEditorBase::set_breakpoint(int in_line, bool in_enabled) {
	code_editor->get_text_editor()->set_line_as_breakpoint(in_line, in_enabled);
}

bool CodeEditorBase::_edit_option(int in_option) {
	CodeEdit *text = code_editor->get_text_editor();
	text->apply_ime();

	switch (in_option) {
		case DEBUG_TOGGLE_BREAKPOINT: {
			_focus_text_deferred();
			TextEditorRules::toggle_breakpoints_at_carets(text);
		} break;
		case DEBUG_REMOVE_ALL_BREAKPOINTS: {
			_focus_text_deferred();
			for (const int line : text->get_breakpointed_lines()) {
				text->set_line_as_breakpoint(line, false);
			}
		} break;
		case DEBUG_GOTO_NEXT_BREAKPOINT:
		case DEBUG_GOTO_PREV_BREAKPOINT: {
			_focus_text_deferred();
			_goto_breakpoint(in_option == DEBUG_GOTO_NEXT_BREAKPOINT);
		} break;
		default: {
			return TextEditorBase::_edit_option(in_option);
		}
	}
	return true;
}

void CodeEditorBase::_goto_breakpoint(bool in_forward) {
	const CodeEdit *text = code_editor->get_text_editor();
	const PackedInt32Array lines = text->get_breakpointed_lines();
	if (lines.is_empty()) {
		return;
	}
	const int caret = text->get_caret_line();
	_jump_to_line(in_forward ? TextEditorRules::breakpoint_after(lines, caret) : TextEditorRules::breakpoint_before(lines, caret));
}

void CodeEditorBase::_make_context_menu(bool in_selection, bool in_foldable, const Vector2 &in_position, bool in_show) {
	TextEditorBase::_make_context_menu(in_selection, in_foldable, in_position, false);
	context_menu->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_comment"), EDIT_TOGGLE_COMMENT);
	_popup_move_item(EDIT_UNINDENT, context_menu);

	if (in_show) {
		_show_context_menu(in_position);
	}
}

CodeEditorBase::EditMenusCEB::EditMenusCEB(DocumentEditorContainer *in_document_editor_container, String in_breakpoint_menu_name) :
		EditMenus(in_document_editor_container) {
	PopupMenu *edit_popup = edit_menu->get_popup();
	edit_popup->add_shortcut(ED_GET_SHORTCUT("ui_text_completion_query"), EDIT_COMPLETE);
	_popup_move_item(EDIT_TRIM_TRAILING_WHITESAPCE, edit_popup, false);
	edit_menu_line->add_shortcut(ED_GET_SHORTCUT("script_text_editor/toggle_comment"), EDIT_TOGGLE_COMMENT);

	breakpoints_menu = heap_new(PopupMenu);
	goto_menu->get_popup()->add_submenu_entity_item(TTRC(in_breakpoint_menu_name), breakpoints_menu);
	breakpoints_menu->connect("about_to_popup", member_callable(this, &EditMenusCEB::_update_breakpoint_list));
	breakpoints_menu->connect("index_pressed", member_callable(this, &EditMenusCEB::_breakpoint_item_pressed));
}

void CodeEditorBase::EditMenusCEB::_notification(int in_what) {
	// Subclasses extend the list, so the constructor cannot fill it. Its shortcuts need one fill.
	if (in_what == NOTIFICATION_POSTINITIALIZE) {
		_update_breakpoint_list();
	}
}

void CodeEditorBase::EditMenusCEB::_update_breakpoint_list() {
	breakpoints_menu->clear();
	breakpoints_menu->reset_size();

	TextEditorBase *active = _get_active_editor();
	if (active == nullptr) {
		return;
	}
	const CodeEdit *text = active->get_code_editor()->get_text_editor();
	_add_line_rows(breakpoints_menu, text, text->get_breakpointed_lines());
}

void CodeEditorBase::EditMenusCEB::_breakpoint_item_pressed(int in_idx_arg) {
	TextEditorBase *text_editor_base = _get_active_editor();
	RETURN_IF_NULL(text_editor_base);
	if (in_idx_arg < TextEditorRules::LINE_MENU_COMMAND_COUNT) {
		_edit_option(breakpoints_menu->get_item_id(in_idx_arg));
	} else {
		text_editor_base->goto_line_centered(breakpoints_menu->get_item_metadata(in_idx_arg));
	}
}
