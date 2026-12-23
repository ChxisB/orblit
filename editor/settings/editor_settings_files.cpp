/**************************************************************************/
/*  editor_settings_files.cpp                                             */

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_rules.h"
#include "scene/ui/file_dialog.h"

namespace {

// The project manager keeps its lists with the editor settings. A project keeps its own.
String get_list_dir() {
	EditorPaths *paths = EditorPaths::get_singleton();
	return Engine::get_singleton()->is_project_manager_hint() ? paths->get_config_dir() : paths->get_project_settings_dir();
}

String get_favorites_path() {
	return get_list_dir().path_join(Engine::get_singleton()->is_project_manager_hint() ? "favorite_dirs" : "favorites");
}

void store_lines(const String &in_path, const Vector<String> &in_lines) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return;
	}
	for (const String &line : in_lines) {
		file->store_line(line);
	}
}

// A blank line ends the list.
void load_lines(const String &in_path, Vector<String> &out_lines) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	if (file.is_null()) {
		return;
	}
	String line = file->get_line().strip_edges();
	while (!line.is_empty()) {
		out_lines.push_back(line);
		line = file->get_line().strip_edges();
	}
}

// Only the types and scripts that still exist keep their favorite properties.
void load_favorite_properties(const String &in_path, HashMap<String, PackedStringArray> &out_properties) {
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(in_path) != OK) {
		return;
	}
	for (const String &section : config->get_sections()) {
		const PackedStringArray properties = PackedStringArray(config->get_value(section, "properties"));
		if (!EditorNode::get_editor_data().is_type_recognized(section) && !ResourceLoader::exists(section, "Script")) {
			continue;
		}
		for (const String &property : properties) {
			if (!out_properties[section].has(property)) {
				out_properties[section].push_back(property);
			}
		}
	}
}

} //namespace

const String EditorSettings::_get_project_metadata_path() const {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("project_metadata.cfg");
}

void EditorSettings::set_project_metadata(const String &in_section, const String &in_key, const Variant &in_data_arg) {
	if (project_metadata.is_null()) {
		const String path = _get_project_metadata_path();
		project_metadata.instantiate();

		const Error err = project_metadata->load(path);
		if (err != OK && err != ERR_FILE_NOT_FOUND) {
			PRINT_ERROR("Cannot load project metadata from file '" + path + "'.");
		}
	}
	project_metadata->set_value(in_section, in_key, in_data_arg);
	project_metadata_dirty = true;
}

Variant EditorSettings::get_project_metadata(const String &in_section, const String &in_key, const Variant &in_default) const {
	if (project_metadata.is_null()) {
		project_metadata.instantiate();

		const String metadata_file = _get_project_metadata_path();
		const Error err = project_metadata->load(metadata_file);
		RETURN_VALUE_IF_MSG(err != OK && err != ERR_FILE_NOT_FOUND, in_default, "Cannot load project metadata from file '" + metadata_file + "'.");
	}
	return project_metadata->get_value(in_section, in_key, in_default);
}

void EditorSettings::save_project_metadata() {
	if (project_metadata_dirty) {
		const String metadata_file = _get_project_metadata_path();
		const Error err = project_metadata->save(metadata_file);
		RETURN_IF_MSG(err != OK, "Cannot save project metadata to file '" + metadata_file + "'.");
		project_metadata_dirty = false;
	}
}

void EditorSettings::set_favorites(const Vector<String> &in_favorites, bool in_update_file_dialog) {
	set_favorites_bind(in_favorites);
	if (in_update_file_dialog) {
		FileDialog::set_favorite_list(get_favorite_folders());
	}
	emit_signal(CACHED_NAME("_favorites_changed"));
}

void EditorSettings::set_favorites_bind(const Vector<String> &in_favorites) {
	favorites = in_favorites;
	store_lines(get_favorites_path(), favorites);
}

void EditorSettings::set_favorite_properties(const HashMap<String, PackedStringArray> &in_favorite_properties) {
	favorite_properties = in_favorite_properties;

	Ref<ConfigFile> config;
	config.instantiate();
	for (const KeyValue<String, PackedStringArray> &entry : in_favorite_properties) {
		config->set_value(entry.key, "properties", entry.value);
	}
	// This file stays in the project folder even in the project manager.
	config->save(EditorPaths::get_singleton()->get_project_settings_dir().path_join("favorite_properties"));
}

// The favorites exactly as the file dialog stores them.
Vector<String> EditorSettings::get_favorites() const {
	return favorites;
}

Vector<String> EditorSettings::get_favorite_folders() const {
	return EditorSettingsRules::get_folder_favorites(favorites);
}

HashMap<String, PackedStringArray> EditorSettings::get_favorite_properties() const {
	return HashMap<String, PackedStringArray>(favorite_properties);
}

void EditorSettings::set_recent_dirs(const Vector<String> &in_recent_dirs, bool in_update_file_dialog) {
	if (in_update_file_dialog) {
		FileDialog::set_recent_list(in_recent_dirs);
	}
	set_recent_dirs_bind(in_recent_dirs);
}

void EditorSettings::set_recent_dirs_bind(const Vector<String> &in_recent_dirs) {
	recent_dirs = in_recent_dirs;
	store_lines(get_list_dir().path_join("recent_dirs"), recent_dirs);
}

// The recent folders exactly as the file dialog stores them.
Vector<String> EditorSettings::get_recent_dirs() const {
	return recent_dirs;
}

// Runs once at startup. The file dialog gets the loaded lists right away.
void EditorSettings::load_favorites_and_recent_dirs() {
	load_lines(get_favorites_path(), favorites);
	FileDialog::set_favorite_list(get_favorite_folders());

	load_favorite_properties(get_list_dir().path_join("favorite_properties"), favorite_properties);

	load_lines(get_list_dir().path_join("recent_dirs"), recent_dirs);
	FileDialog::set_recent_list(recent_dirs);
}

Vector<String> EditorSettings::get_script_templates(const String &in_extension, const String &in_custom_path) {
	Vector<String> templates;
	const String template_dir = in_custom_path.is_empty() ? EditorPaths::get_singleton()->get_script_templates_dir() : in_custom_path;
	Ref<DirAccess> dir = DirAccess::open(template_dir);
	if (dir.is_null()) {
		return templates;
	}
	dir->list_dir_begin();
	for (String file = dir->get_next(); !file.is_empty(); file = dir->get_next()) {
		if (file.get_extension() == in_extension) {
			templates.push_back(file.get_basename());
		}
	}
	dir->list_dir_end();
	return templates; // Names without the extension.
}

// Layouts are shared by all projects, so they sit in the config folder.
String EditorSettings::get_editor_layouts_config() const {
	return EditorPaths::get_singleton()->get_config_dir().path_join("editor_layouts.cfg");
}
