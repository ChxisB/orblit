/**************************************************************************/
/*  editor_file_system_scan.cpp                                           */

#include "core/config/project_settings.h" // IWYU pragma: keep. Android uses it.
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/class_registry.h"
#include "core/os/os.h" // IWYU pragma: keep. Android uses it.
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_cache.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/project_settings_editor.h"

namespace {

struct DirectoryListing {
	List<String> dirs;
	List<String> files;
};

DirectoryListing list_visible_entries(const Ref<DirAccess> &access) {
	DirectoryListing listing;
	const String here = access->get_current_dir();
	access->list_dir_begin();
	for (String name = access->get_next(); !name.is_empty(); name = access->get_next()) {
		if (access->current_is_hidden()) {
			continue;
		}
		if (!access->current_is_dir()) {
			listing.files.push_back(name);
		} else if (!name.begins_with(".") && !EditorFileSystem::_should_skip_directory(here.path_join(name))) {
			listing.dirs.push_back(name);
		}
	}
	access->list_dir_end();

	listing.dirs.sort_custom<FileNoCaseComparator>();
	listing.files.sort_custom<FileNoCaseComparator>();
	return listing;
}

// Imported sources keep their uid in the .import file. Other files keep it in their own header.
ResourceUID::ID uid_of_source(const String &path, bool is_imported) {
	if (!is_imported) {
		return ResourceLoader::get_resource_uid(path);
	}
	if (!FileAccess::exists(path + ".import")) {
		return ResourceUID::INVALID_ID;
	}
	return ResourceFormatImporter::get_singleton()->get_resource_uid(path);
}

bool is_script_extension(const String &extension) {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		if (ScriptSystem::get_language(i)->get_extension() == extension) {
			return true;
		}
	}
	return false;
}

#ifdef ANDROID_ENABLED
// Media apps list project assets unless the folder has a marker file. Version 30 handles the marker badly.
void hide_assets_from_media_apps() {
	if (OS::get_singleton()->get_version().get_slicec('.', 0) == "30") {
		return;
	}
	const String marker = ProjectSettings::get_singleton()->get_resource_path().path_join(".nomedia");
	if (FileAccess::exists(marker)) {
		return;
	}
	const Ref<FileAccess> file = FileAccess::open(marker, FileAccess::WRITE);
	if (file.is_null()) {
		PRINT_ERROR("Couldn't create .nomedia in project path."); // Not critical.
		return;
	}
	file->close();
}
#endif

} // namespace

EditorFileSystem::ScannedDirectory::~ScannedDirectory() {
	for (ScannedDirectory *child : subdirs) {
		heap_delete(child);
	}
}

void EditorFileSystem::ScanProgress::increment() {
	current++;
	const float fraction = current / MAX(hi, 1.0f);
	if (progress) {
		progress->step(fraction * 1000.0f);
	}
	singleton->scan_total = fraction;
}

String EditorFileSystem::_settings_file(const String &file_name) {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join(file_name);
}

int EditorFileSystem::_scan_new_subdir(ScannedDirectory *parent, Ref<DirAccess> &access, const String &enclosing, const String &name) {
	if (access->change_dir(name) != OK) {
		PRINT_ERROR("Cannot go into subdir '" + name + "'.");
		return 0;
	}
	const String entered = access->get_current_dir();
	if (entered == enclosing || !entered.begins_with(enclosing)) {
		// A link that leads out of the folder or back to it would recurse forever.
		access->change_dir(enclosing);
		return 0;
	}

	ScannedDirectory *child = heap_new(ScannedDirectory);
	child->name = name;
	child->full_path = parent->full_path.path_join(name);
	const int file_count = _scan_new_dir(child, access);
	parent->subdirs.push_back(child);
	access->change_dir("..");
	return file_count;
}

