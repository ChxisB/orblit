/**************************************************************************/
/*  editor_file_system_directory.cpp                                      */

#include "core/object/class_registry.h"
#include "editor/file_system/editor_file_system.h"

namespace {

// A dependency may carry type information after "::". Only the part before it names the resource.
String dependency_target(const String &dependency) {
	const int separator = dependency.find("::");
	return separator == -1 ? dependency : dependency.substr(0, separator);
}

} // namespace

EditorFileSystemCacheEntry EditorFileSystemDirectory::FileInfo::cache_entry() const {
	EditorFileSystemCacheEntry entry;
	entry.type = type;
	entry.resource_script_class = resource_script_class;
	entry.uid = uid;
	entry.modification_time = modified_time;
	entry.import_modification_time = import_modified_time;
	entry.import_md5 = import_md5;
	entry.import_dest_paths = import_dest_paths;
	entry.deps = deps;
	entry.import_valid = import_valid;
	entry.import_group_file = import_group_file;
	entry.class_info = class_info;
	return entry;
}

void EditorFileSystemDirectory::FileInfo::restore_imported(const EditorFileSystemCacheEntry &entry, uint64_t source_time, uint64_t import_time) {
	type = entry.type;
	resource_script_class = entry.resource_script_class;
	uid = entry.uid;
	deps = entry.deps;
	modified_time = source_time;
	import_modified_time = import_time;
	import_md5 = entry.import_md5;
	import_dest_paths = entry.import_dest_paths;
	import_valid = entry.import_valid;
	import_group_file = entry.import_group_file;
	class_info = entry.class_info;
}

void EditorFileSystemDirectory::FileInfo::restore_plain(const EditorFileSystemCacheEntry &entry, uint64_t source_time) {
	type = entry.type;
	resource_script_class = entry.resource_script_class;
	uid = entry.uid;
	deps = entry.deps;
	class_info = entry.class_info;
	modified_time = source_time;
	// A plain file has no import. The group file is not part of what the cache gives back for it.
	import_modified_time = 0;
	import_md5 = "";
	import_dest_paths = Vector<String>();
	import_valid = true;
}

EditorFileSystemDirectory::EditorFileSystemDirectory() {
	modified_time = 0;
	parent = nullptr;
}

EditorFileSystemDirectory::~EditorFileSystemDirectory() {
	for (FileInfo *file : files) {
		heap_delete(file);
	}
	for (EditorFileSystemDirectory *subdir : subdirs) {
		heap_delete(subdir);
	}
}

String EditorFileSystemDirectory::get_name() {
	return name;
}

EditorFileSystemDirectory *EditorFileSystemDirectory::get_parent() {
	return parent;
}

String EditorFileSystemDirectory::get_path() const {
	int depth = 0;
	for (const EditorFileSystemDirectory *up = parent; up; up = up->parent) {
		depth++;
	}
	if (depth == 0) {
		return "res://";
	}

	// The names are collected from this folder up to the root, so they fill the array backwards.
	PackedStringArray names;
	names.resize(depth);
	String *slot = names.ptrw();
	const EditorFileSystemDirectory *folder = this;
	for (int i = depth; i > 0; i--) {
		slot[i - 1] = folder->name;
		folder = folder->parent;
	}
	return "res://" + String("/").join(names) + "/";
}

int EditorFileSystemDirectory::get_subdir_count() const {
	return subdirs.size();
}

EditorFileSystemDirectory *EditorFileSystemDirectory::get_subdir(int index) {
	RETURN_VALUE_IF_BAD_INDEX(index, subdirs.size(), nullptr);
	return subdirs[index];
}

int EditorFileSystemDirectory::find_dir_index(const String &dir_name) const {
	for (int i = 0; i < subdirs.size(); i++) {
		if (subdirs[i]->name == dir_name) {
			return i;
		}
	}
	return -1;
}

void EditorFileSystemDirectory::force_update() {
	// A zero time never matches the folder on disk, so the next changes scan looks inside.
	modified_time = 0;
}

int EditorFileSystemDirectory::get_file_count() const {
	return files.size();
}

int EditorFileSystemDirectory::find_file_index(const String &file_name) const {
	for (int i = 0; i < files.size(); i++) {
		if (files[i]->file == file_name) {
			return i;
		}
	}
	return -1;
}

