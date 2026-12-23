/**************************************************************************/
/*  editor_file_system_scripts.cpp                                        */

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_progress.h"
#include "editor/script/script_editor_plugin.h"
#include "scene/resources/prefab.h"
#include "scene/resources/texture.h"

namespace {

ScriptLanguage *language_for_class_type(const String &type) {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		if (ScriptSystem::get_language(i)->handles_global_class_type(type)) {
			return ScriptSystem::get_language(i);
		}
	}
	return nullptr;
}

// Registers the documentation of a script. The script editor learns about it too, unless
// the editor is still starting up and has no script editor content to refresh yet.
void publish_documentation(const Ref<Script> &script, bool first_scan) {
	for (const DocData::ClassDoc &doc : script->get_documentation()) {
		EditorHelp::add_doc(doc);
		if (!first_scan) {
			ScriptEditor::get_singleton()->update_doc(doc.name);
		}
	}
}

} // namespace

EditorFileSystem::ScriptClassInfo EditorFileSystem::_get_global_script_class(const String &type, const String &path) const {
	ScriptClassInfo info;
	ScriptLanguage *language = language_for_class_type(type);
	if (language) {
		info.name = language->get_global_class_name(path, &info.extends, &info.icon_path, &info.is_abstract, &info.is_tool);
	}
	return info;
}

void EditorFileSystem::_register_global_class_script(const String &search_path, const String &target_path, const ScriptClassInfoUpdate &update) {
	// An earlier registration of the same file may carry an old name, so it goes first.
	ScriptSystem::remove_global_class_by_path(search_path);
	if (update.name.is_empty()) {
		return;
	}
	const ScriptLanguage *language = language_for_class_type(update.type);
	const String language_name = language ? language->get_name() : String();
	if (language_name.is_empty()) {
		return; // No language can handle this class.
	}

	ScriptSystem::add_global_class(update.name, update.extends, language_name, target_path, update.is_abstract, update.is_tool);
	EditorNode::get_editor_data().script_class_set_icon_path(update.name, update.icon_path);
	EditorNode::get_editor_data().script_class_set_name(target_path, update.name);
}

void EditorFileSystem::register_global_class_script(const String &search_path, const String &target_path) {
	int index = -1;
	const EditorFileSystemDirectory *directory = find_file(search_path, &index);
	if (!directory) {
		ScriptSystem::remove_global_class_by_path(search_path);
		return;
	}
	_register_global_class_script(search_path, target_path, ScriptClassInfoUpdate::from_file_info(directory->files[index]));
}

bool EditorFileSystem::_remove_invalid_global_class_names(const HashSet<String> &existing_class_names) {
	LocalVector<StringName> registered;
	ScriptSystem::get_global_class_list(registered);

	bool removed_any = false;
	for (const StringName &class_name : registered) {
		if (!existing_class_names.has(class_name)) {
			ScriptSystem::remove_global_class(class_name);
			removed_any = true;
		}
	}
	return removed_any;
}

void EditorFileSystem::_queue_update_script_class(const String &path, const ScriptClassInfoUpdate &update) {
	MutexLock lock(update_script_mutex);
	update_script_paths.insert(path, update);
	update_script_paths_documentation.insert(path);
}

void EditorFileSystem::_register_queued_script_classes() {
	MutexLock lock(update_script_mutex);
	EditorFileSystemListProgress progress({ "update_scripts_classes", TTR("Registering global classes..."), 2, true }, update_script_paths.size());
	int step_count = 0;
	for (const KeyValue<String, ScriptClassInfoUpdate> &entry : update_script_paths) {
		_register_global_class_script(entry.key, entry.key, entry.value);
		progress.step(entry.value.name, step_count++);
	}
	progress.finish();
	update_script_paths.clear();
}

void EditorFileSystem::_update_script_classes() {
	if (update_script_paths.is_empty()) {
		// Exports need the global class file, so it must always exist.
		if (!FileAccess::exists(ProjectSettings::get_singleton()->get_global_class_list_path())) {
			ScriptSystem::save_global_classes();
		}
		return;
	}

	_register_queued_script_classes();
	EditorNode::get_editor_data().script_class_save_global_classes();
	emit_signal("script_classes_updated");

	// Custom loaders and savers come from scripts. They are rescanned here, when classes really
	// changed, because filesystem_changed fires often and not always after a class update.
	ResourceLoader::remove_custom_loaders();
	ResourceLoader::add_custom_loaders();
	ResourceSaver::remove_custom_savers();
	ResourceSaver::add_custom_savers();
}

bool EditorFileSystem::_should_reload_script(const String &path) {
	if (first_scan) {
		return false;
	}
	const Ref<Script> script = ResourceCache::get_ref(path);
	if (script.is_null()) {
		return false; // Not a script, or not loaded.
	}
	// A script that is open in the script editor is reloaded by the editor itself.
	return !ScriptEditor::get_singleton()->get_open_scripts().has(script);
}

void EditorFileSystem::_add_prefab_documentation(const String &path) {
	const Ref<Prefab> prefab = ResourceLoader::load(path);
	if (prefab.is_null() || prefab->get_state().is_null()) {
		return;
	}
	for (const Ref<Resource> &sub_resource : prefab->get_state()->get_sub_resources()) {
		const Ref<Script> script = sub_resource;
		if (script.is_valid()) {
			publish_documentation(script, first_scan);
		}
	}
}