int EditorFileSystem::_scan_new_dir(ScannedDirectory *scanned, Ref<DirAccess> &access) {
	const String enclosing = access->get_current_dir();
	const DirectoryListing listing = list_visible_entries(access);

	int file_count = listing.files.size();
	for (const String &name : listing.dirs) {
		file_count += _scan_new_subdir(scanned, access, enclosing, name);
	}
	scanned->files = listing.files;
	return file_count;
}

void EditorFileSystem::_collect_paths(const ScannedDirectory &in_scanned, const String &in_extension, Vector<String> &out_paths) {
	for (const String &file : in_scanned.files) {
		if (file.get_extension() == in_extension) {
			out_paths.push_back(in_scanned.full_path.path_join(file));
		}
	}
	for (const ScannedDirectory *child : in_scanned.subdirs) {
		_collect_paths(*child, in_extension, out_paths);
	}
}

Vector<String> EditorFileSystem::find_files_on_disk(const String &in_extension) {
	Vector<String> paths;
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	ScannedDirectory root;
	root.full_path = "res://";
	_scan_new_dir(&root, access);
	_collect_paths(root, in_extension, paths);
	return paths;
}

void EditorFileSystem::_load_first_scan_root_dir() {
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	first_scan_root_dir = heap_new(ScannedDirectory);
	first_scan_root_dir->full_path = "res://";
	nb_files_total = _scan_new_dir(first_scan_root_dir, access);
}

void EditorFileSystem::_scan_for_uid_directory(const ScannedDirectory *scanned, const HashSet<String> &importable_extensions) {
	for (const ScannedDirectory *child : scanned->subdirs) {
		_scan_for_uid_directory(child, importable_extensions);
	}
	for (const String &file : scanned->files) {
		const String extension = file.get_extension().to_lower();
		if (extension == "uid" || extension == "import") {
			continue;
		}
		const String path = scanned->full_path.path_join(file);
		const ResourceUID::ID uid = uid_of_source(path, importable_extensions.has(extension));
		if (uid != ResourceUID::INVALID_ID && !ResourceUID::get_singleton()->has_id(uid)) {
			ResourceUID::get_singleton()->add_id(uid, path);
		}
	}
}

void EditorFileSystem::scan_for_uid() {
	_load_first_scan_root_dir();

	List<String> recognized;
	ResourceFormatImporter::get_singleton()->get_recognized_extensions(&recognized);
	HashSet<String> importable;
	for (const String &extension : recognized) {
		importable.insert(extension);
	}
	_scan_for_uid_directory(first_scan_root_dir, importable);

	// One pass is enough, so the startup hook is released.
	ResourceUID::scan_for_uid_on_startup = nullptr;
}

void EditorFileSystem::_first_scan_process_scripts(const ScannedDirectory *scanned, FirstScanFindings &findings) {
	for (const ScannedDirectory *child : scanned->subdirs) {
		_first_scan_process_scripts(child, findings);
	}
	for (const String &file : scanned->files) {
		const String extension = file.get_extension().to_lower();
		const bool may_be_script = is_script_extension(extension);
		const bool may_be_native = findings.native_extension_extensions.find(extension) != nullptr;
		if (!may_be_script && !may_be_native) {
			continue;
		}

		// Some loaders read the file to tell its type, which is slow on large projects.
		// Only candidates are asked.
		const String path = scanned->full_path.path_join(file);
		const String type = ResourceLoader::get_resource_type(path);
		if (may_be_script && ClassRegistry::is_parent_class(type, CACHED_NAME("Script"))) {
			const ScriptClassInfo info = _get_global_script_class(type, path);
			ScriptClassInfoUpdate update(info);
			update.type = type;
			_register_global_class_script(path, path, update);
			if (!info.name.is_empty()) {
				findings.class_names.insert(info.name);
			}
		}
		if (may_be_native && type == CACHED_NAME("NativeExtension")) {
			findings.extensions.insert(path);
		}
	}
}

