/**************************************************************************/
/*  editor_file_system.cpp                                                */

#include "editor_file_system.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/settings/editor_settings.h"

EditorFileSystem *EditorFileSystem::singleton = nullptr;
int EditorFileSystem::nb_files_total = 0;
EditorFileSystem::ScannedDirectory *EditorFileSystem::first_scan_root_dir = nullptr;

void EditorFileSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_filesystem"), &EditorFileSystem::get_filesystem);
	ClassRegistry::bind_method(D_METHOD("is_scanning"), &EditorFileSystem::is_scanning);
	ClassRegistry::bind_method(D_METHOD("is_importing"), &EditorFileSystem::is_importing);
	ClassRegistry::bind_method(D_METHOD("get_scanning_progress"), &EditorFileSystem::get_scanning_progress);
	ClassRegistry::bind_method(D_METHOD("scan"), &EditorFileSystem::scan);
	ClassRegistry::bind_method(D_METHOD("scan_sources"), &EditorFileSystem::scan_changes);
	ClassRegistry::bind_method(D_METHOD("update_file", "path"), &EditorFileSystem::update_file);
	ClassRegistry::bind_method(D_METHOD("get_filesystem_path", "path"), &EditorFileSystem::get_filesystem_path);
	ClassRegistry::bind_method(D_METHOD("get_file_type", "path"), &EditorFileSystem::get_file_type);
	ClassRegistry::bind_method(D_METHOD("reimport_files", "files"), &EditorFileSystem::reimport_files);

	ADD_SIGNAL(MethodInfo("filesystem_changed")); // May only be emitted on the main thread.
	ADD_SIGNAL(MethodInfo("script_classes_updated"));
	ADD_SIGNAL(MethodInfo("sources_changed", PropertyInfo(Variant::BOOL, "exist")));
	ADD_SIGNAL(MethodInfo("resources_reimporting", PropertyInfo(Variant::PACKED_STRING_ARRAY, "resources")));
	ADD_SIGNAL(MethodInfo("resources_reimported", PropertyInfo(Variant::PACKED_STRING_ARRAY, "resources")));
	ADD_SIGNAL(MethodInfo("resources_reload", PropertyInfo(Variant::PACKED_STRING_ARRAY, "resources")));
}

bool EditorFileSystem::is_scanning() const {
	return scanning || scanning_changes || first_scan;
}

float EditorFileSystem::get_scanning_progress() const {
	return scan_total;
}

void EditorFileSystem::_add_listed_extensions(const String &comma_separated, HashSet<String> &r_target) {
	for (const String &extension : comma_separated.split(",", false)) {
		// An extension that a loader already handles keeps its loader.
		if (!valid_extensions.has(extension)) {
			valid_extensions.insert(extension);
			r_target.insert(extension);
		}
	}
}

void EditorFileSystem::_update_extensions() {
	valid_extensions.clear();
	import_extensions.clear();
	textfile_extensions.clear();
	other_file_extensions.clear();

	List<String> loadable;
	ResourceLoader::get_recognized_extensions_for_type("", &loadable);
	for (const String &extension : loadable) {
		valid_extensions.insert(extension);
	}
	_add_listed_extensions(GET_EDITOR_SETTING("docks/filesystem/textfile_extensions"), textfile_extensions);
	_add_listed_extensions(GET_EDITOR_SETTING("docks/filesystem/other_file_extensions"), other_file_extensions);

	// Importers list their extensions without a dot, while file names are compared with one.
	List<String> importable;
	ResourceFormatImporter::get_singleton()->get_recognized_extensions(&importable);
	for (const String &extension : importable) {
		import_extensions.insert(extension.begins_with(".") ? extension : "." + extension);
	}
}

bool EditorFileSystem::_should_skip_directory(const String &path) {
	const String data_path = ProjectSettings::get_singleton()->get_project_data_path();
	if (path == data_path || path.begins_with(data_path + "/")) {
		return true;
	}

	if (FileAccess::exists(path.path_join("project.orblit"))) {
		// A project inside the project is left alone. The warning shows once, during the first scan.
		if (EditorFileSystem::get_singleton() == nullptr || EditorFileSystem::get_singleton()->first_scan) {
			PRINT_WARNING_ONCE(vformat("Detected another project.orblit at %s. The folder will be ignored.", path));
		}
		return true;
	}
	return FileAccess::exists(path.path_join(".oignore"));
}

ResourceUID::ID EditorFileSystem::_resource_saver_get_resource_id_for_path(const String &path, bool generate) {
	if (!path.is_resource_file() || path.begins_with(ProjectSettings::get_singleton()->get_project_data_path())) {
		// Saved outside the project files, or an internal file: no id is assigned.
		return ResourceUID::INVALID_ID;
	}

	EditorFileSystemDirectory *directory = nullptr;
	int index = -1;
	if (singleton->_find_file(path, &directory, index)) {
		const ResourceUID::ID known = directory->files[index]->uid;
		if (known != ResourceUID::INVALID_ID) {
			return known;
		}
	} else {
		// The listing can fail to find a file during a scan, but the loader still knows the id.
		const ResourceUID::ID from_loader = ResourceLoader::get_resource_uid(path);
		if (from_loader != ResourceUID::INVALID_ID) {
			return from_loader;
		}
	}
	// A new id is enough. The save notifies the file system, which then reads the real one.
	return generate ? ResourceUID::get_singleton()->create_id_for_path(path) : ResourceUID::INVALID_ID;
}

void EditorFileSystem::add_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> query) {
	RETURN_IF(import_support_queries.has(query));
	import_support_queries.push_back(query);
}

void EditorFileSystem::remove_import_format_support_query(Ref<EditorFileSystemImportFormatSupportQuery> query) {
	import_support_queries.erase(query);
}

EditorFileSystem::EditorFileSystem() {
	singleton = this;
	// Empty until the first scan fills it.
	filesystem = heap_new(EditorFileSystemDirectory);

#if defined(THREADS_ENABLED) && !defined(WEB_ENABLED)
	// A threaded scan would block the event loop of the browser and freeze the page.
	use_threads = true;
#endif

	reimport_on_missing_imported_files = GET_PROJECT_SETTING("editor/import/reimport_missing_imported_files");
	ResourceLoader::import = _resource_import;
	ResourceSaver::set_get_resource_id_for_path(_resource_saver_get_resource_id_for_path);
	// The importer calls this for resources that are loaded before the first scan has imported them.
	ResourceImporter::load_on_startup = _load_resource_on_startup;

	const String volume_type = DirAccess::create(DirAccess::ACCESS_RESOURCES)->get_filesystem_type();
	using_fat32_or_exfat = volume_type == "FAT32" || volume_type == "EXFAT";
	is_case_sensitive = DirAccess::create(DirAccess::ACCESS_FILESYSTEM)->is_case_sensitive("res://");
}

EditorFileSystem::~EditorFileSystem() {
	heap_delete(filesystem);
	filesystem = nullptr;
	ResourceSaver::set_get_resource_id_for_path(nullptr);
	singleton = nullptr;
}
