/**************************************************************************/
/*  document_editor_container_save.cpp                                    */

#include "script_editor_plugin.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

namespace {

template <typename Describe>
PackedStringArray list_unsaved_tabs(const TabContainer *in_tabs, Describe in_describe) {
	PackedStringArray names;
	for (int tab = 0; tab < in_tabs->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(in_tabs->get_tab_control(tab));
		if (script_tab && script_tab->is_unsaved()) {
			names.append(in_describe(script_tab));
		}
	}
	return names;
}

void import_text_editor_theme(const String &in_file) {
	EditorToaster *toaster = EditorToaster::get_singleton();
	if (in_file.get_extension() != "tet") {
		toaster->popup_str(TTR("Importing theme failed. File is not a text editor theme file (.tet)."), EditorToaster::SEVERITY_ERROR);
		return;
	}
	const String theme_name = in_file.get_file().get_basename();
	if (EditorSettings::is_default_text_editor_theme(theme_name.to_lower())) {
		toaster->popup_str(TTR("Importing theme failed. File name cannot be 'Default', 'Custom', or 'Orblit 2'."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	const String themes_dir = EditorPaths::get_singleton()->get_text_editor_themes_dir();
	const Ref<DirAccess> dir = DirAccess::open(themes_dir);
	if (dir.is_null() || dir->copy(in_file, themes_dir.path_join(in_file.get_file())) != OK) {
		toaster->popup_str(TTR("Importing theme failed. Failed to copy theme file."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	EditorSettings *settings = EditorSettings::get_singleton();
	settings->update_text_editor_themes_list();
	settings->set_manually("text_editor/theme/color_theme", theme_name, true);
	settings->notify_changes();
}

void save_text_editor_theme_as(const String &in_file) {
	const String file = in_file.get_extension() == "tet" ? in_file : in_file + ".tet";
	const String theme_name = file.get_file().get_basename();
	if (EditorSettings::is_default_text_editor_theme(theme_name.to_lower())) {
		EditorToaster::get_singleton()->popup_str(TTR("Saving theme failed. File name cannot be 'Default', 'Custom', or 'Orblit 2'."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	EditorSettings *settings = EditorSettings::get_singleton();
	const Ref<ConfigFile> theme_file = heap_new(ConfigFile);
	// The keys of the built-in theme say which settings belong in a theme file.
	HashMap<StringName, Color> theme_keys = EditorSettings::get_orblit2_text_editor_theme();
	theme_keys.sort();
	for (const KeyValue<StringName, Color> &entry : theme_keys) {
		const Color stored = settings->get_setting(entry.key);
		theme_file->set_value("color_theme", entry.key.string().replace("text_editor/theme/highlighting/", ""), stored.to_html());
	}
	if (theme_file->save(file) != OK) {
		EditorToaster::get_singleton()->popup_str(TTR("Saving theme failed."), EditorToaster::SEVERITY_ERROR);
		return;
	}

	settings->update_text_editor_themes_list();
	// A theme saved into the themes folder is already active, so no signal or notify is needed.
	if (in_file.get_base_dir() == EditorPaths::get_singleton()->get_text_editor_themes_dir()) {
		settings->set_manually("text_editor/theme/color_theme", theme_name, false);
	}
}

} // namespace

ScriptEditorBase *DocumentEditorContainer::_script_tab_at(int in_index) const {
	return Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(in_index));
}

void DocumentEditorContainer::_resave_scripts(const String &in_str) {
	apply_scripts();

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> resource = script_tab->get_edited_resource();
		if (resource->is_built_in()) {
			continue;
		}

		_auto_format_text(script_tab);

		const Ref<TextFile> text_file = resource;
		if (text_file.is_valid()) {
			// The pass stops at the first text file and leaves it without a saved mark.
			script_tab->apply_code();
			_save_text_file(text_file, text_file->get_path());
			break;
		}
		EditorNode::get_singleton()->save_resource(resource);
		script_tab->tag_saved_version();
	}

	disk_changed->hide();
}

void DocumentEditorContainer::_res_saved_callback(const Ref<Resource> &in_res) {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab || script_tab->get_edited_resource() != in_res) {
			continue;
		}
		script_tab->tag_saved_version();
		// Whoever saved it, the file now matches the tab, so there is no change on disk to ask about.
		script_tab->edited_file_data.last_modified_time = FileAccess::get_modified_time(in_res->get_path());
	}

	// A saved resource can hold built-in scripts.
	if (in_res.is_valid()) {
		_mark_built_in_scripts_as_saved(in_res->get_path());
	}

	_update_filenames();
	const Ref<Script> script = in_res;
	if (script.is_valid()) {
		trigger_live_script_reload(script->get_path());
	}
}

void DocumentEditorContainer::_scene_saved_callback(const String &in_path) {
	// Saving a scene also saves the scripts built into it.
	_mark_built_in_scripts_as_saved(in_path);
}

void DocumentEditorContainer::_mark_built_in_scripts_as_saved(const String &in_parent_path) {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> resource = script_tab->get_edited_resource();
		const bool in_saved_scene = resource->is_built_in() && resource->get_path().get_slice("::", 0) == in_parent_path;
		if (!in_saved_scene) {
			continue;
		}
		script_tab->tag_saved_version();

		const Ref<Script> script = resource;
		if (script.is_null()) {
			continue;
		}
		trigger_live_script_reload(script->get_path());
		clear_docs_from_script(script);
		ScriptLanguage *language = script->get_language();
		if (script->is_tool()) {
			language->reload_tool_script(resource);
		} else {
			language->reload_scripts({ script });
		}
		update_docs_from_script(script);
	}
}

PackedStringArray DocumentEditorContainer::get_unsaved_scripts() const {
	return list_unsaved_tabs(tab_container, [](ScriptEditorBase *in_tab) { return in_tab->get_document_name(); });
}

PackedStringArray DocumentEditorContainer::get_unsaved_files() const {
	return list_unsaved_tabs(tab_container, [](ScriptEditorBase *in_tab) { return in_tab->get_edited_resource()->get_path(); });
}

void DocumentEditorContainer::_auto_format_text(ScriptEditorBase *in_seb) {
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(in_seb);
	if (!text_tab) {
		return;
	}
	if (trim_trailing_whitespace_on_save) {
		text_tab->trim_trailing_whitespace();
	}
	if (trim_final_newlines_on_save) {
		text_tab->trim_final_newlines();
	}
	if (convert_indent_on_save) {
		text_tab->convert_indent();
	}
}

void DocumentEditorContainer::save_current_script() {
	ScriptEditorBase *active = _get_current_editor();
	const bool nothing_to_save = !active || !active->is_unsaved();
	if (nothing_to_save || _test_script_times_on_disk()) {
		return;
	}

	_auto_format_text(active);

	const Ref<Resource> resource = active->get_edited_resource();
	const Ref<TextFile> text_file = resource;
	if (text_file.is_valid()) {
		active->apply_code();
		_save_text_file(text_file, text_file->get_path());
		return;
	}

	const Ref<Script> script = resource;
	if (script.is_valid()) {
		clear_docs_from_script(script);
	}
	EditorNode::get_singleton()->save_resource(resource);
	if (script.is_valid()) {
		update_docs_from_script(script);
	}
}

void DocumentEditorContainer::save_current_script_as() {
	_menu_option(FILE_MENU_SAVE_AS);
}

// Saves one unsaved tab. A built-in script is saved with its scene, so only the scene path is collected.
void DocumentEditorContainer::_save_tab_resource(ScriptEditorBase *in_tab, HashSet<String> &out_scenes) {
	const Ref<Resource> resource = in_tab->get_edited_resource();
	if (resource.is_valid()) {
		in_tab->apply_code();
	}

	const Ref<Script> script = resource;
	if (script.is_valid()) {
		clear_docs_from_script(script);
	}

	if (resource->is_built_in()) {
		const String scene_path = resource->get_path().get_slice("::", 0);
		if (!scene_path.is_empty()) {
			out_scenes.insert(scene_path);
		}
	} else {
		const Ref<TextFile> text_file = resource;
		if (text_file.is_valid()) {
			_save_text_file(text_file, text_file->get_path());
			return;
		}
		EditorNode::get_singleton()->save_resource(resource);
	}

	if (script.is_valid()) {
		update_docs_from_script(script);
	}
}

void DocumentEditorContainer::save_all_scripts() {
	HashSet<String> scenes_to_save;
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		_auto_format_text(script_tab);
		if (script_tab->is_unsaved()) {
			_save_tab_resource(script_tab, scenes_to_save);
		}
	}

	if (!scenes_to_save.is_empty()) {
		EditorNode::get_singleton()->save_scene_list(scenes_to_save);
	}
	_update_filenames();
}

void DocumentEditorContainer::update_script_times() {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (ScriptEditorBase *script_tab = _script_tab_at(tab)) {
			script_tab->edited_file_data.last_modified_time = FileAccess::get_modified_time(script_tab->edited_file_data.path);
		}
	}
}

void DocumentEditorContainer::apply_scripts() const {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(script_tab)) {
			text_tab->insert_final_newline();
		}
		script_tab->apply_code();
	}
}

