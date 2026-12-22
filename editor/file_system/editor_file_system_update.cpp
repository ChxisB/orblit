/**************************************************************************/
/*  editor_file_system_update.cpp                                         */

#include "editor_file_system.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"
#include "editor/inspector/editor_resource_preview.h"
#include "scene/resources/texture.h"

void EditorFileSystem::_save_late_updated_files() {
	// A file that was edited in this session needs its dependencies read again on the next start.
	// This list carries that over.
	const String list_path = _settings_file(LATE_UPDATE_FILE_NAME);
	const Ref<FileAccess> list = FileAccess::open(list_path, FileAccess::WRITE);
	RETURN_IF_MSG(list.is_null(), "Cannot create file '" + list_path + "'. Check user write permissions.");
	for (const String &path : late_update_files) {
		list->store_line(path);
	}
}

void EditorFileSystem::_notify_filesystem_changed() {
	emit_signal(CACHED_NAME("filesystem_changed"));
	filesystem_changed_queued.clear();
}

void EditorFileSystem::_queue_filesystem_changed() {
	if (filesystem_changed_queued.is_set()) {
		return;
	}
	filesystem_changed_queued.set();
	member_callable(this, &EditorFileSystem::_notify_filesystem_changed).call_deferred();
}

void EditorFileSystem::filesystem_changed() {
	if (Thread::is_main_thread()) {
		_notify_filesystem_changed();
	} else {
		_queue_filesystem_changed();
	}
}

int EditorFileSystem::_insert_new_file_info(EditorFileSystemDirectory *directory, const String &path) {
	EditorFileSystemDirectory::FileInfo *info = heap_new(EditorFileSystemDirectory::FileInfo);
	info->file = path.get_file();
	info->import_modified_time = 0;
	info->import_md5 = "";
	info->import_dest_paths = Vector<String>();

	// The full path is what is compared with the names, so the position is not strictly by name.
	const auto name_of = [](const EditorFileSystemDirectory::FileInfo *entry) { return entry->file; };
	return EditorFileSystemSupport::insert_sorted(directory->files, info, path, name_of);
}

void EditorFileSystem::_forget_removed_file(EditorFileSystemDirectory *directory, int index, const String &path, FileUpdate &r_update) {
	_delete_internal_files(path);
	if (index == -1) {
		return; // It may never have been listed, such as files without a known extension deleted in a file dialog.
	}

	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	ResourceUID *registry = ResourceUID::get_singleton();
	if (info->uid != ResourceUID::INVALID_ID && registry->has_id(info->uid)) {
		registry->remove_id(info->uid);
	}
	if (ClassRegistry::is_parent_class(info->type, CACHED_NAME("Script"))) {
		ScriptClassInfoUpdate removal;
		removal.type = info->type;
		_queue_update_script_class(path, removal);
		r_update.icons_stale = r_update.icons_stale || !info->class_info.icon_path.is_empty();
	}
	if (info->type == CACHED_NAME("Prefab")) {
		_queue_update_scene_groups(path);
	}

	heap_delete(info);
	directory->files.remove_at(index);
	r_update.changed = true;
}

void EditorFileSystem::_refresh_file_uid(EditorFileSystemDirectory::FileInfo *info, const String &path, ResourceUID::ID uid) {
	if (uid != ResourceUID::INVALID_ID) {
		EditorFileSystemSupport::bind_uid(uid, path);
		ResourceUID::get_singleton()->update_cache();
		return;
	}
	if (!ResourceLoader::should_create_uid_file(path)) {
		return;
	}
	const Ref<FileAccess> uid_file = FileAccess::open(path + ".uid", FileAccess::WRITE);
	if (uid_file.is_valid()) {
		const ResourceUID::ID created = ResourceUID::get_singleton()->create_id_for_path(path);
		ResourceUID::get_singleton()->add_id(created, path);
		uid_file->store_line(ResourceUID::get_singleton()->id_to_text(created));
		info->uid = created;
	}
}

void EditorFileSystem::_refresh_updated_file(EditorFileSystemDirectory *directory, int index, const String &path, FileUpdate &r_update) {
	// The extension is used as written here, without lowering its case.
	const String extension = path.get_extension();
	const StringName type = EditorFileSystemRules::type_or_fallback(ResourceLoader::get_resource_type(path), extension, textfile_extensions, other_file_extensions);
	const ResourceUID::ID uid = ResourceLoader::get_resource_uid(path);

	if (index == -1) {
		index = _insert_new_file_info(directory, path);
	} else {
		// A file that was already listed and then changed has stale dependencies. The next start
		// scans it again to get its type and dependencies right.
		late_update_files.insert(path);
		_save_late_updated_files();
	}

	EditorFileSystemDirectory::FileInfo *info = directory->files[index];
	const String old_icon_path = info->class_info.icon_path;
	const String old_class_name = info->class_info.name;
	info->type = type;
	info->resource_script_class = ResourceLoader::get_resource_script_class(path);
	info->uid = uid;
	info->class_info = _get_global_script_class(type, path);
	info->import_group_file = ResourceLoader::get_import_group_file(path);
	info->modified_time = FileAccess::get_modified_time(path);
	info->deps = _get_dependencies(path);
	info->import_valid = EditorFileSystemSupport::is_plain_type(type) || ResourceLoader::is_import_valid(path);

	_refresh_file_uid(info, path, uid);
	EditorResourcePreview::get_singleton()->check_for_invalidation(path);
	_queue_type_updates(path, info);

	if (ClassRegistry::is_parent_class(info->type, CACHED_NAME("Resource"))) {
		r_update.icon_files.push_back(info);
	} else if (old_icon_path != info->class_info.icon_path) {
		r_update.icons_stale = true;
	}

	// If several scripts shared the old class name, another one takes it over.
	const bool class_renamed = !old_class_name.is_empty() && info->class_info.name != old_class_name;
	if (class_renamed && ClassRegistry::is_parent_class(type, CACHED_NAME("Script"))) {
		_restore_class_owner(old_class_name);
	}
	r_update.changed = true;
}

void EditorFileSystem::update_file(const String &file) {
	if (file.is_empty()) {
		return;
	}
	update_files({ file });
}

void EditorFileSystem::update_files(const Vector<String> &paths) {
	FileUpdate update;
	for (const String &path : paths) {
		if (path.is_empty()) {
			continue;
		}
		EditorFileSystemDirectory *directory = nullptr;
		int index = -1;
		if (!_find_file(path, &directory, index) && !directory) {
			continue;
		}
		if (FileAccess::exists(path)) {
			_refresh_updated_file(directory, index, path, update);
		} else {
			_forget_removed_file(directory, index, path, update);
		}
	}
	if (!update.changed) {
		return;
	}

	if (update.icons_stale) {
		_update_files_icon_path();
	} else {
		for (EditorFileSystemDirectory::FileInfo *info : update.icon_files) {
			_update_file_icon_path(info);
		}
	}
	if (!is_scanning()) {
		_process_update_pending();
	}
	_queue_filesystem_changed();
}
