/**************************************************************************/
/*  script_editor_base.cpp                                                */

#include "script_editor_base.h"

#include "core/io/json.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/script/syntax_highlighters.h"
#include "scene/resources/shader.h"
#include "scene/resources/shader_include.h"
#include "scene/resources/text_file.h"

namespace {

// Text of the documents that are plain files. False for any other resource.
bool read_plain_document_text(const Ref<Resource> &in_resource, String &out_text) {
	const Ref<TextFile> text_file = in_resource;
	if (text_file.is_valid()) {
		out_text = text_file->get_text();
		return true;
	}
	const Ref<JSON> json_file = in_resource;
	if (json_file.is_valid()) {
		out_text = json_file->get_parsed_text();
		return true;
	}
	return false;
}

// Source of the documents that are code. False for any other resource.
bool read_code_document_text(const Ref<Resource> &in_resource, String &out_text) {
	const Ref<Script> script = in_resource;
	if (script.is_valid()) {
		out_text = script->get_source_code();
		return true;
	}
	const Ref<ShaderInclude> include = in_resource;
	if (include.is_valid()) {
		out_text = include->get_code();
		return true;
	}
	const Ref<Shader> shader = in_resource;
	if (shader.is_valid()) {
		out_text = shader->get_code();
		return true;
	}
	return false;
}

} // namespace

void ScriptEditorBase::register_members() {
	ADD_SIGNAL(MethodInfo("name_changed"));

	// First use in TextEditorBase.
	ADD_SIGNAL(MethodInfo("_validation_updated"));
	ClassRegistry::bind_method(D_METHOD("add_syntax_highlighter", "highlighter"), &ScriptEditorBase::add_syntax_highlighter);
	ClassRegistry::bind_method(D_METHOD("get_base_editor"), &ScriptEditorBase::get_base_editor);

	// First use in ScriptTextEditor.
	ADD_SIGNAL(MethodInfo("_request_save_new_history", PropertyInfo(Variant::DICTIONARY, "state")));
	ADD_SIGNAL(MethodInfo("_request_save_previous_state", PropertyInfo(Variant::DICTIONARY, "state")));
	ADD_SIGNAL(MethodInfo("request_help", PropertyInfo(Variant::STRING, "topic")));
	ADD_SIGNAL(MethodInfo("request_open_script_at_line", PropertyInfo(Variant::OBJECT, "script"), PropertyInfo(Variant::INT, "line")));
	ADD_SIGNAL(MethodInfo("go_to_help", PropertyInfo(Variant::STRING, "what")));
	ADD_SIGNAL(MethodInfo("go_to_method", PropertyInfo(Variant::OBJECT, "script"), PropertyInfo(Variant::STRING, "method")));
}

String ScriptEditorBase::get_document_name() const {
	const String file_name = edited_res->get_path().get_file();
	// A new built-in text file has no path until its scene is saved.
	if (file_name.is_empty()) {
		return TTR("[unsaved]");
	}
	const String custom_name = edited_res->get_name();
	if (!edited_res->is_built_in() || custom_name.is_empty()) {
		return file_name;
	}
	// A built-in file with its own name shows it first: `ResourceName (scene_file.oscn)`.
	return vformat("%s (%s)", custom_name, file_name.get_slice("::", 0));
}

Ref<Texture2D> ScriptEditorBase::get_theme_icon() {
	return EditorNode::get_singleton()->get_object_icon(edited_res.ptr());
}

void ScriptEditorBase::tag_saved_version() {
	edited_file_data.last_modified_time = FileAccess::get_modified_time(edited_file_data.path);
}

TextEditorBase::TextEditorBase() {
	code_editor = heap_new(CodeTextEditor);
	code_editor->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	code_editor->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	CodeEdit *text = code_editor->get_text_editor();
	text->set_context_menu_enabled(false);
	text->connect(SCENE_NAME(gui_input), member_callable(this, &TextEditorBase::_text_edit_gui_input));
	text->connect(SCENE_NAME(text_changed), member_callable(this, &TextEditorBase::_saved_update));

	code_editor->connect("validate_script", member_callable(this, &TextEditorBase::_validate_script));
	code_editor->connect("load_theme_settings", member_callable(this, &TextEditorBase::_load_theme_settings));
	code_editor->connect("show_goto_popup", member_callable(this, &TextEditorBase::_edit_option).bind(SEARCH_GOTO_LINE));
	code_editor->connect("_request_save_new_history", member_callable(this, &TextEditorBase::_emit_request_save_new_history));

	context_menu = heap_new(PopupMenu);
	context_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &TextEditorBase::_edit_option));
	add_child(context_menu);

	goto_line_popup = heap_new(GotoLinePopup);
	add_child(goto_line_popup);

	// The menu lists highlighters in this order, and a new document starts with plain text.
	Ref<EditorPlainTextSyntaxHighlighter> plain;
	plain.instantiate();
	add_syntax_highlighter(plain);
	Ref<EditorStandardSyntaxHighlighter> standard;
	standard.instantiate();
	add_syntax_highlighter(standard);
	set_syntax_highlighter(plain);

	update_settings();
}