void DocumentEditorContainer::_save_editor_state(ScriptEditorBase *in_editor_arg) {
	if (restoring_layout) {
		return;
	}
	const String path = in_editor_arg->get_edited_resource()->get_path();
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(in_editor_arg);
	// The cache file itself is written later, when the editor layout is saved.
	if (!path.is_empty() && text_tab) {
		script_editor_cache->set_value(path, "state", text_tab->get_edit_state());
	}
}

void DocumentEditorContainer::_save_layout() {
	if (!restoring_layout) {
		EditorNode::get_singleton()->save_editor_layout_delayed();
	}
}

Ref<TextFile> DocumentEditorContainer::_load_text_file(const String &in_path, Error *out_error_arg) const {
	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CANT_OPEN;
	}

	const String local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	const String remapped_path = ResourceLoader::path_remap(local_path);

	// A file that is already open keeps its resource, so it never opens twice as an unsaved tab.
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab || script_tab->edited_file_data.path != local_path) {
			continue;
		}
		const Ref<TextFile> already_open = script_tab->get_edited_resource();
		if (already_open.is_valid()) {
			if (out_error_arg) {
				*out_error_arg = OK;
			}
			return already_open;
		}
	}

	Ref<TextFile> loaded;
	loaded.instantiate();
	const Error load_error = loaded->load_text(remapped_path);
	RETURN_VALUE_IF_MSG(load_error != OK, Ref<Resource>(), "Cannot load text file '" + remapped_path + "'.");

	loaded->set_file_path(local_path);
	loaded->set_path(local_path, true);
	if (ResourceLoader::get_timestamp_on_load()) {
		loaded->set_last_modified_time(FileAccess::get_modified_time(remapped_path));
	}
	if (out_error_arg) {
		*out_error_arg = OK;
	}
	return loaded;
}