void EditorFileSystem::_first_scan_filesystem() {
	EditorProgress progress("first_scan_filesystem", TTR("Project initialization"), 5);
	if (!first_scan_root_dir) {
		progress.step(TTR("Scanning file structure..."), 0, true);
		_load_first_scan_root_dir();
	}

	// Global class names are read from the scripts themselves, so they are valid even when the
	// class cache file is missing or broken. Extensions are collected in the same pass.
	progress.step(TTR("Loading global class names..."), 1, true);
	FirstScanFindings findings;
	ResourceLoader::get_recognized_extensions_for_type("NativeExtension", &findings.native_extension_extensions);
	_first_scan_process_scripts(first_scan_root_dir, findings);

	// Classes of scripts that no longer exist would leave stale paths in the script system.
	const bool removed_classes = _remove_invalid_global_class_names(findings.class_names);
	if (!findings.class_names.is_empty() || removed_classes) {
		EditorNode::get_editor_data().script_class_save_global_classes();
	}

	// Extensions load now so that their types, classes and importers exist before plugins,
	// autoloads and the import step need them. A restart cannot be required this early.
	progress.step(TTR("Verifying NativeExtensions..."), 2, true);
	NativeExtensionManager::get_singleton()->ensure_extensions_loaded(findings.extensions);

	// Autoloads and plugins may use global class names, so they come after the names are loaded.
	progress.step(TTR("Creating autoload scripts..."), 3, true);
	ProjectSettingsEditor::get_singleton()->init_autoloads();

	progress.step(TTR("Initializing plugins..."), 4, true);
	EditorNode::get_singleton()->init_plugins();

	progress.step(TTR("Starting file scan..."), 5, true);
}

void EditorFileSystem::_load_filesystem_cache() {
	const Ref<FileAccess> file = FileAccess::open(_settings_file(CACHE_FILE_NAME), FileAccess::READ);
	if (file.is_null()) {
		return;
	}

	// The first line holds the import settings hash. It matters only on the first scan, so that
	// changing a setting does not force a full reimport in the middle of a session.
	const String settings_version = file->get_line().strip_edges();
	if (first_scan) {
		filesystem_settings_version_for_import = settings_version;
		if (settings_version != ResourceFormatImporter::get_singleton()->get_import_settings_hash()) {
			revalidate_import_files = true;
		}
	}

	String directory;
	while (!file->eof_reached()) {
		const String line = file->get_line().strip_edges();
		if (line.is_empty()) {
			continue;
		}
		if (EditorFileSystemCache::is_directory_line(line)) {
			CONTINUE_IF(!EditorFileSystemCache::read_directory_line(line, directory));
			continue;
		}
		String path;
		FileCache entry;
		CONTINUE_IF(!EditorFileSystemCache::read_file_line(line, directory, path, entry));
		file_cache[path] = entry;
	}
}

void EditorFileSystem::_load_late_update_list() {
	const String list_path = _settings_file(LATE_UPDATE_FILE_NAME);
	if (!first_scan || !FileAccess::exists(list_path)) {
		return;
	}

	const Ref<FileAccess> list = FileAccess::open(list_path, FileAccess::READ);
	if (list.is_valid()) {
		for (String line = list->get_line().strip_edges(); !line.is_empty(); line = list->get_line().strip_edges()) {
			dep_update_list.insert(line);
			// Without its cache entry the file is read again, which refreshes its dependencies.
			file_cache.erase(line);
		}
	}
	// The list is used once.
	DirAccess::create(DirAccess::ACCESS_RESOURCES)->remove(list_path);
}

void EditorFileSystem::_forget_scan_caches() {
	dep_update_list.clear();
	file_cache.clear();
}

void EditorFileSystem::_scan_first_run(ScanProgress &progress) {
	ResourceUID::get_singleton()->copy_and_clear_cache();
	ResourceUID::scan_for_uid_on_startup = nullptr;

	HashSet<String> processed_files;
	_process_file_system(first_scan_root_dir, new_filesystem, progress, &processed_files);
	_process_removed_files(processed_files);
	_forget_scan_caches();

	heap_delete(first_scan_root_dir);
	first_scan_root_dir = nullptr;
}

