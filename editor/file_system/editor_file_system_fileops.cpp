/**************************************************************************/
/*  editor_file_system_fileops.cpp                                        */

#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/object.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_progress.h"
#include "scene/resources/texture.h"
#include "scene/stage/stage.h"

namespace {

// Edited resources that live inside the file are written first, so the copy does not lose changes
// or differ from what the editor shows.
void save_edited_resources_of(const String &file, const Ref<Resource> &resource) {
	List<Ref<Resource>> cached;
	ResourceCache::get_cached_resources(&cached);

	bool any_edited = false;
	for (Ref<Resource> &candidate : cached) {
		if (!candidate->is_edited() || !candidate->get_path().begins_with(file)) {
			continue;
		}
		any_edited = true;
		candidate->set_edited(false);
	}
	if (any_edited) {
		EditorNode::get_singleton()->save_resource(resource);
	}
}

// Loads the resource again and saves it at the new place, which gives it a new uid.
Error copy_resource_with_new_uid(const String &from, const String &to) {
	Error err = OK;
	Ref<Resource> resource = ResourceCache::get_ref(from);
	if (resource.is_null()) {
		resource = ResourceLoader::load(from, "", ResourceLoaderConstants::CACHE_MODE_REUSE, &err);
	} else {
		save_edited_resources_of(from, resource);
	}
	if (err != OK) {
		return err;
	}
	// Text files and the like load without an error but give no resource. They need no copy here.
	return resource.is_valid() ? ResourceSaver::save(resource, to, ResourceSaver::FLAG_COMPRESS) : OK;
}

// An import file holds the uid, so the copy gets a new one to avoid a clash.
Error copy_imported_file(const String &from, const String &to) {
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_IF_ERROR(access->copy(from, to));

	Ref<ConfigFile> settings;
	settings.instantiate();
	settings->load(from + ".import");
	const String importer = settings->get_value("remap", "importer");
	if (importer == "keep" || importer == "skip") {
		return access->copy(from + ".import", to + ".import");
	}

	const ResourceUID::ID uid = ResourceUID::get_singleton()->create_id_for_path(to);
	settings->set_value("remap", "uid", ResourceUID::get_singleton()->id_to_text(uid));
	RETURN_IF_ERROR(settings->save(to + ".import"));
	// Registered at once, so dependencies can be remapped to the copy right after.
	ResourceUID::get_singleton()->add_id(uid, to);
	return OK;
}

} // namespace

Error EditorFileSystem::_copy_file(const String &from, const String &to) {
	if (FileAccess::exists(from + ".import")) {
		return copy_imported_file(from, to);
	}
	if (ResourceLoader::get_resource_uid(from) != ResourceUID::INVALID_ID) {
		return copy_resource_with_new_uid(from, to);
	}
	// A file without an uid is copied as it is.
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	return access->copy(from, to);
}

bool EditorFileSystem::_copy_directory(const String &from, const String &to, HashMap<String, String> &r_files) {
	const Ref<DirAccess> source = DirAccess::open(from);
	RETURN_VALUE_IF(source.is_null(), false);

	const Error made = make_dir_recursive(to);
	if (made != OK && made != ERR_ALREADY_EXISTS) {
		return false;
	}

	bool success = true;
	source->set_include_navigational(false);
	source->list_dir_begin();
	for (String name = source->_get_next(); !name.is_empty(); name = source->_get_next()) {
		if (source->current_is_dir()) {
			success = _copy_directory(from.path_join(name), to.path_join(name), r_files) && success;
			continue;
		}
		// The import and uid files are made again for the copy.
		const String extension = name.get_extension();
		if (extension != "import" && extension != "uid") {
			r_files[from.path_join(name)] = to.path_join(name);
		}
	}
	return success;
}

bool EditorFileSystem::_copy_listed_files(const HashMap<String, String> &files) {
	EditorFileSystemListProgress progress({ "copy_directory", TTR("Copying files..."), 11 }, files.size());
	bool success = true;
	int step = 0;
	for (const KeyValue<String, String> &pair : files) {
		success = _copy_file(pair.key, pair.value) == OK && success;
		progress.step(pair.key.get_file(), step++);
	}
	return success;
}

