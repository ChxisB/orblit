/**************************************************************************/
/*  script_editor_plugin.cpp                                              */

#include "script_editor_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/doc/editor_help_search.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/script/find_in_files.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_editor_rules.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_editor_plugin.h"
#include "editor/shader/shader_text_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/line_edit.h"

void ScriptEditor::_notification(int in_what) {
	const bool settings_changed = in_what == EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED && EditorSettings::get_singleton()->check_changed_settings_in_group("text_editor");
	if (in_what == NOTIFICATION_START || settings_changed) {
		_apply_editor_settings();
	}
}

bool ScriptEditor::should_use_external_editor(const Ref<Script> &in_for_script) {
	const bool has_script = in_for_script.is_valid();
	const bool external = external_editor_active || (has_script && in_for_script->get_language()->overrides_external_editor());
	// A built-in script lives in its scene and never goes to an external editor.
	return external && !(has_script && in_for_script->is_built_in());
}

void ScriptEditor::focus_editor() {
	EditorDockManager::get_singleton()->force_focus_dock(this);
}

void ScriptEditor::focus_script_editor(const Ref<Resource> &in_for_resource) {
	if (should_use_external_editor(in_for_resource)) {
		return;
	}
	focus_editor();
}

void ScriptEditor::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	static const char *const margin_names[] = { "margin_left", "margin_right", "margin_bottom" };
	const bool floating = in_layout == DOCK_LAYOUT_FLOATING;
	const int margin = floating ? 0 : EDSCALE_RND(EditorNode::get_singleton()->get_editor_theme()->get_constant("base_margin", EditorStringName(Editor)));

	begin_bulk_theme_override();
	for (const char *name : margin_names) {
		if (floating) {
			remove_theme_constant_override(name);
		} else {
			add_theme_constant_override(name, margin);
		}
	}
	end_bulk_theme_override();
}

void ScriptEditor::_update_margins() {
	update_layout(get_current_layout(), get_current_slot());
}

void ScriptEditor::_apply_editor_settings() {
	set_allow_switch_screen(!bool(GET_EDITOR_SETTING("text_editor/behavior/navigation/stay_in_script_editor_on_node_selected")));
	external_editor_active = GET_EDITOR_SETTING("text_editor/external/use_external_editor");
}

// Returns false when the file is neither a shader nor a script, so the caller falls back to a text file.
bool ScriptEditor::_show_resource_hit(const String &in_path, int in_line, int in_begin, int in_end) {
	if (!ResourceLoader::exists(in_path)) {
		return false;
	}
	const Ref<Resource> resource = ResourceLoader::load(in_path);

	if (in_path.has_extension("oshader") || in_path.has_extension("oshaderinc")) {
		ShaderEditorPlugin *shader_plugin = Object::cast_to<ShaderEditorPlugin>(EditorNode::get_editor_data().get_editor_by_name("Shader"));
		shader_plugin->edit(resource.ptr());
		shader_plugin->set_current();
		ScriptEditorBase *shown = shader_plugin->get_shader_container()->get_resource_editor(resource);
		if (ShaderTextEditor *shader_text = Object::cast_to<ShaderTextEditor>(shown)) {
			shader_text->goto_line_selection(in_line - 1, in_begin, in_end);
		}
		return true;
	}

	const Ref<Script> script = resource;
	const Ref<JSON> json = resource;
	if (script.is_null() && json.is_null()) {
		return false;
	}
	edit(script);
	if (ScriptTextEditor *script_text = Object::cast_to<ScriptTextEditor>(get_current_editor())) {
		focus_script_editor(resource);
		script_text->goto_line_selection(in_line - 1, in_begin, in_end);
	}
	return true;
}

void ScriptEditor::_on_find_in_files_result_selected(const String &in_path, int in_line_number, int in_begin, int in_end_arg) {
	ScriptEditorNavigationMarker *marker = ScriptEditorNavigationMarker::get_singleton();
	marker->locate_begin();
	if (!_show_resource_hit(in_path, in_line_number, in_begin, in_end_arg)) {
		// Anything else opens as a plain text file.
		const Ref<Resource> text_file = script_container->open_file(in_path);
		TextEditor *text_tab = text_file.is_valid() ? Object::cast_to<TextEditor>(get_current_editor()) : nullptr;
		if (text_tab) {
			text_tab->goto_line_selection(in_line_number - 1, in_begin, in_end_arg);
		}
	}
	marker->locate_end();
}