void EditorFileSystem::_scan_later_run(ScanProgress &progress) {
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	ScannedDirectory root;
	root.full_path = "res://";
	nb_files_total = _scan_new_dir(&root, access);

	_process_file_system(&root, new_filesystem, progress, nullptr);
	_forget_scan_caches();
	// After the first scan the cache is written from the main thread once the import is done.
	_save_filesystem_cache();
}

void EditorFileSystem::_scan_filesystem() {
	// On the first scan the root folder listing comes from _first_scan_filesystem.
	RETURN_IF(!scanning || new_filesystem || (first_scan && !first_scan_root_dir));

	sources_changed.clear();
	file_cache.clear();
	_load_filesystem_cache();
	_load_late_update_list();

	EditorProgressBG background("efs", "ScanFS", 1000);
	ScanProgress progress;
	progress.hi = nb_files_total;
	progress.progress = &background;

	new_filesystem = heap_new(EditorFileSystemDirectory);
	new_filesystem->parent = nullptr;

	if (first_scan) {
		_scan_first_run(progress);
	} else {
		_scan_later_run(progress);
	}
	scanning = false;
}

void EditorFileSystem::_write_cache_directory(const EditorFileSystemDirectory *directory, const Ref<FileAccess> &file) {
	if (!directory) {
		return;
	}
	file->store_line(EditorFileSystemCache::directory_line(directory->get_path(), directory->modified_time));
	for (const EditorFileSystemDirectory::FileInfo *info : directory->files) {
		if (!info->import_group_file.is_empty()) {
			group_file_cache.insert(info->import_group_file);
		}
		file->store_line(EditorFileSystemCache::file_line(info->file, info->cache_entry()));
	}
	for (const EditorFileSystemDirectory *child : directory->subdirs) {
		_write_cache_directory(child, file);
	}
}

void EditorFileSystem::_save_filesystem_cache() {
	group_file_cache.clear();

	const String cache_path = _settings_file(CACHE_FILE_NAME);
	const Ref<FileAccess> file = FileAccess::open(cache_path, FileAccess::WRITE);
	RETURN_IF_MSG(file.is_null(), "Cannot create file '" + cache_path + "'. Check user write permissions.");

	file->store_line(filesystem_settings_version_for_import);
	_write_cache_directory(filesystem, file);
}

void EditorFileSystem::_thread_func(void *userdata) {
	static_cast<EditorFileSystem *>(userdata)->_scan_filesystem();
}

void EditorFileSystem::_adopt_scanned_filesystem() {
	ResourceUID::get_singleton()->clear_copy();
	heap_delete(filesystem);
	filesystem = new_filesystem;
	new_filesystem = nullptr;
}

void EditorFileSystem::_finish_full_scan() {
	_update_scan_actions();
	// Icons are loaded now so the file system dock can show them.
	_update_files_icon_path();
	scanning = false;
	// Clearing first_scan before the signals lets the editor see that the first scan is over
	// when it decides whether to start an export.
	first_scan = false;
	ResourceImporter::load_on_startup = nullptr;
	emit_signal(CACHED_NAME("filesystem_changed"));
	emit_signal(CACHED_NAME("sources_changed"), sources_changed.size() > 0);
}

void EditorFileSystem::scan() {
	if (scanning || scanning_changes || thread.is_started()) {
		return;
	}

	// The first scan runs on the main thread. Plugins and autoloads are nodes, so they must be
	// added from here, and the rest of the scan waits until they are loaded.
	if (first_scan) {
		_first_scan_filesystem();
#ifdef ANDROID_ENABLED
		hide_assets_from_media_apps();
#endif
	}

	_update_extensions();

	scanning = true;
	scan_total = 0;
	if (!use_threads) {
		_scan_filesystem();
		_adopt_scanned_filesystem();
		_finish_full_scan();
		return;
	}
	set_frame_enabled(true);
	Thread::Settings settings;
	settings.priority = Thread::PRIORITY_LOW;
	thread.start(_thread_func, this, settings);
}