bool EditorFileSystem::_remap_copied_dependencies(const HashMap<String, String> &files) {
	EditorFileSystemListProgress progress({ "copy_directory", TTR("Remapping dependencies..."), 11 }, files.size());
	bool success = true;
	int step = 0;
	for (const KeyValue<String, String> &pair : files) {
		success = ResourceLoader::rename_dependencies(pair.value, files) == OK && success;
		update_file(pair.value);
		progress.step(pair.key.get_file(), step++);
	}
	return success;
}

Error EditorFileSystem::copy_file(const String &from, const String &to) {
	RETURN_IF_ERROR(_copy_file(from, to));

	EditorFileSystemDirectory *parent = get_filesystem_path(to.get_base_dir());
	RETURN_VALUE_IF_NULL(parent, ERR_FILE_NOT_FOUND);

	ScanProgress progress;
	_scan_fs_changes(parent, progress, false);
	_queue_refresh_filesystem();
	return OK;
}

Error EditorFileSystem::copy_directory(const String &from, const String &to) {
	// First the tree is walked to find every file to copy. Then the files are copied, and
	// last, dependencies between the copied files are pointed at the new files.
	HashMap<String, String> files;
	bool success = _copy_directory(from, to, files);
	success = success && _copy_listed_files(files);
	success = success && _remap_copied_dependencies(files);

	EditorFileSystemDirectory *copied = get_filesystem_path(to);
	RETURN_VALUE_IF_NULL(copied, FAILED);
	RETURN_VALUE_IF_NULL(copied->get_parent(), FAILED);
	folders_to_sort.insert(copied->get_parent()->get_instance_id());

	ScanProgress progress;
	_scan_fs_changes(copied, progress);
	_queue_refresh_filesystem();
	return success ? OK : FAILED;
}

void EditorFileSystem::_add_listed_folders(EditorFileSystemDirectory *parent, const PackedStringArray &folders) {
	for (const String &folder : folders) {
		const int known = parent->find_dir_index(folder);
		if (known > -1) {
			parent = parent->get_subdir(known);
			continue;
		}
		EditorFileSystemDirectory *created = heap_new(EditorFileSystemDirectory);
		created->parent = parent;
		created->name = folder;
		parent->subdirs.push_back(created);
		parent = created;
	}
}

Error EditorFileSystem::make_dir_recursive(const String &path, const String &base_path) {
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (!base_path.is_empty()) {
		const Error moved = access->change_dir(base_path);
		RETURN_VALUE_IF_MSG(moved != OK, moved, "Cannot open base directory '" + base_path + "'.");
	}
	if (access->dir_exists(path)) {
		return ERR_ALREADY_EXISTS;
	}
	const Error made = access->make_dir_recursive(path);
	if (made != OK) {
		return made;
	}

	const String made_in = access->get_current_dir();
	EditorFileSystemDirectory *parent = get_filesystem_path(made_in);
	RETURN_VALUE_IF_NULL(parent, ERR_FILE_NOT_FOUND);
	folders_to_sort.insert(parent->get_instance_id());

	_add_listed_folders(parent, path.trim_prefix(made_in).split("/", false));
	_queue_refresh_filesystem();
	return OK;
}

void EditorFileSystem::_queue_refresh_filesystem() {
	if (refresh_queued) {
		return;
	}
	refresh_queued = true;
	get_stage()->connect(CACHED_NAME("process_frame"), member_callable(this, &EditorFileSystem::_refresh_filesystem), CONNECT_ONE_SHOT);
}

void EditorFileSystem::_refresh_filesystem() {
	for (const ObjectID &id : folders_to_sort) {
		EditorFileSystemDirectory *directory = ObjectRegistry::get_instance<EditorFileSystemDirectory>(id);
		if (directory) {
			directory->subdirs.sort_custom<DirectoryComparator>();
		}
	}
	folders_to_sort.clear();

	_update_scan_actions();
	emit_signal(CACHED_NAME("filesystem_changed"));
	refresh_queued = false;
}
