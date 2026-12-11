/**************************************************************************/
/*  script_text_editor.cpp                                                */

#include "script_text_editor.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/settings/editor_settings.h"

static bool navigation_in_progress() {
	ScriptEditorNavigationMarker *marker = ScriptEditorNavigationMarker::get_singleton();
	return marker->is_locating() || marker->is_traversing() || marker->is_locate_just_occured() || marker->is_traverse_just_occured();
}

Vector<String> ScriptTextEditor::get_functions() {
	const Ref<Script> script = edited_res;
	if (script.is_null()) {
		return functions;
	}
	// A script that does not compile gives no list, so the list of the last good check stays.
	List<String> entries;
	const String text = _edit()->get_text();
	if (script->get_language()->get_editor_language()->validate(text, script->get_path(), nullptr, nullptr, &entries, nullptr)) {
		functions.clear();
		for (const String &entry : entries) {
			functions.push_back(entry);
		}
	}
	return functions;
}

void ScriptTextEditor::apply_code() {
	const Ref<Script> script = edited_res;
	if (script.is_valid()) {
		script->set_source_code(_edit()->get_text());
		script->update_exports();
		_assign_pending_exports();
	}
	_edit()->get_syntax_highlighter()->update_cache();
}

void ScriptTextEditor::_assign_pending_exports() {
	if (!pending_dragged_exports.is_empty()) {
		_assign_dragged_export_variables();
	}
}

void ScriptTextEditor::set_edited_resource(const Ref<Resource> &in_res) {
	RETURN_IF(in_res.is_null());
	RETURN_IF(edited_res.is_valid());
	edited_res = in_res;

	const Ref<Script> script = edited_res;
	RETURN_IF(script.is_null());
	CodeEdit *edit = _edit();
	edit->set_text(script->get_source_code());
	edit->clear_undo_history();
	edit->tag_saved_version();
	code_editor->update_line_and_column();

	if (edited_res->is_built_in()) {
		// A built in script is named after its resource, so a change of the resource renames the tab.
		edited_res->connect_changed(member_callable(this, &ScriptTextEditor::_script_res_changed));
	}
}

void ScriptTextEditor::_script_res_changed() {
	emit_signal(CACHED_NAME("name_changed"));
}

void ScriptTextEditor::_apply_pending_state() {
	if (pending_state == Variant()) {
		return;
	}
	code_editor->set_edit_state(pending_state);
	pending_state = Variant();
}

void ScriptTextEditor::enable_editor() {
	if (!editor_enabled) {
		_enable_code_editor();
		_apply_pending_state();
		TextEditorBase::enable_editor();
	}
}

void ScriptTextEditor::add_callback(const String &in_function, const PackedStringArray &in_args) {
	const Ref<Script> script = edited_res;
	ScriptLanguage *language = script->get_language();
	if (!language->can_make_function()) {
		return;
	}

	CodeEdit *edit = _edit();
	edit->begin_complex_operation();
	edit->remove_secondary_carets();
	edit->deselect();
	int line = language->get_editor_language()->find_function(in_function, edit->get_text());
	if (line == -1) {
		// A function that does not exist yet is added at the end of the file.
		const int last_line = edit->get_line_count() - 1;
		const String stub = language->make_function("", in_function, in_args);
		edit->insert_text("\n\n" + stub, last_line, edit->get_line(last_line).length());
		line = last_line + 3;
	}

	// The caret stands on the line after the function, at the indent.
	int column = 1;
	if (GET_EDITOR_SETTING("text_editor/behavior/indent/type")) {
		column = GET_EDITOR_SETTING("text_editor/behavior/indent/size");
	}
	edit->set_caret_line(line, true, true, -1);
	edit->set_caret_column(column);
	edit->end_complex_operation();
	code_editor->center_viewport_to_caret();
}

void ScriptTextEditor::_on_mouse_exited() {
	hover_tooltip_timer->stop();
	drag_info_label->hide();
}

void ScriptTextEditor::_on_caret_moved() {
	if (navigation_in_progress() || code_editor->is_previewing_navigation_change()) {
		return;
	}
	if (is_layout_pending_in_tree()) {
		call_on_all_layout_pending_finished(member_callable(this, &ScriptTextEditor::_on_caret_moved));
		return;
	}
	// A jump of ten lines or more is worth a place in the history. Smaller moves only update the last one.
	const int line = _edit()->get_caret_line();
	if (Math::abs(line - previous_history_line) < 10) {
		_emit_request_save_previous_state();
		return;
	}
	_emit_request_save_new_history();
	store_previous_state();
}

void ScriptTextEditor::_apply_project_settings() {
	hover_tooltip_timer->set_wait_time(GET_PROJECT_SETTING_CACHED(double, "gui/timers/tooltip_delay_sec"));
}

void ScriptTextEditor::_on_translation_changed() {
	if (is_ready() && is_visible_in_stage()) {
		_update_errors();
		_update_warnings();
	}
}

void ScriptTextEditor::_on_theme_changed() {
	if (!editor_enabled) {
		return;
	}
	if (is_visible_in_stage()) {
		_update_warnings();
		_update_errors();
		_update_background_color();
	}
	_refresh_code_font();
}

void ScriptTextEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_apply_project_settings();
			ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &ScriptTextEditor::_apply_project_settings));
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_on_translation_changed();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_on_theme_changed();
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			_refresh_code_font();
		} break;
		case NOTIFICATION_DRAG_END: {
			drag_info_label->hide();
		} break;
	}
}

Variant ScriptTextEditor::get_edit_state() {
	return pending_state != Variant() ? pending_state : TextEditorBase::get_edit_state();
}

void ScriptTextEditor::_select_syntax_highlighter(const String &in_name) {
	for (const Ref<EditorSyntaxHighlighter> &highlighter : highlighters) {
		if (highlighter->_get_name() == in_name) {
			set_syntax_highlighter(highlighter);
			return;
		}
	}
}

void ScriptTextEditor::set_edit_state(const Variant &in_state_arg, bool in_grab_focus) {
	if (editor_enabled) {
		code_editor->set_edit_state(in_state_arg);
	} else {
		// The editor is not set up yet, so the state waits for enable_editor().
		pending_state = in_state_arg;
	}

	Dictionary state = in_state_arg;
	previous_history_line = state.get("row", previous_history_line);
	if (state.has("syntax_highlighter")) {
		_select_syntax_highlighter(String(state["syntax_highlighter"]));
	}

	if (editor_enabled && in_grab_focus) {
#ifndef ANDROID_ENABLED
		ensure_focus();
#endif
	}
}

void ScriptTextEditor::store_previous_state() {
	return code_editor->store_previous_state();
}

Variant ScriptTextEditor::get_previous_state() {
	return code_editor->get_previous_state();
}
