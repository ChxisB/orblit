/**************************************************************************/
/*  editor_file_system_actions.cpp                                        */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_progress.h"
#include "editor/file_system/editor_file_system_support.h"
#include "scene/resources/texture.h"

void EditorFileSystem::_delete_internal_files(const String &file) {
	if (FileAccess::exists(file + ".import")) {
		List<String> outputs;
		ResourceFormatImporter::get_singleton()->get_internal_resource_path_list(file, &outputs);
		const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		for (const String &output : outputs) {
			access->remove(output);
		}
		access->remove(file + ".import");
	}
	if (FileAccess::exists(file + ".uid")) {
		DirAccess::remove_absolute(file + ".uid");
	}
}

void EditorFileSystem::_queue_type_updates(const String &path, const EditorFileSystemDirectory::FileInfo *info) {
	if (ClassRegistry::is_parent_class(info->type, CACHED_NAME("Script"))) {
		_queue_update_script_class(path, ScriptClassInfoUpdate::from_file_info(info));
	}
	if (info->type == CACHED_NAME("Prefab")) {
		_queue_update_scene_groups(path);
	}
}

void EditorFileSystem::_restore_class_owner(const String &class_name) {
	const ClassOwner owner = _find_class_owner(filesystem, class_name);
	if (owner.info) {
		_queue_update_script_class(owner.path, ScriptClassInfoUpdate::from_file_info(owner.info));
	}
}

void EditorFileSystem::_apply_dir_add(const ItemAction &action) {
	const auto name_of = [](const EditorFileSystemDirectory *directory) { return directory->name; };
	EditorFileSystemSupport::insert_sorted(action.dir->subdirs, action.new_dir, action.new_dir->name, name_of);
}

void EditorFileSystem::_apply_dir_remove(const ItemAction &action) {
	action.dir->parent->subdirs.erase(action.dir);
	heap_delete(action.dir);
}

void EditorFileSystem::_claim_existing_uid(EditorFileSystemDirectory::FileInfo *info, const String &path, ResourceUID::ID existing) {
	ResourceUID *registry = ResourceUID::get_singleton();
	const bool known = registry->has_id(existing);
	const String owner = known ? registry->get_id_path(existing) : String();

	if (known && owner != path && FileAccess::exists(owner)) {
		// Two files claim one uid, so the one that just appeared gets a new uid.
		const ResourceUID::ID fresh = registry->create_id_for_path(path);
		registry->add_id(fresh, path);
		ResourceSaver::set_uid(path, fresh);
		PRINT_WARNING(vformat("Duplicate UID detected for Resource at \"%s\".\nOld Resource path: \"%s\". The new file UID was changed automatically.", path, owner));
		info->uid = fresh;
		return;
	}
	// The uid may come from the cache, so it is written into the file again to be sure.
	ResourceSaver::set_uid(path, existing);
	EditorFileSystemSupport::bind_uid(existing, path);
	info->uid = existing;
}

void EditorFileSystem::_assign_added_file_uid(EditorFileSystemDirectory::FileInfo *info, const String &path) {
	const ResourceUID::ID existing = ResourceLoader::get_resource_uid(path);
	if (existing != ResourceUID::INVALID_ID) {
		_claim_existing_uid(info, path, existing);
		return;
	}
	if (!ResourceLoader::should_create_uid_file(path)) {
		return;
	}
	const Ref<FileAccess> uid_file = FileAccess::open(path + ".uid", FileAccess::WRITE);
	if (uid_file.is_valid()) {
		info->uid = ResourceUID::get_singleton()->create_id_for_path(path);
		uid_file->store_line(ResourceUID::get_singleton()->id_to_text(info->uid));
	}
}

void EditorFileSystem::_apply_file_add(const ItemAction &action) {
	EditorFileSystemDirectory::FileInfo *info = action.new_file;
	const auto name_of = [](const EditorFileSystemDirectory::FileInfo *entry) { return entry->file; };
	const int index = EditorFileSystemSupport::insert_sorted(action.dir->files, info, info->file, name_of);

	const String path = action.dir->get_file_path(index);
	_assign_added_file_uid(info, path);
	_queue_type_updates(path, info);
}

void EditorFileSystem::_apply_file_remove(EditorFileSystemDirectory *directory, int index) {
	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	const String path = directory->get_file_path(index);
	const String class_name = info->class_info.name;

	if (ClassRegistry::is_parent_class(info->type, CACHED_NAME("Script"))) {
		_queue_update_script_class(path, ScriptClassInfoUpdate());
	}
	if (info->type == CACHED_NAME("Prefab")) {
		_queue_update_scene_groups(path);
	}

	_delete_internal_files(path);
	heap_delete(info);
	directory->files.remove_at(index);

	// Another script may carry the same global class name and can take it over.
	if (!class_name.is_empty()) {
		_restore_class_owner(class_name);
	}
}

