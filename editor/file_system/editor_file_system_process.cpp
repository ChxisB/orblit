/**************************************************************************/
/*  editor_file_system_process.cpp                                        */

#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"

using EditorFileSystemRules::FileTimes;

void EditorFileSystem::_process_file_system(const ScannedDirectory *scanned, EditorFileSystemDirectory *directory, ScanProgress &progress, HashSet<String> *processed_files) {
	directory->modified_time = FileAccess::get_modified_time(scanned->full_path);

	for (const ScannedDirectory *child : scanned->subdirs) {
		EditorFileSystemDirectory *subdir = heap_new(EditorFileSystemDirectory);
		subdir->parent = directory;
		subdir->name = child->name;
		directory->subdirs.push_back(subdir);
		_process_file_system(child, subdir, progress, processed_files);
	}

	for (const String &name : scanned->files) {
		if (valid_extensions.has(name.get_extension().to_lower())) {
			_process_scanned_file(directory, scanned->full_path.path_join(name), processed_files);
		}
		progress.increment();
	}
}

void EditorFileSystem::_process_scanned_file(EditorFileSystemDirectory *directory, const String &path, HashSet<String> *processed_files) {
	ScannedFile file;
	file.directory = directory;
	file.info = heap_new(EditorFileSystemDirectory::FileInfo);
	file.info->file = path.get_file();
	file.path = path;
	file.cached = file_cache.getptr(path);
	file.modified_time = FileAccess::get_modified_time(path);
	directory->files.push_back(file.info);
	if (processed_files) {
		processed_files->insert(path);
	}

	if (!_can_import_file(file.info->file)) {
		_describe_plain_file(file);
	} else if (file.cached) {
		_describe_cached_import(file);
	} else {
		_describe_new_import(file);
	}
	_register_scanned_uid(file.info->uid, path);
}

void EditorFileSystem::_describe_cached_import(const ScannedFile &file) {
	EditorFileSystemDirectory::FileInfo *info = file.info;
	const String &path = file.path;
	const uint64_t import_time = FileAccess::get_modified_time(path + ".import");
	info->restore_imported(*file.cached, file.modified_time, import_time);

	// Caches written before the import hash and the output paths were stored lack both.
	if (file.cached->import_md5.is_empty()) {
		info->import_md5 = FileAccess::get_md5(path + ".import");
		info->import_dest_paths = _get_import_dest_paths(path);
	}

	// The times and the output files are enough to trust the cache. If anything differs, a test
	// action compares the hashes and the import settings and only then reimports.
	const FileTimes cached_times{ file.cached->modification_time, file.cached->import_modification_time };
	const FileTimes current_times{ file.modified_time, import_time };
	const bool times_say_test = _needs_reimport_test(cached_times, current_times, info->import_dest_paths);
	if (times_say_test || (revalidate_import_files && !ResourceFormatImporter::get_singleton()->are_import_settings_valid(path))) {
		scan_actions.push_back({ ItemAction::ACTION_FILE_TEST_REIMPORT, file.directory, info->file });
	}

	if (file.cached->type.is_empty()) {
		info->type = ResourceLoader::get_resource_type(path);
		info->resource_script_class = ResourceLoader::get_resource_script_class(path);
		info->import_group_file = ResourceLoader::get_import_group_file(path);
	}
	if (file.cached->uid == ResourceUID::INVALID_ID) {
		// An imported file always has an uid, so look for it.
		info->uid = ResourceLoader::get_resource_uid(path);
	}
}

void EditorFileSystem::_describe_new_import(const ScannedFile &file) {
	EditorFileSystemDirectory::FileInfo *info = file.info;
	const String &path = file.path;

	// One call reads the import file once, where the three separate getters would read it three times.
	ResourceFormatImporter::get_singleton()->get_resource_import_info(path, info->type, info->uid, info->import_group_file);
	info->class_info = _get_global_script_class(info->type, path);
	info->modified_time = 0;
	info->import_modified_time = 0;
	info->import_md5 = FileAccess::get_md5(path + ".import");
	info->import_dest_paths = Vector<String>();
	info->import_valid = EditorFileSystemSupport::is_plain_type(info->type) || ResourceLoader::is_import_valid(path);
	scan_actions.push_back({ ItemAction::ACTION_FILE_TEST_REIMPORT, file.directory, info->file });
}

void EditorFileSystem::_describe_plain_file(const ScannedFile &file) {
	EditorFileSystemDirectory::FileInfo *info = file.info;
	const String &path = file.path;

	if (file.cached && file.cached->modification_time == file.modified_time) {
		info->restore_plain(*file.cached, file.modified_time);
		if (first_scan && ClassRegistry::is_parent_class(info->type, CACHED_NAME("Script"))) {
			_refresh_cached_script_class(info, path);
		}
	} else {
		_read_plain_file(info, path, file.modified_time);
	}
	_ensure_uid_file(info, path);
}

