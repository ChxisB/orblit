/**************************************************************************/
/*  editor_file_system_changes.cpp                                        */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"

using EditorFileSystemRules::FileTimes;

void EditorFileSystem::_note_listed_dir(ChangeScan &scan, const String &name) {
	if (name.begins_with(".")) {
		return; // Special entries and hidden folders.
	}
	EditorFileSystemDirectory *directory = scan.directory;
	const int known = directory->find_dir_index(name);
	if (known != -1) {
		directory->subdirs[known]->verified = true;
		return;
	}
	const String dir_path = scan.path.path_join(name);
	if (_should_skip_directory(dir_path)) {
		return;
	}

	ScannedDirectory scanned;
	scanned.name = name;
	scanned.full_path = dir_path;
	EditorFileSystemDirectory *created = heap_new(EditorFileSystemDirectory);
	created->parent = directory;
	created->name = name;

	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	access->change_dir(dir_path);
	const int file_count = _scan_new_dir(&scanned, access);
	scan.progress->hi += file_count;
	scan.file_delta += file_count;
	_process_file_system(&scanned, created, *scan.progress, nullptr);

	scan_actions.push_back({ ItemAction::ACTION_DIR_ADD, directory, name, created });
}

void EditorFileSystem::_note_listed_file(ChangeScan &scan, const String &name) {
	const String extension = name.get_extension().to_lower();
	if (!valid_extensions.has(extension)) {
		return;
	}
	EditorFileSystemDirectory *directory = scan.directory;
	const int known = directory->find_file_index(name);
	if (known != -1) {
		directory->files[known]->verified = true;
		return;
	}

	// A file the cache has never seen. The action adds it, and an importable one is tested right after.
	const String path = scan.path.path_join(name);
	EditorFileSystemDirectory::FileInfo *info = heap_new(EditorFileSystemDirectory::FileInfo);
	info->file = name;
	info->modified_time = FileAccess::get_modified_time(path);
	info->import_modified_time = 0;
	info->import_md5 = "";
	info->import_dest_paths = Vector<String>();
	info->type = EditorFileSystemRules::type_or_fallback(ResourceLoader::get_resource_type(path), extension, textfile_extensions, other_file_extensions);
	info->resource_script_class = ResourceLoader::get_resource_script_class(path);
	info->class_info = _get_global_script_class(info->type, path);
	info->import_valid = EditorFileSystemSupport::is_plain_type(info->type) || ResourceLoader::is_import_valid(path);
	info->import_group_file = ResourceLoader::get_import_group_file(path);

	scan_actions.push_back({ ItemAction::ACTION_FILE_ADD, directory, name, nullptr, info });
	if (_can_import_file(name)) {
		scan_actions.push_back({ ItemAction::ACTION_FILE_TEST_REIMPORT, directory, name });
	}
	scan.file_delta++;
}

bool EditorFileSystem::_diff_listing(ChangeScan &scan) {
	EditorFileSystemDirectory *directory = scan.directory;
	for (EditorFileSystemDirectory::FileInfo *info : directory->files) {
		info->verified = false;
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		subdir->verified = false;
	}
	scan.file_delta -= directory->files.size();

	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	const Error ret = access->change_dir(scan.path);
	RETURN_VALUE_IF_MSG(ret != OK, false, "Cannot change to '" + scan.path + "' folder.");

	access->list_dir_begin();
	for (String name = access->get_next(); !name.is_empty(); name = access->get_next()) {
		if (access->current_is_hidden()) {
			continue;
		}
		if (access->current_is_dir()) {
			_note_listed_dir(scan, name);
		} else {
			_note_listed_file(scan, name);
		}
	}
	access->list_dir_end();
	return true;
}

void EditorFileSystem::_queue_file_checks(ChangeScan &scan) {
	EditorFileSystemDirectory *directory = scan.directory;
	for (EditorFileSystemDirectory::FileInfo *info : directory->files) {
		if (scan.listing_changed && !info->verified) {
			scan_actions.push_back({ ItemAction::ACTION_FILE_REMOVE, directory, info->file });
			scan.file_delta--;
			continue;
		}

		// The same trust in modification times as in the full scan, so that switching back to the
		// editor does not read every .import file and hash every source again.
		const String path = scan.path.path_join(info->file);
		const uint64_t modified = FileAccess::get_modified_time(path);
		if (_can_import_file(info->file)) {
			const FileTimes cached{ info->modified_time, info->import_modified_time };
			const FileTimes current{ modified, FileAccess::get_modified_time(path + ".import") };
			if (_needs_reimport_test(cached, current, info->import_dest_paths)) {
				scan_actions.push_back({ ItemAction::ACTION_FILE_TEST_REIMPORT, directory, info->file });
			}
		} else if (modified != info->modified_time) {
			info->modified_time = modified;
			scan_actions.push_back({ ItemAction::ACTION_FILE_RELOAD, directory, info->file });
		}
		scan.progress->increment();
	}
}

