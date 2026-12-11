/**************************************************************************/
/*  editor_file_system_lookup.cpp                                         */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/native_extension/native_extension_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_support.h"

namespace {

// Position of the entry with this name. Case counts only on case sensitive volumes.
template <typename Item, typename NameOf>
int find_by_name(const Vector<Item *> &items, const String &name, bool case_sensitive, NameOf name_of) {
	const String wanted = case_sensitive ? name : name.to_lower();
	for (int i = 0; i < items.size(); i++) {
		const String candidate = name_of(items[i]);
		if ((case_sensitive ? candidate : candidate.to_lower()) == wanted) {
			return i;
		}
	}
	return -1;
}

void collect_native_extensions(EditorFileSystemDirectory *directory, HashSet<String> &r_paths) {
	for (int i = 0; i < directory->get_file_count(); i++) {
		if (directory->get_file_type(i) == CACHED_NAME("NativeExtension")) {
			r_paths.insert(directory->get_file_path(i));
		}
	}
	for (int i = 0; i < directory->get_subdir_count(); i++) {
		collect_native_extensions(directory->get_subdir(i), r_paths);
	}
}

// The part of a project path below res://, with forward slashes. False for a path outside the project.
bool project_relative_path(const String &path, String &r_relative) {
	const String local = ProjectSettings::get_singleton()->localize_path(path);
	if (!local.begins_with("res://")) {
		return false;
	}
	r_relative = local.substr(6).replace_char('\\', '/');
	return true;
}

} // namespace

bool EditorFileSystem::_enter_subdir(EditorFileSystemDirectory *&r_directory, const String &name) const {
	if (name.begins_with(".")) {
		return false;
	}
	const auto name_of = [](const EditorFileSystemDirectory *subdir) { return subdir->name; };
	const int index = find_by_name(r_directory->subdirs, name, is_case_sensitive, name_of);
	if (index != -1) {
		r_directory = r_directory->subdirs[index];
		return true;
	}

	// A folder that exists on disk but is not listed yet, for example one a tool created a moment ago.
	// It is added now, but only if it is really there.
	const String dir_path = r_directory->get_path().path_join(name);
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (!access->dir_exists(ProjectSettings::get_singleton()->globalize_path(dir_path))) {
		return false;
	}
	EditorFileSystemDirectory *created = heap_new(EditorFileSystemDirectory);
	created->name = name;
	created->parent = r_directory;
	EditorFileSystemSupport::insert_sorted(r_directory->subdirs, created, name, name_of);
	r_directory = created;
	return true;
}

bool EditorFileSystem::_find_file(const String &file, EditorFileSystemDirectory **r_directory, int &r_index) const {
	String relative;
	if (!filesystem || scanning || !project_relative_path(file, relative)) {
		return false;
	}
	const Vector<String> parts = relative.split("/");
	if (parts.is_empty()) {
		return false;
	}

	EditorFileSystemDirectory *directory = filesystem;
	for (int i = 0; i < parts.size() - 1; i++) {
		if (!_enter_subdir(directory, parts[i])) {
			return false;
		}
	}
	const auto name_of = [](const EditorFileSystemDirectory::FileInfo *info) { return info->file; };
	r_index = find_by_name(directory->files, parts[parts.size() - 1], is_case_sensitive, name_of);
	*r_directory = directory;
	return r_index != -1;
}

EditorFileSystemDirectory *EditorFileSystem::find_file(const String &file, int *r_index) const {
	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	if (!_find_file(file, &directory, index)) {
		return nullptr;
	}
	if (r_index) {
		*r_index = index;
	}
	return directory;
}

String EditorFileSystem::get_file_type(const String &file) const {
	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	return _find_file(file, &directory, index) ? String(directory->files[index]->type) : String();
}

ResourceUID::ID EditorFileSystem::get_file_uid(const String &path) const {
	int index = -1;
	const EditorFileSystemDirectory *directory = find_file(path, &index);
	return directory ? directory->files[index]->uid : ResourceUID::INVALID_ID;
}

EditorFileSystemDirectory *EditorFileSystem::get_filesystem_path(const String &path) {
	String relative;
	if (!filesystem || scanning || !project_relative_path(path, relative)) {
		return nullptr;
	}
	if (relative.is_empty()) {
		return filesystem;
	}

	EditorFileSystemDirectory *directory = filesystem;
	for (const String &part : relative.trim_suffix("/").split("/")) {
		const int index = directory->find_dir_index(part);
		if (index == -1) {
			return nullptr;
		}
		directory = directory->subdirs[index];
	}
	return directory;
}

EditorFileSystemDirectory *EditorFileSystem::get_filesystem() {
	return filesystem;
}

EditorFileSystem::ClassOwner EditorFileSystem::_find_class_owner(EditorFileSystemDirectory *directory, const String &class_name) {
	for (EditorFileSystemDirectory::FileInfo *info : directory->files) {
		if (info->class_info.name == class_name) {
			return { info, directory->get_path().path_join(info->file) };
		}
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		const ClassOwner owner = _find_class_owner(subdir, class_name);
		if (owner.info) {
			return owner;
		}
	}
	return ClassOwner();
}

void EditorFileSystem::_collect_scenes(EditorFileSystemDirectory *directory, HashSet<String> &r_scenes) {
	const String folder = directory->get_path();
	for (const EditorFileSystemDirectory::FileInfo *info : directory->files) {
		if (info->type == CACHED_NAME("Prefab")) {
			r_scenes.insert(folder.path_join(info->file));
		}
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		_collect_scenes(subdir, r_scenes);
	}
}

bool EditorFileSystem::_scan_extensions() {
	HashSet<String> paths;
	collect_native_extensions(get_filesystem(), paths);
	return NativeExtensionManager::get_singleton()->ensure_extensions_loaded(paths);
}

HashSet<String> EditorFileSystem::get_valid_extensions() const {
	return HashSet<String>(valid_extensions);
}