void EditorFileSystem::_add_script_documentation(const String &path, const StringName &type) {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		const ScriptLanguage *language = ScriptSystem::get_language(i);
		if (!language->supports_documentation() || type != language->get_type()) {
			continue;
		}
		const bool reload = _should_reload_script(path);
		const Ref<Script> script = ResourceLoader::load(path);
		if (script.is_null()) {
			continue;
		}
		if (reload) {
			// Loading alone would hand back the cached copy, which lacks the edits made on disk.
			script->reload_from_file();
		}
		publish_documentation(script, first_scan);
	}
}

void EditorFileSystem::_update_script_documentation() {
	if (update_script_paths_documentation.is_empty()) {
		return;
	}

	MutexLock lock(update_script_mutex);
	EditorFileSystemListProgress progress({ "update_script_paths_documentation", TTR("Updating scripts documentation"), 2, true }, update_script_paths_documentation.size());
	int step_count = 0;
	for (const String &path : update_script_paths_documentation) {
		int index = -1;
		const EditorFileSystemDirectory *directory = find_file(path, &index);
		if (!directory || index < 0) {
			EditorHelp::remove_script_doc_by_path(path);
			continue;
		}
		if (path.ends_with(".oscn")) {
			_add_prefab_documentation(path);
			continue;
		}
		const EditorFileSystemDirectory::FileInfo *info = directory->files[index];
		_add_script_documentation(path, info->type);
		progress.step(info->file, step_count++);
	}
	progress.finish();
	update_script_paths_documentation.clear();
}

void EditorFileSystem::_process_update_pending() {
	_update_script_classes();
	// The documentation step loads whole scripts, so it needs the class names above.
	if (EditorNode::is_cmdline_mode()) {
		return;
	}
	_update_script_documentation();
	_update_pending_scene_groups();
}

void EditorFileSystem::_queue_update_scene_groups(const String &path) {
	MutexLock lock(update_scene_mutex);
	update_scene_paths.insert(path);
}

void EditorFileSystem::_update_scene_groups() {
	if (update_scene_paths.is_empty()) {
		return;
	}

	EditorFileSystemListProgress progress({ "update_scene_groups", TTR("Updating Scene Groups"), 21 }, update_scene_paths.size());
	{
		MutexLock lock(update_scene_mutex);
		int step_count = 0;
		for (const String &path : update_scene_paths) {
			ProjectSettings::get_singleton()->remove_scene_groups_cache(path);

			int index = -1;
			const EditorFileSystemDirectory *directory = find_file(path, &index);
			if (!directory || index < 0) {
				continue; // The scene was removed.
			}
			const HashSet<StringName> groups = Prefab::get_scene_groups(path);
			if (!groups.is_empty()) {
				ProjectSettings::get_singleton()->add_scene_groups_cache(path, groups);
			}
			progress.step(directory->files[index]->file, step_count++);
		}
		progress.finish();
		update_scene_paths.clear();
	}
	ProjectSettings::get_singleton()->save_scene_groups_cache();
}

void EditorFileSystem::_update_pending_scene_groups() {
	const bool cache_missing = !FileAccess::exists(ProjectSettings::get_singleton()->get_scene_groups_cache_path());
	if (cache_missing) {
		_collect_scenes(get_filesystem(), update_scene_paths);
	}
	if (cache_missing || !update_scene_paths.is_empty()) {
		_update_scene_groups();
	}
}

String EditorFileSystem::_script_icon_of_dependency(const String &dependency) {
	// The dependency list of a resource starts with its script, whose class may set the icon.
	const String script_path = dependency.contains("::") ? dependency.get_slice("::", 2) : dependency;
	if (script_path.is_empty()) {
		return String();
	}
	const String *known = file_icon_cache.getptr(script_path);
	if (known) {
		return *known;
	}

	String icon_path;
	if (ClassRegistry::is_parent_class(ResourceLoader::get_resource_type(script_path), CACHED_NAME("Script"))) {
		int index = -1;
		const EditorFileSystemDirectory *directory = find_file(script_path, &index);
		if (directory) {
			icon_path = directory->files[index]->class_info.icon_path;
		}
	}
	file_icon_cache.insert(script_path, icon_path);
	return icon_path;
}

void EditorFileSystem::_update_file_icon_path(EditorFileSystemDirectory::FileInfo *info) {
	String icon_path;
	if (info->resource_script_class != StringName()) {
		icon_path = EditorNode::get_editor_data().script_class_get_icon_path(info->resource_script_class);
	} else if (info->class_info.icon_path.is_empty() && !info->deps.is_empty()) {
		icon_path = _script_icon_of_dependency(info->deps[0]);
	}

	if (icon_path.is_empty() && !info->type.is_empty()) {
		const Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(info->type);
		if (icon.is_valid()) {
			icon_path = icon->get_path();
		}
	}
	info->class_info.icon_path = icon_path;
}

void EditorFileSystem::_update_files_icon_path(EditorFileSystemDirectory *directory) {
	if (!directory) {
		directory = filesystem;
		file_icon_cache.clear();
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		_update_files_icon_path(subdir);
	}
	for (EditorFileSystemDirectory::FileInfo *info : directory->files) {
		_update_file_icon_path(info);
	}
}