void EditorFileSystem::_apply_reimport_test(EditorFileSystemDirectory *directory, int index, ActionOutcome &outcome) {
	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	const String path = directory->get_file_path(index);

	if (!_test_for_reimport(path, info->import_md5)) {
		// Nothing changed, so the cache is brought up to date to avoid a test on the next scan.
		info->modified_time = FileAccess::get_modified_time(path);
		info->import_modified_time = FileAccess::get_modified_time(path + ".import");
		if (info->import_md5.is_empty()) {
			info->import_md5 = FileAccess::get_md5(path + ".import");
		}
		info->import_dest_paths = _get_import_dest_paths(path);
		return;
	}

	outcome.reimports.push_back(path);
	for (const String &dependency : _get_dependencies(path)) {
		// A dependency with a UID reads "uid::::path". Without one it is just the path.
		const String dependency_path = dependency.get_slice("::", dependency.get_slice_count("::") > 2 ? 2 : 0);
		if (_can_import_file(dependency_path)) {
			outcome.reimports.push_back(dependency.get_slice("::", 0));
		}
	}
}

bool EditorFileSystem::_apply_scan_action(const ItemAction &action, ActionOutcome &outcome) {
	switch (action.action) {
		case ItemAction::ACTION_NONE:
			return true;
		case ItemAction::ACTION_DIR_ADD:
			_apply_dir_add(action);
			break;
		case ItemAction::ACTION_DIR_REMOVE:
			RETURN_VALUE_IF(!action.dir->parent, false);
			_apply_dir_remove(action);
			break;
		case ItemAction::ACTION_FILE_ADD:
			_apply_file_add(action);
			break;
		case ItemAction::ACTION_FILE_REMOVE: {
			const int index = action.dir->find_file_index(action.file);
			RETURN_VALUE_IF(index == -1, false);
			_apply_file_remove(action.dir, index);
		} break;
		case ItemAction::ACTION_FILE_TEST_REIMPORT: {
			const int index = action.dir->find_file_index(action.file);
			RETURN_VALUE_IF(index == -1, false);
			_apply_reimport_test(action.dir, index, outcome);
		} break;
		case ItemAction::ACTION_FILE_RELOAD: {
			const int index = action.dir->find_file_index(action.file);
			RETURN_VALUE_IF(index == -1, false);
			// Only resources that are loaded are worth reloading.
			const String path = action.dir->get_file_path(index);
			if (ResourceCache::has(path)) {
				outcome.reloads.push_back(path);
			}
			return true;
		}
	}
	outcome.fs_changed = true;
	return true;
}

void EditorFileSystem::_apply_scan_actions(ActionOutcome &outcome) {
	EditorFileSystemListProgress progress({ "_update_scan_actions", TTR("Scanning actions...") }, scan_actions.size());
	int step_count = 0;
	for (const ItemAction &action : scan_actions) {
		if (_apply_scan_action(action, outcome)) {
			progress.step(action.file, step_count++);
		}
	}
}

bool EditorFileSystem::_restart_for_extensions() {
	if (!_scan_extensions()) {
		return false;
	}
	const bool restart = EditorNode::immediate_confirmation_dialog(TTR("Some extensions need the editor to restart to take effect."), first_scan ? TTR("Restart") : TTR("Save & Restart"), TTR("Continue"));
	if (!restart) {
		return false;
	}
	if (!first_scan) {
		EditorNode::get_singleton()->save_all_scenes();
	}
	EditorNode::get_singleton()->restart_editor();
	return true;
}

bool EditorFileSystem::_update_scan_actions() {
	if (updating_scan_actions) {
		return false;
	}
	updating_scan_actions = true;
	sources_changed.clear();

	// Importers may depend on global class names, so the names come first.
	_update_script_classes();

	ActionOutcome outcome;
	_apply_scan_actions(outcome);

	// Extensions can add file types to import, so they load before the import runs.
	// A restart, or a missing import tool, ends the update here.
	if (_restart_for_extensions() || (!outcome.reimports.is_empty() && _scan_import_support(outcome.reimports))) {
		scan_actions.clear();
		updating_scan_actions = false;
		return true;
	}

	if (outcome.reimports.is_empty()) {
		// A reimport refreshes the uid cache. Without one it is refreshed here.
		ResourceUID::get_singleton()->update_cache();
	} else {
		reimport_files(outcome.reimports);
	}

	if (!outcome.reloads.is_empty()) {
		update_files(outcome.reloads);
	}

	if (first_scan) {
		// The settings hash is valid after the first scan only. Later changes are picked up on restart.
		revalidate_import_files = false;
		filesystem_settings_version_for_import = ResourceFormatImporter::get_singleton()->get_import_settings_hash();
		_save_filesystem_cache();
	}

	// Pending class updates run before the reload signal, because scripts listen to the signal
	// and need the new global class names by then.
	_process_update_pending();
	if (!outcome.reloads.is_empty()) {
		emit_signal(CACHED_NAME("resources_reload"), outcome.reloads);
	}
	scan_actions.clear();

	updating_scan_actions = false;
	return outcome.fs_changed;
}