void EditorFileSystem::_queue_subdir_checks(ChangeScan &scan, bool recursive) {
	for (EditorFileSystemDirectory *subdir : scan.directory->subdirs) {
		const bool vanished = scan.listing_changed && !subdir->verified;
		if (vanished || _should_skip_directory(subdir->get_path())) {
			// Every file inside is queued for removal too, so the global class names
			// of removed scripts are cleaned up when the actions run.
			scan.file_delta += _insert_actions_delete_files_directory(subdir);
			scan_actions.push_back({ ItemAction::ACTION_DIR_REMOVE, subdir });
			continue;
		}
		if (recursive) {
			_scan_fs_changes(subdir, *scan.progress);
		}
	}
}

void EditorFileSystem::_scan_fs_changes(EditorFileSystemDirectory *directory, ScanProgress &progress, bool recursive) {
	ChangeScan scan;
	scan.directory = directory;
	scan.path = directory->get_path();
	scan.progress = &progress;

	const uint64_t current_time = FileAccess::get_modified_time(scan.path);
	// Memory sticks formatted as FAT32 or exFAT report folder times that cannot be trusted.
	scan.listing_changed = current_time != directory->modified_time || using_fat32_or_exfat;
	if (scan.listing_changed) {
		directory->modified_time = current_time;
		if (!_diff_listing(scan)) {
			return;
		}
	}

	_queue_file_checks(scan);
	_queue_subdir_checks(scan, recursive);
	nb_files_total = MAX(nb_files_total + scan.file_delta, 0);
}

int EditorFileSystem::_insert_actions_delete_files_directory(EditorFileSystemDirectory *directory) {
	int removed = directory->files.size();
	for (const EditorFileSystemDirectory::FileInfo *info : directory->files) {
		scan_actions.push_back({ ItemAction::ACTION_FILE_REMOVE, directory, info->file });
	}
	for (EditorFileSystemDirectory *subdir : directory->subdirs) {
		removed += _insert_actions_delete_files_directory(subdir);
	}
	return removed;
}

void EditorFileSystem::_collect_source_changes() {
	if (!filesystem) {
		return;
	}
	EditorProgressBG background("sources", TTR("ScanSources"), 1000);
	ScanProgress progress;
	progress.progress = &background;
	progress.hi = nb_files_total;
	_scan_fs_changes(filesystem, progress);
}

void EditorFileSystem::_thread_func_sources(void *userdata) {
	EditorFileSystem *self = static_cast<EditorFileSystem *>(userdata);
	self->_collect_source_changes();
	self->scanning_changes_done.set();
}

void EditorFileSystem::scan_changes() {
	// The first scan must not be cut short by a changes scan, so the request waits for it.
	if (first_scan || scanning || scanning_changes || thread.is_started()) {
		scan_changes_pending = true;
		set_frame_enabled(true);
		return;
	}

	_update_extensions();
	sources_changed.clear();
	scanning_changes = true;
	scanning_changes_done.clear();

	if (use_threads) {
		RETURN_IF(thread_sources.is_started());
		set_frame_enabled(true);
		scan_total = 0;
		Thread::Settings settings;
		settings.priority = Thread::PRIORITY_LOW;
		thread_sources.start(_thread_func_sources, this, settings);
		return;
	}

	if (filesystem) {
		scan_total = 0;
		_collect_source_changes();
		if (_update_scan_actions()) {
			emit_signal(CACHED_NAME("filesystem_changed"));
		}
	}
	scanning_changes = false;
	scanning_changes_done.set();
	emit_signal(CACHED_NAME("sources_changed"), sources_changed.size() > 0);
}

void EditorFileSystem::_finish_changes_scan() {
	set_frame_enabled(false);
	if (thread_sources.is_started()) {
		thread_sources.wait_to_finish();
	}
	const bool changed = _update_scan_actions();
	// Same as after the full scan: the editor checks first_scan when the signals arrive.
	first_scan = false;
	scanning_changes = false;
	ResourceImporter::load_on_startup = nullptr;
	if (changed) {
		emit_signal(CACHED_NAME("filesystem_changed"));
	}
	emit_signal(CACHED_NAME("sources_changed"), sources_changed.size() > 0);
}

void EditorFileSystem::_poll_scan_threads() {
	// EditorProgress handles events recursively, and a nested poll during an import deadlocks.
	static bool polling = false;
	if (polling) {
		return;
	}
	polling = true;

	if (scanning_changes) {
		if (scanning_changes_done.is_set()) {
			_finish_changes_scan();
			if (scan_changes_pending) {
				scan_changes_pending = false;
				scan_changes();
			}
		}
	} else if (!scanning && thread.is_started()) {
		set_frame_enabled(false);
		_adopt_scanned_filesystem();
		thread.wait_to_finish();
		_finish_full_scan();
	}
	polling = false;
}

void EditorFileSystem::_stop_scan_threads() {
	Thread &active = thread.is_started() ? thread : thread_sources;
	if (use_threads && active.is_started()) {
		while (scanning) {
			OS::get_singleton()->delay_usec(1000);
		}
		active.wait_to_finish();
		PRINT_WARNING("Scan thread aborted...");
		set_frame_enabled(false);
	}

	heap_delete(filesystem);
	heap_delete(new_filesystem);
	filesystem = nullptr;
	new_filesystem = nullptr;
}

void EditorFileSystem::_notification(int what) {
	if (what == NOTIFICATION_EXIT_STAGE) {
		_stop_scan_threads();
	} else if (what == NOTIFICATION_FRAME && use_threads) {
		_poll_scan_threads();
	}
}