String EditorFileSystemDirectory::get_file(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), "");
	return files[index]->file;
}

String EditorFileSystemDirectory::get_file_path(int index) const {
	return get_path().path_join(get_file(index));
}

ResourceUID::ID EditorFileSystemDirectory::get_file_uid(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), ResourceUID::INVALID_ID);
	return files[index]->uid;
}

StringName EditorFileSystemDirectory::get_file_type(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), "");
	return files[index]->type;
}

StringName EditorFileSystemDirectory::get_file_resource_script_class(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), "");
	return files[index]->resource_script_class;
}

bool EditorFileSystemDirectory::get_file_import_is_valid(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), false);
	return files[index]->import_valid;
}

uint64_t EditorFileSystemDirectory::get_file_modified_time(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), 0);
	return files[index]->modified_time;
}

uint64_t EditorFileSystemDirectory::get_file_import_modified_time(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), 0);
	return files[index]->import_modified_time;
}

Vector<String> EditorFileSystemDirectory::get_file_deps(int index) const {
	RETURN_VALUE_IF_BAD_INDEX(index, files.size(), Vector<String>());
	ResourceUID *registry = ResourceUID::get_singleton();
	Vector<String> resolved;
	for (const String &raw : files[index]->deps) {
		const String target = dependency_target(raw);
		const ResourceUID::ID uid = registry->text_to_id(target);
		if (uid == ResourceUID::INVALID_ID) {
			resolved.push_back(target);
		} else if (registry->has_id(uid)) {
			resolved.push_back(registry->get_id_path(uid));
		}
		// An uid the registry no longer knows points nowhere, so it is dropped.
	}
	return resolved;
}

// The four script class getters trust the caller's index.
String EditorFileSystemDirectory::get_file_script_class_name(int index) const {
	return files[index]->class_info.name;
}

String EditorFileSystemDirectory::get_file_script_class_extends(int index) const {
	return files[index]->class_info.extends;
}

String EditorFileSystemDirectory::get_file_script_class_icon_path(int index) const {
	return files[index]->class_info.icon_path;
}

String EditorFileSystemDirectory::get_file_icon_path(int index) const {
	return files[index]->class_info.icon_path;
}

void EditorFileSystemDirectory::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_subdir_count"), &EditorFileSystemDirectory::get_subdir_count);
	ClassRegistry::bind_method(D_METHOD("get_subdir", "idx"), &EditorFileSystemDirectory::get_subdir);
	ClassRegistry::bind_method(D_METHOD("get_file_count"), &EditorFileSystemDirectory::get_file_count);
	ClassRegistry::bind_method(D_METHOD("get_file", "idx"), &EditorFileSystemDirectory::get_file);
	ClassRegistry::bind_method(D_METHOD("get_file_path", "idx"), &EditorFileSystemDirectory::get_file_path);
	ClassRegistry::bind_method(D_METHOD("get_file_type", "idx"), &EditorFileSystemDirectory::get_file_type);
	ClassRegistry::bind_method(D_METHOD("get_file_script_class_name", "idx"), &EditorFileSystemDirectory::get_file_script_class_name);
	ClassRegistry::bind_method(D_METHOD("get_file_script_class_extends", "idx"), &EditorFileSystemDirectory::get_file_script_class_extends);
	ClassRegistry::bind_method(D_METHOD("get_file_import_is_valid", "idx"), &EditorFileSystemDirectory::get_file_import_is_valid);
	ClassRegistry::bind_method(D_METHOD("get_name"), &EditorFileSystemDirectory::get_name);
	ClassRegistry::bind_method(D_METHOD("get_path"), &EditorFileSystemDirectory::get_path);
	ClassRegistry::bind_method(D_METHOD("get_parent"), &EditorFileSystemDirectory::get_parent);
	ClassRegistry::bind_method(D_METHOD("find_file_index", "name"), &EditorFileSystemDirectory::find_file_index);
	ClassRegistry::bind_method(D_METHOD("find_dir_index", "name"), &EditorFileSystemDirectory::find_dir_index);
}

void EditorFileSystemImportFormatSupportQuery::register_members() {
	ORBLIT_VIRTUAL_BIND(_is_active);
	ORBLIT_VIRTUAL_BIND(_get_file_extensions);
	ORBLIT_VIRTUAL_BIND(_query);
}