void ScriptEditor::_goto_line(int in_line) {
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(get_current_editor());
	if (!text_tab) {
		return;
	}
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	text_tab->goto_line(in_line);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

TypedArray<ScriptEditorBase> ScriptEditor::_get_open_script_editors() const {
	TypedArray<ScriptEditorBase> result;
	for (Control *tab : script_container->get_all_editors()) {
		if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(tab)) {
			result.push_back(script_tab);
		}
	}
	return result;
}

Ref<Script> ScriptEditor::_get_current_script() {
	ScriptEditorBase *current = get_current_editor();
	if (!current) {
		return nullptr;
	}
	const Ref<Script> script = current->get_edited_resource();
	return script.is_valid() ? script : nullptr;
}

TypedArray<Script> ScriptEditor::_get_open_scripts() const {
	TypedArray<Script> result;
	for (const Ref<Script> &script : get_open_scripts()) {
		result.push_back(script);
	}
	return result;
}

void ScriptEditor::set_scene_root_script(const Ref<Script> &in_script) {
	if (in_script.is_null() || should_use_external_editor(in_script)) {
		return;
	}
	if (GET_EDITOR_SETTING("text_editor/behavior/files/open_dominant_script_on_scene_change")) {
		edit(in_script);
	}
}

void ScriptEditor::notify_script_close(const Ref<Script> &in_script) {
	emit_signal(CACHED_NAME("script_close"), in_script);
}

void ScriptEditor::notify_script_changed(const Ref<Script> &in_script) {
	emit_signal(CACHED_NAME("editor_script_changed"), in_script);
}

void ScriptEditor::open_help_search_dialog(const String &in_search_text) {
	help_search_dialog->popup_dialog(in_search_text);
}

void ScriptEditor::rename_symbol(const String &in_symbol, const EditorLanguage::LookupResult &in_lookup) {
	FindInFilesContainer *container = FindInFiles::get_singleton()->get_container();
	container->create_rename_control(in_symbol, in_lookup);
	EditorDockManager::get_singleton()->focus_dock(container);

	// The focus and the selection wait one frame, until the new control is in place.
	LineEdit *name_edit = container->get_search_control()->get_rename_line_edit();
	member_callable((Control *)name_edit, &Control::grab_focus).call_deferred(false);
	member_callable(name_edit, &LineEdit::select_all).call_deferred();
}

void ScriptEditor::register_members() {
	// Tabs and what they edit.
	ClassRegistry::bind_method("get_current_editor", &ScriptEditor::get_current_editor);
	ClassRegistry::bind_method("get_open_script_editors", &ScriptEditor::_get_open_script_editors);
	// Breakpoints are listed as "path:line" strings.
	ClassRegistry::bind_method("get_breakpoints", &ScriptEditor::_get_breakpoints);

	// Plugins add highlighters for their own file types.
	ClassRegistry::bind_method(D_METHOD("register_syntax_highlighter", "syntax_highlighter"), &ScriptEditor::register_syntax_highlighter);
	ClassRegistry::bind_method(D_METHOD("unregister_syntax_highlighter", "syntax_highlighter"), &ScriptEditor::unregister_syntax_highlighter);

	// Moving around and opening scripts.
	ClassRegistry::bind_method(D_METHOD("goto_line", "line_number"), &ScriptEditor::_goto_line);
	ClassRegistry::bind_method(D_METHOD("get_current_script"), &ScriptEditor::_get_current_script);
	// The open scripts come in tab order.
	ClassRegistry::bind_method(D_METHOD("get_open_scripts"), &ScriptEditor::_get_open_scripts);
	// Plugins can start a new script with this dialog.
	ClassRegistry::bind_method(D_METHOD("open_script_create_dialog", "base_name", "base_path"), &ScriptEditor::open_script_create_dialog);
	ClassRegistry::bind_method(D_METHOD("reload_open_files"), &ScriptEditor::reload_open_files);

	// Documentation of script classes.
	ClassRegistry::bind_method(D_METHOD("goto_help", "topic"), &ScriptEditor::goto_help);
	ClassRegistry::bind_method(D_METHOD("update_docs_from_script", "script"), &ScriptEditor::update_docs_from_script);
	// Clearing removes the docs of a script that goes away.
	ClassRegistry::bind_method(D_METHOD("clear_docs_from_script", "script"), &ScriptEditor::clear_docs_from_script);

	// Saving and closing.
	ClassRegistry::bind_method(D_METHOD("get_unsaved_files"), &ScriptEditor::get_unsaved_files);
	ClassRegistry::bind_method(D_METHOD("save_all_scripts"), &ScriptEditor::save_all_scripts);
	// Closing a file drops its unsaved edits.
	ClassRegistry::bind_method(D_METHOD("close_file", "path"), &ScriptEditor::close_file);

	// Both signals carry the script that changed or closed.
	ADD_SIGNAL(MethodInfo("editor_script_changed", PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("script_close", PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name())));
}