void TextEditorBase::add_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {
	RETURN_IF(in_highlighter.is_null());

	highlighters.push_back(in_highlighter);
}

void TextEditorBase::set_syntax_highlighter(Ref<EditorSyntaxHighlighter> in_highlighter) {
	RETURN_IF(in_highlighter.is_null());

	in_highlighter->_set_edited_resource(edited_res);
	code_editor->get_text_editor()->set_syntax_highlighter(in_highlighter);
}

void TextEditorBase::_restore_highlighter(const String &in_name) {
	for (const Ref<EditorSyntaxHighlighter> &highlighter : highlighters) {
		if (highlighter->_get_name() == in_name) {
			set_syntax_highlighter(highlighter);
			return;
		}
	}
}

void TextEditorBase::set_edited_resource(const Ref<Resource> &in_res) {
	RETURN_IF(edited_res.is_valid());
	RETURN_IF(in_res.is_null());

	edited_res = in_res;

	// Code documents are filled by their own editor. Everything else starts empty.
	String contents;
	read_plain_document_text(edited_res, contents);

	CodeEdit *text = code_editor->get_text_editor();
	text->set_text(contents);
	text->clear_undo_history();
	text->tag_saved_version();

	code_editor->update_line_and_column();
}

void TextEditorBase::reload_text() {
	RETURN_IF(edited_res.is_null());

	CodeEdit *text = code_editor->get_text_editor();
	const int caret_line = text->get_caret_line();
	const int caret_column = text->get_caret_column();
	const int horizontal_scroll = text->get_h_scroll();
	const int vertical_scroll = text->get_v_scroll();

	String contents;
	if (read_plain_document_text(edited_res, contents) || read_code_document_text(edited_res, contents)) {
		text->set_text(contents);
	}

	text->set_caret_line(caret_line);
	text->set_caret_column(caret_column);
	text->set_h_scroll(horizontal_scroll);
	text->set_v_scroll(vertical_scroll);

	text->tag_saved_version();
	_saved_update();

	code_editor->update_line_and_column();
	if (editor_enabled) {
		_validate_script();
	}
}

void TextEditorBase::enable_editor() {
	if (editor_enabled) {
		return;
	}
	editor_enabled = true;
	_load_theme_settings();
	_validate_script();
}

void TextEditorBase::_load_theme_settings() {
	code_editor->get_text_editor()->get_syntax_highlighter()->update_cache();
}

void TextEditorBase::validate_script() {
	code_editor->validate_script();
}

void TextEditorBase::_validate_script() {
	emit_signal(CACHED_NAME("_validation_updated"));
}

bool TextEditorBase::is_unsaved() {
	const CodeEdit *text = code_editor->get_text_editor();
	// A resource without a path only exists in memory.
	return text->get_version() != text->get_saved_version() || edited_res->get_path().is_empty();
}

void TextEditorBase::tag_saved_version() {
	code_editor->get_text_editor()->tag_saved_version();
	ScriptEditorBase::tag_saved_version();
	_saved_update();
}

void TextEditorBase::_saved_update() {
	const bool unsaved = is_unsaved();
	if (was_unsaved != unsaved) {
		was_unsaved = unsaved;
		emit_signal(CACHED_NAME("name_changed"));
	}
}

void TextEditorBase::set_edit_state(const Variant &in_state_arg, bool in_grab_focus) {
	code_editor->set_edit_state(in_state_arg);

	const Dictionary state = in_state_arg;
	if (state.has("row")) {
		previous_history_line = state["row"];
	}
	if (state.has("syntax_highlighter")) {
		_restore_highlighter(state["syntax_highlighter"]);
	}

	if (in_grab_focus) {
		ensure_focus();
	}
}

void TextEditorBase::_emit_history_state(const StringName &in_signal) {
	Dictionary state = get_navigation_state();
	state["ensure_caret_visible"] = true;
	previous_history_line = state["row"];
	emit_signal(in_signal, state);
}

void TextEditorBase::_emit_request_save_new_history() {
	_emit_history_state(CACHED_NAME("_request_save_new_history"));
}

void TextEditorBase::_emit_request_save_previous_state() {
	_emit_history_state(CACHED_NAME("_request_save_previous_state"));
}

void TextEditorBase::set_tooltip_request_func(const Callable &in_toolip_callback) {
	// The callback gets this editor as its last argument.
	const Variant self = this;
	const Variant *bound[] = { &self };
	code_editor->get_text_editor()->set_tooltip_request_func(in_toolip_callback.bindp(bound, 1));
}