Error DocumentEditorContainer::_save_text_file(Ref<TextFile> in_text_file, const String &in_path) {
	if (in_text_file.is_null()) {
		return ERR_INVALID_PARAMETER;
	}

	Error open_error;
	{
		Ref<FileAccess> target = FileAccess::open(in_path, FileAccess::WRITE, &open_error);
		RETURN_VALUE_IF_MSG(open_error, open_error, "Cannot save text file '" + in_path + "'.");

		target->store_string(in_text_file->get_text());
		const Error write_error = target->get_error();
		if (write_error != OK && write_error != ERR_FILE_EOF) {
			return ERR_CANT_CREATE;
		}
	}

	if (ResourceSaver::get_timestamp_on_save()) {
		in_text_file->set_last_modified_time(FileAccess::get_modified_time(in_path));
	}
	EditorFileSystem::get_singleton()->update_file(in_path);

	_res_saved_callback(in_text_file);
	return OK;
}

void DocumentEditorContainer::_file_dialog_action(const String &in_file) {
	switch (file_dialog_option) {
		case FILE_MENU_NEW_TEXTFILE: {
			Error create_error;
			{
				// Opening for write creates the empty file. The handle closes at the end of the block.
				Ref<FileAccess> created = FileAccess::open(in_file, FileAccess::WRITE, &create_error);
			}
			if (create_error) {
				EditorNode::get_singleton()->show_warning(TTR("Error writing TextFile:") + "\n" + in_file, TTR("Error!"));
				break;
			}
			_register_text_file(in_file);
			open_file(in_file);
		} break;
		case FILE_MENU_OPEN: {
			open_file(in_file);
		} break;
		case FILE_MENU_SAVE_AS: {
			ScriptEditorBase *active = _get_current_editor();
			if (!active) {
				break;
			}
			const Ref<Resource> resource = active->get_edited_resource();
			const String local_path = ProjectSettings::get_singleton()->localize_path(in_file);
			if (_save_text_file(resource, local_path) != OK) {
				EditorNode::get_singleton()->show_warning(TTR("Error saving file!"));
				// The dialog choice stays, so the user can pick another place.
				return;
			}
			resource->set_path(local_path);
			_update_filenames();
		} break;
		case THEME_SAVE_AS: {
			save_text_editor_theme_as(in_file);
		} break;
		case THEME_IMPORT: {
			import_text_editor_theme(in_file);
		} break;
	}
	file_dialog_option = -1;
}

bool DocumentEditorContainer::_script_exists(const String &in_path) const {
	if (in_path.is_empty()) {
		return false;
	}
	return FileAccess::exists(in_path.is_resource_file() ? in_path : in_path.get_slice("::", 0));
}

Dictionary DocumentEditorContainer::get_context_data(Control *in_tab_control) {
	Ref<Resource> selected;
	String path;
	if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(in_tab_control)) {
		selected = script_tab->get_edited_resource();
		if (selected.is_valid()) {
			path = selected->get_path();
		}
	} else if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(in_tab_control)) {
		path = "help:" + help_tab->get_class().unquote();
	}

	EditorContextMenuPlugin::OptionsData data;
	data["selected_resource"] = selected;
	data["path"] = path;
	return data;
}

List<String> DocumentEditorContainer::_get_recognized_extensions() {
	List<String> extensions;
	for (const String &type : handled_resource_types) {
		ResourceLoader::get_recognized_extensions_for_type(type, &extensions);
	}
	return extensions;
}