ScriptEditor::ScriptEditor() {
	script_editor = this;

	script_container = heap_new(DocumentEditorContainer(true, "ScriptEditor", "script_editor_cache.cfg"));
	script_container->set_handled_resource_types({ "Script", "JSON" });
	add_child(script_container);
	connect("_focused", member_callable(script_container, &DocumentEditorContainer::focus_active_editor));

	help_search_dialog = heap_new(EditorHelpSearch);
	add_child(help_search_dialog);
	help_search_dialog->connect("go_to_help", member_callable(script_container, &DocumentEditorContainer::goto_help));

	FindInFilesContainer *find_container = FindInFiles::get_singleton()->get_container();
	find_container->connect("result_selected", member_callable(this, &ScriptEditor::_on_find_in_files_result_selected));
	find_container->connect("files_modified", member_callable(script_container, &DocumentEditorContainer::reload_open_files));

	EditorNode::get_singleton()->get_gui_base()->connect(SCENE_NAME(theme_changed), member_callable(this, &ScriptEditor::_update_margins));
}

ScriptEditor::~ScriptEditor() {
	ScriptEditorNavigationMarker::release_singleton();
}

void ScriptEditorPlugin::shortcut_input(const Ref<InputEvent> &in_event) {
	if (in_event.is_null() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}
	if (make_floating_shortcut.is_valid() && make_floating_shortcut->matches_event(in_event)) {
		script_editor->make_floating();
	}
}

bool ScriptEditorPlugin::open_in_external_editor(const String &in_path, int in_line, int in_col, bool in_ignore_project) {
	const String program = GET_EDITOR_SETTING("text_editor/external/exec_path");
	if (program.is_empty()) {
		return false;
	}

	String flags = GET_EDITOR_SETTING("text_editor/external/exec_flags");
	List<String> args;
	bool has_file_flag = false;
	if (!flags.is_empty()) {
		flags = flags.replacen("{line}", itos(MAX(in_line + 1, 1)));
		flags = flags.replacen("{col}", itos(in_col + 1));
		flags = flags.strip_edges().replace("\\\\", "\\");
		const String project_dir = in_ignore_project ? String() : ProjectSettings::get_singleton()->get_resource_path();
		args = ScriptEditorRules::expand_external_editor_flags(flags, in_path, project_dir, &has_file_flag);
	}

	// Without a {file} flag the path goes last, because most editors take it as their argument.
	if (!has_file_flag) {
		args.push_back(in_path);
	}
	return OS::get_singleton()->create_process(program, args) == OK;
}

void ScriptEditorPlugin::edit(Object *in_object) {
	if (!in_object) {
		return;
	}

	if (Script *script = Object::cast_to<Script>(in_object)) {
		const bool built_in = script->is_built_in();
		const String scene_path = script->get_path().get_slice("::", 0);
		// The main screen follows only when the in-engine editor shows the script.
		if (!built_in && (bool(GET_EDITOR_SETTING("text_editor/external/use_external_editor")) || script->get_language()->overrides_external_editor())) {
			skip_visible = true;
		} else if (built_in && !scene_path.is_empty()) {
			EditorNode::get_singleton()->load_scene_or_resource(scene_path, false, false);
		}
		script_editor->edit(script);
		return;
	}
	if (Object::cast_to<JSON>(in_object) || Object::cast_to<TextFile>(in_object)) {
		script_editor->edit(Object::cast_to<Resource>(in_object));
	}
}