void EditorFileSystem::_read_plain_file(EditorFileSystemDirectory::FileInfo *info, const String &path, uint64_t modified_time) {
	const String extension = path.get_extension().to_lower();
	info->type = EditorFileSystemRules::type_or_fallback(ResourceLoader::get_resource_type(path), extension, textfile_extensions, other_file_extensions);
	info->resource_script_class = ResourceLoader::get_resource_script_class(path);
	info->uid = ResourceLoader::get_resource_uid(path);
	info->class_info = _get_global_script_class(info->type, path);
	info->deps = _get_dependencies(path);
	info->modified_time = modified_time;
	info->import_modified_time = 0;
	info->import_md5 = "";
	info->import_dest_paths = Vector<String>();
	info->import_valid = true;

	// Files on the dependency update list are scanned only to refresh their dependencies.
	if (!dep_update_list.has(path)) {
		_queue_type_updates(path, info);
	}
}

void EditorFileSystem::_refresh_cached_script_class(EditorFileSystemDirectory::FileInfo *info, const String &path) {
	const String old_name = info->class_info.name;
	info->class_info = _get_global_script_class(info->type, path);
	const String &name = info->class_info.name;

	bool changed = old_name != name;
	if (!changed && !name.is_empty()) {
		// The class is missing from the script system, or it is registered under another path.
		changed = !ScriptSystem::is_global_class(name) || ScriptSystem::get_global_class_path(name) != path;
	}
	if (changed) {
		_queue_update_script_class(path, ScriptClassInfoUpdate::from_file_info(info));
	}
}

void EditorFileSystem::_ensure_uid_file(EditorFileSystemDirectory::FileInfo *info, const String &path) {
	if (!ResourceLoader::should_create_uid_file(path)) {
		return;
	}
	const Ref<FileAccess> uid_file = FileAccess::open(path + ".uid", FileAccess::WRITE);
	if (uid_file.is_null()) {
		return;
	}
	if (info->uid == ResourceUID::INVALID_ID) {
		info->uid = ResourceUID::get_singleton()->create_id_for_path(path);
	} else {
		PRINT_WARNING(vformat("Missing .uid file for path \"%s\". The file was re-created from cache.", path));
	}
	uid_file->store_line(ResourceUID::get_singleton()->id_to_text(info->uid));
}

void EditorFileSystem::_register_scanned_uid(ResourceUID::ID uid, const String &path) {
	if (uid == ResourceUID::INVALID_ID) {
		return;
	}
	// Only the first scan warns about duplicates. No file has moved at that point, so a clash is real.
	if (first_scan && ResourceUID::get_singleton()->has_id(uid)) {
		const String other_path = ResourceUID::get_singleton()->get_id_path(uid);
		if (other_path != path) {
			PRINT_WARNING(vformat("UID duplicate detected between %s and %s.", path, other_path));
		}
	}
	EditorFileSystemSupport::bind_uid(uid, path);
}

void EditorFileSystem::_process_removed_files(const HashSet<String> &processed_files) {
	for (const KeyValue<String, FileCache> &entry : file_cache) {
		if (processed_files.has(entry.key)) {
			continue;
		}
		const bool has_documentation = ClassRegistry::is_parent_class(entry.value.type, CACHED_NAME("Script")) || ClassRegistry::is_parent_class(entry.value.type, CACHED_NAME("Prefab"));
		if (has_documentation) {
			// Global class names are handled by the first scan before this step, so only the documentation is left.
			MutexLock lock(update_script_mutex);
			update_script_paths_documentation.insert(entry.key);
		}
	}
}

Vector<String> EditorFileSystem::_get_dependencies(const String &path) {
	// An importable file that has not been imported yet has no output to read. Asking the loader
	// would only log a missing file, which is expected on the first opening of a project.
	if (ResourceFormatImporter::get_singleton()->recognize_path(path)) {
		const String internal_path = ResourceFormatImporter::get_singleton()->get_internal_resource_path(path);
		// An empty path means an error, which the loader then reports.
		if (!internal_path.is_empty() && !FileAccess::exists(internal_path)) {
			return Vector<String>();
		}
	}

	List<String> found;
	ResourceLoader::get_dependencies(path, &found);
	Vector<String> dependencies;
	for (const String &dependency : found) {
		dependencies.push_back(dependency);
	}
	return dependencies;
}