bool ScriptEditorPlugin::handles(Object *in_object) const {
	if (Object::cast_to<Script>(in_object) || Object::cast_to<TextFile>(in_object)) {
		return true;
	}
	// Only files named .json open here, so a JSON resource file is not mistaken for one.
	const JSON *json = Object::cast_to<JSON>(in_object);
	if (json && json->get_path().get_extension().to_lower() == "json") {
		return true;
	}
	return in_object->is_class("Script");
}

void ScriptEditorPlugin::make_visible(bool in_visible) {
	if (!in_visible) {
		return;
	}
	if (skip_visible) {
		skip_visible = false;
		return;
	}
	script_editor->focus_editor();
	script_editor->get_script_container()->ensure_select_current();
}

String ScriptEditorPlugin::get_unsaved_status(const String &in_for_scene) const {
	const PackedStringArray unsaved_scripts = script_editor->get_script_container()->get_unsaved_scripts();
	if (unsaved_scripts.is_empty()) {
		return String();
	}

	PackedStringArray lines;
	if (in_for_scene.is_empty()) {
		lines.push_back(TTR("Save changes to the following file(s) before quitting?"));
		lines.append_array(unsaved_scripts);
		return String("\n").join(lines);
	}

	// For one scene only its built-in scripts count, and their names carry the scene file.
	const String scene_file = in_for_scene.get_file();
	PackedStringArray built_in_names;
	for (const String &name : unsaved_scripts) {
		if (!name.is_resource_file() && name.contains(scene_file)) {
			built_in_names.append(name);
		}
	}
	if (built_in_names.is_empty()) {
		return String();
	}
	lines.push_back(TTR("There are unsaved changes in the following built-in resource(s)"));
	lines.append_array(built_in_names);
	return String("\n").join(lines);
}

void ScriptEditorPlugin::save_external_data() {
	if (!EditorNode::get_singleton()->is_exiting()) {
		script_editor->save_all_scripts();
	}
}

void ScriptEditorPlugin::set_window_layout(Ref<ConfigFile> in_layout) {
	if (bool(GET_EDITOR_SETTING("text_editor/behavior/files/restore_scripts_on_load"))) {
		script_editor->get_script_container()->set_window_layout(in_layout);
	}
}

void ScriptEditorPlugin::get_window_layout(Ref<ConfigFile> in_layout) {
	script_editor->get_script_container()->get_window_layout(in_layout);
}

ScriptEditorPlugin::ScriptEditorPlugin() {
	script_editor_plugin = this;

	struct ShortcutRow {
		const char *path;
		const char *label;
		Key keycode;
	};
	static const ShortcutRow rows[] = {
		{ "script_editor/reopen_closed_script", TTRC("Reopen Closed Script"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::T },
		{ "script_editor/clear_recent", TTRC("Clear Recent Scripts"), Key::NONE },
		{ "script_text_editor/convert_to_uppercase", TTRC("Uppercase"), KeyModifierMask::SHIFT | Key::F4 },
		{ "script_text_editor/convert_to_lowercase", TTRC("Lowercase"), KeyModifierMask::SHIFT | Key::F5 },
		{ "script_text_editor/capitalize", TTRC("Capitalize"), KeyModifierMask::SHIFT | Key::F6 },
	};
	for (const ShortcutRow &row : rows) {
		ED_SHORTCUT(row.path, row.label, row.keycode);
	}

	make_floating_shortcut = ED_SHORTCUT_AND_COMMAND("script_editor/make_floating", TTRC("Make Floating"));
	set_shortcut_input_enabled(true);

	heap_new(FindInFiles);

	script_editor = heap_new(ScriptEditor);
	script_editor->set_name(TTRC("Script"));
	script_editor->set_icon_name("Script");
	script_editor->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN | EditorDock::DOCK_LAYOUT_FLOATING);
	script_editor->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	script_editor->set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_script"));

	EditorDockManager::get_singleton()->add_dock(script_editor);
	ScriptSystem::set_reload_scripts_on_save(GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_and_parse_scripts_on_save"));
}

ScriptEditorPlugin::~ScriptEditorPlugin() {
	heap_delete(FindInFiles::get_singleton());
}
