/**************************************************************************/
/*  filesystem_dock_move.cpp                                              */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_dock_move_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/plugins/editor_resource_conversion_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/line_edit.h"

namespace {

using FileSystemDockMove::MoveVerdict;

void restore_edited_name(TreeItem *in_item, int in_column, const String &in_name) {
	if (in_item) {
		in_item->set_text(in_column, in_name);
	}
}

// Import settings and the unique id of a file move together with the file.
void move_sidecar_files(const Ref<DirAccess> &in_access, const String &in_old_path, const String &in_new_path) {
	for (const char *suffix : { ".import", ".uid" }) {
		if (!FileAccess::exists(in_old_path + suffix)) {
			continue;
		}
		if (in_access->rename(in_old_path + suffix, in_new_path + suffix) != OK) {
			EditorNode::get_singleton()->add_io_error(TTR("Error moving:") + "\n" + in_old_path + suffix + "\n");
		}
	}
}

// An open scene keeps its tab and gets the new file path.
void retarget_open_scenes(const Vector<String> &in_old_files, const String &in_old_path, const String &in_new_path, bool in_is_file) {
	EditorData &data = EditorNode::get_editor_data();
	for (const String &old_file : in_old_files) {
		const String new_file = in_is_file ? in_new_path : old_file.replace_first(in_old_path, in_new_path);
		if (ResourceLoader::get_resource_type(new_file) != "Prefab" || !EditorNode::get_singleton()->is_scene_open(old_file)) {
			continue;
		}
		for (int i = 0; i < data.get_edited_scene_count(); i++) {
			if (data.get_scene_path(i) == old_file) {
				data.get_edited_scene_root(i)->set_scene_file_path(new_file);
				EditorNode::get_singleton()->save_editor_layout_delayed();
				break;
			}
		}
	}
}

// A sub-resource path is the file path, then "::", then the id of the sub-resource.
void repoint_cached_resources(const HashMap<String, String> &in_renames) {
	List<Ref<Resource>> cached;
	ResourceCache::get_cached_resources(&cached);
	for (const Ref<Resource> &resource : cached) {
		const String full_path = resource->get_path();
		const int separator = full_path.find("::");
		const String file_part = separator >= 0 ? full_path.substr(0, separator) : full_path;
		const String id_part = separator >= 0 ? full_path.substr(separator) : String();
		if (in_renames.has(file_part)) {
			resource->set_path(in_renames[file_part] + id_part);
		}
	}
}

void remap_file_settings(const HashMap<String, String> &in_renames) {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const HashMap<StringName, PropertyInfo> infos(settings->get_custom_property_info());
	for (const KeyValue<StringName, PropertyInfo> &info : infos) {
		if (info.value.hint != PROPERTY_HINT_FILE && info.value.hint != PROPERTY_HINT_FILE_PATH) {
			continue;
		}
		const String old_path = GET_PROJECT_SETTING(info.key);
		if (in_renames.has(old_path)) {
			settings->set_setting(info.key, in_renames[old_path]);
		}
	}
}

// A leading star marks a singleton, so the path after the star is the one that moved.
void remap_autoloads(const HashMap<String, String> &in_renames) {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	List<PropertyInfo> properties;
	settings->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (!property.name.begins_with("globals/")) {
			continue;
		}
		const String autoload = GET_PROJECT_SETTING(property.name);
		const String singleton_path = autoload.substr(1);
		if (in_renames.has(autoload)) {
			settings->set_setting(property.name, in_renames[autoload]);
		} else if (autoload.begins_with("*") && in_renames.has(singleton_path)) {
			settings->set_setting(property.name, "*" + in_renames[singleton_path]);
		}
	}
}

void report_duplicate_error(Error in_error, const String &in_title, const String &in_old_path, const String &in_new_path) {
	if (in_error != OK) {
		EditorNode::get_singleton()->add_io_error(in_title + "\n" + in_old_path + U" → " + in_new_path + ": " + TTR(error_names[in_error]) + "\n");
	}
}

} // namespace

void FileSystemDock::_report_move_verdict(FileSystemDockMove::MoveVerdict in_verdict, const String &in_old_path) const {
	switch (in_verdict) {
		case MoveVerdict::RESOURCE_ROOT:
			EditorNode::get_singleton()->add_io_error(TTR("Cannot move/rename resources root."));
			break;
		case MoveVerdict::INTO_ITSELF:
			EditorNode::get_singleton()->add_io_error(TTR("Cannot move a folder into itself.") + "\n" + in_old_path + "\n");
			break;
		case MoveVerdict::PROCEED:
		case MoveVerdict::SAME_PATH:
			break;
	}
}

void FileSystemDock::_try_move_item(const FileOrFolder &in_item, const String &in_new_path,
		HashMap<String, String> &in_file_renames, HashMap<String, String> &in_folder_renames) {
	const String old_path = FileSystemDockMove::as_move_path(in_item.is_file, in_item.path);
	const String new_path = FileSystemDockMove::as_move_path(in_item.is_file, in_new_path);
	const MoveVerdict verdict = FileSystemDockMove::judge_move(old_path, new_path, in_item.is_file);
	if (verdict != MoveVerdict::PROCEED) {
		_report_move_verdict(verdict, old_path);
		return;
	}

	// The paths that change as a result of this move.
	Vector<String> file_changed_paths;
	Vector<String> folder_changed_paths;
	if (in_item.is_file) {
		file_changed_paths.push_back(old_path);
	} else {
		folder_changed_paths.push_back(old_path);
		_get_all_items_in_dir(EditorFileSystem::get_singleton()->get_filesystem_path(old_path), file_changed_paths, folder_changed_paths);
	}

	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	print_verbose("Moving " + old_path + " -> " + new_path);
	if (access->rename(old_path, new_path) != OK) {
		EditorNode::get_singleton()->add_io_error(TTR("Error moving:") + "\n" + old_path + "\n");
		return;
	}
	if (in_item.is_file) {
		move_sidecar_files(access, old_path, new_path);
	}
	retarget_open_scenes(file_changed_paths, old_path, new_path, in_item.is_file);

	// A rename counts as a changed dependency only once the move worked.
	for (const String &changed : file_changed_paths) {
		in_file_renames[changed] = changed.replace_first(old_path, new_path);
		print_verbose("  Remap: " + changed + " -> " + in_file_renames[changed]);
		emit_signal(CACHED_NAME("files_moved"), changed, in_file_renames[changed]);
	}
	for (const String &changed : folder_changed_paths) {
		const String moved = changed.replace_first(old_path, new_path);
		in_folder_renames[changed] = moved;
		emit_signal(CACHED_NAME("folder_moved"), changed, moved.substr(0, moved.length() - 1));
	}
}

void FileSystemDock::_try_duplicate_item(const FileOrFolder &in_item, const String &in_new_path) const {
	const String old_path = FileSystemDockMove::as_move_path(in_item.is_file, in_item.path);
	const String new_path = FileSystemDockMove::as_move_path(in_item.is_file, in_new_path);
	const MoveVerdict verdict = FileSystemDockMove::judge_move(old_path, new_path, in_item.is_file);
	if (verdict != MoveVerdict::PROCEED) {
		_report_move_verdict(verdict, old_path);
		return;
	}

	EditorFileSystem *file_system = EditorFileSystem::get_singleton();
	if (!in_item.is_file) {
		report_duplicate_error(file_system->copy_directory(old_path, new_path), TTR("Error duplicating directory:"), old_path, new_path);
		return;
	}
	print_verbose("Duplicating " + old_path + " -> " + new_path);
	file_system->make_dir_recursive(in_new_path.get_base_dir());
	report_duplicate_error(file_system->copy_file(old_path, new_path), TTR("Error duplicating:"), old_path, new_path);
}

void FileSystemDock::_update_resource_paths_after_move(const HashMap<String, String> &in_renames) const {
	repoint_cached_resources(in_renames);

	Vector<String> files_to_update;
	const auto add_once = [&files_to_update](const String &in_path) {
		if (!files_to_update.has(in_path)) {
			files_to_update.push_back(in_path);
		}
	};
	for (const KeyValue<String, String> &rename : in_renames) {
		add_once(rename.key);
		add_once(rename.value);
	}
	print_verbose("FileSystem: updating file infos.");
	EditorFileSystem::get_singleton()->update_files(files_to_update);
}

void FileSystemDock::_update_dependencies_after_move(const HashMap<String, String> &in_renames, const HashSet<String> &in_file_owners) const {
	// The file system still lists the old paths. The loader can read the new ones without a rescan.
	EditorData &editor_data = EditorNode::get_editor_data();
	// The scene that is open now reloads first.
	const String edited_scene_path = editor_data.get_scene_path(editor_data.get_edited_scene());
	List<String> scenes_to_reload;
	for (const String &owner : in_file_owners) {
		// No rescan has run, so the owner can still carry its old path.
		const HashMap<String, String>::ConstIterator renamed = in_renames.find(owner);
		const String file = renamed ? renamed->value : owner;
		print_verbose("Remapping dependencies for: " + file);
		if (ResourceLoader::rename_dependencies(file, in_renames) != OK) {
			EditorNode::get_singleton()->add_io_error(TTR("Unable to update dependencies for:") + "\n" + owner + "\n");
			continue;
		}
		if (ResourceLoader::get_resource_type(file) != "Prefab" || editor_data.get_edited_scene_from_path(file) == -1) {
			continue;
		}
		if (file == edited_scene_path) {
			scenes_to_reload.push_front(file);
		} else {
			scenes_to_reload.push_back(file);
		}
	}

	for (const String &scene : scenes_to_reload) {
		EditorNode::get_singleton()->reload_scene(scene);
	}
}

void FileSystemDock::_update_project_settings_after_move(const HashMap<String, String> &in_renames, const HashMap<String, String> &in_folders_renames) {
	remap_file_settings(in_renames);
	remap_autoloads(in_renames);
	if (in_renames.has(main_scene_path)) {
		main_scene_path = in_renames[main_scene_path];
	}

	for (const KeyValue<String, String> &rename : in_folders_renames) {
		if (assigned_folder_colors.has(rename.key)) {
			assigned_folder_colors[rename.value] = assigned_folder_colors[rename.key];
			assigned_folder_colors.erase(rename.key);
		}
	}
	ProjectSettings::get_singleton()->save();
}

void FileSystemDock::_update_favorites_after_move(const HashMap<String, String> &in_files_renames, const HashMap<String, String> &in_folders_renames) const {
	EditorSettings *settings = EditorSettings::get_singleton();
	Vector<String> moved_favorites;
	for (const String &favorite : settings->get_favorites()) {
		if (in_folders_renames.has(favorite)) {
			moved_favorites.push_back(in_folders_renames[favorite]);
		} else if (in_files_renames.has(favorite)) {
			moved_favorites.push_back(in_files_renames[favorite]);
		} else {
			moved_favorites.push_back(favorite);
		}
	}
	settings->set_favorites(moved_favorites);

	HashMap<String, PackedStringArray> favorite_properties = settings->get_favorite_properties();
	for (const KeyValue<String, String> &rename : in_files_renames) {
		if (favorite_properties.has(rename.key)) {
			favorite_properties.replace_key(rename.key, rename.value);
		}
	}
	settings->set_favorite_properties(favorite_properties);
}

void FileSystemDock::_refresh_after_move(const HashMap<String, String> &in_file_renames, const HashMap<String, String> &in_folder_renames, const HashSet<String> &in_file_owners) {
	// The updates can switch the scene tab. The user stays on the tab they had.
	const int current_tab = EditorSceneTabs::get_singleton()->get_current_tab();
	_update_resource_paths_after_move(in_file_renames);
	_update_dependencies_after_move(in_file_renames, in_file_owners);
	_update_project_settings_after_move(in_file_renames, in_folder_renames);
	_update_favorites_after_move(in_file_renames, in_folder_renames);
	EditorSceneTabs::get_singleton()->set_current_tab(current_tab);
}

String FileSystemDock::_get_unique_name(const FileOrFolder &in_entry, const String &in_at_path) const {
	// The pattern takes the counter at "%d".
	String candidate;
	String pattern;
	if (in_entry.is_file) {
		candidate = in_at_path.path_join(in_entry.path.get_file());
		pattern = candidate.get_basename() + " (%d)." + candidate.get_extension();
	} else {
		const PackedStringArray parts = in_entry.path.split("/");
		candidate = in_at_path.path_join(parts[parts.size() - 2]);
		pattern = candidate + " (%d)";
	}

	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (int counter = 2; access->file_exists(candidate) || access->dir_exists(candidate); counter++) {
		candidate = vformat(pattern, counter);
	}
	return candidate;
}

bool FileSystemDock::_has_unknown_extension(const String &in_new_name) const {
	if (!to_rename.is_file || to_rename.path.get_extension() == in_new_name.get_extension()) {
		return false;
	}
	return !EditorFileSystem::get_singleton()->get_valid_extensions().find(in_new_name.get_extension());
}

void FileSystemDock::_show_name_problem(FileSystemDockMove::NameProblem in_problem) {
	using FileSystemDockMove::NameProblem;
	EditorNode *editor = EditorNode::get_singleton();
	switch (in_problem) {
		case NameProblem::EMPTY:
			editor->show_warning(TTRC("No name provided."));
			break;
		case NameProblem::INVALID_CHARACTERS:
			editor->show_warning(TTRC("Name contains invalid characters."));
			break;
		case NameProblem::LEADING_DOT:
			editor->show_warning(TTRC("This filename begins with a dot rendering the file invisible to the editor.\nIf you want to rename it anyway, use your operating system's file manager."));
			break;
		case NameProblem::UNKNOWN_EXTENSION:
			unrecognized_ext_dialog->popup_centered_clamped();
			break;
		case NameProblem::NONE:
			break;
	}
}

bool FileSystemDock::_rename_target_is_taken(const String &in_old_path, const String &in_new_path) const {
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	const bool exists = access->file_exists(in_new_path) || access->dir_exists(in_new_path);
	return FileSystemDockMove::name_is_taken(exists, access->is_case_sensitive(in_new_path.get_base_dir()), in_new_path, in_old_path);
}

void FileSystemDock::_rename_operation_confirm(bool in_from_tree) {
	TreeItem *edited = tree->get_edited();
	const int column = tree->get_edited_column();
	const String new_name = (in_from_tree ? edited->get_text(column) : files->get_edit_text()).strip_edges();
	const String old_name = to_rename.is_file ? to_rename.path.get_file() : to_rename.path.left(-1).get_file();

	const FileSystemDockMove::NameProblem problem = FileSystemDockMove::classify_new_name(new_name, _has_unknown_extension(new_name));
	if (problem != FileSystemDockMove::NameProblem::NONE) {
		_show_name_problem(problem);
		restore_edited_name(edited, column, old_name);
		return;
	}

	const String old_path = to_rename.path.trim_suffix("/");
	const String new_path = old_path.get_base_dir().path_join(new_name);
	if (old_path == new_path) {
		return;
	}
	if (EditorFileSystem::get_singleton()->is_group_file(old_path)) {
		EditorFileSystem::get_singleton()->move_group_file(old_path, new_path);
	}
	if (_rename_target_is_taken(old_path, new_path)) {
		EditorNode::get_singleton()->show_warning(TTRC("A file or folder with this name already exists."));
		restore_edited_name(edited, column, old_name);
		return;
	}

	HashSet<String> file_owners; // The files that use these moved/renamed resource files.
	_before_move({ to_rename }, file_owners);
	HashMap<String, String> file_renames;
	HashMap<String, String> folder_renames;
	_try_move_item(to_rename, new_path, file_renames, folder_renames);
	_refresh_after_move(file_renames, folder_renames, file_owners);

	if (edited) {
		current_path = new_path;
		current_path_line_edit->set_text(current_path);
	}
	print_verbose("FileSystem: calling rescan.");
	_rescan();
}

void FileSystemDock::_duplicate_operation_confirm(const String &in_path) {
	const String base_dir = in_path.trim_suffix("/").get_base_dir();
	if (!DirAccess::dir_exists_absolute(base_dir)) {
		const Error err = EditorFileSystem::get_singleton()->make_dir_recursive(base_dir);
		if (err != OK) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("Could not create base directory: %s"), TTR(error_names[err])));
			return;
		}
	}
	_try_duplicate_item(to_duplicate, in_path);
}

void FileSystemDock::_move_confirm() {
	if (confirm_before_move_checkbox->is_pressed()) {
		EditorSettings::get_singleton()->set("docks/filesystem/ask_before_moving_files", false);
		confirm_before_move_checkbox->set_pressed(false);
	}
	_move_operation_confirm(confirm_move_to_dir, confirm_to_copy);
}

void FileSystemDock::_overwrite_dialog_action(bool in_overwrite) {
	overwrite_dialog->hide();
	_move_operation_confirm(to_move_path, to_move_or_copy, in_overwrite ? OVERWRITE_REPLACE : OVERWRITE_RENAME);
}

bool FileSystemDock::_converts_to_selected_target(const Ref<EditorResourceConversionPlugin> &in_conversion) const {
	int target_id = 0;
	for (const String &target : cached_valid_conversion_targets) {
		if (target_id == selected_conversion_id) {
			return in_conversion->converts_to() == target;
		}
		target_id++;
	}
	return false;
}

void FileSystemDock::_save_converted_resources(const Vector<Ref<Resource>> &in_originals, const Vector<Ref<Resource>> &in_converted) {
	for (int i = 0; i < in_converted.size(); i++) {
		const Ref<Resource> original = in_originals.get(i);
		const Ref<Resource> converted = in_converted.get(i);

		// Plugins hear that the original is gone. The converted resource takes its path.
		emit_signal(CACHED_NAME("file_removed"), original->get_path());
		converted->set_path(original->get_path(), true);
		ResourceSaver::save(converted);
	}
}

void FileSystemDock::_convert_dialog_action() {
	Vector<Ref<Resource>> selected_resources;
	for (const String &path : to_convert) {
		Ref<Resource> resource = ResourceLoader::load(path);
		RETURN_IF(resource.is_null());
		selected_resources.push_back(resource);
	}

	Vector<Ref<Resource>> converted_resources;
	HashSet<Ref<Resource>> resources_to_erase_history_for;
	for (const Ref<Resource> &resource : selected_resources) {
		for (const Ref<EditorResourceConversionPlugin> &conversion : EditorNode::get_singleton()->find_resource_conversion_plugin_for_resource(resource)) {
			if (!_converts_to_selected_target(conversion)) {
				continue;
			}
			const Ref<Resource> converted = conversion->convert(resource);
			RETURN_IF(converted.is_null());
			RETURN_IF(resource.is_null());
			converted_resources.push_back(converted);
			resources_to_erase_history_for.insert(resource);
		}
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (const Ref<Resource> &resource : resources_to_erase_history_for) {
		undo_redo->clear_history(true, undo_redo->get_history_id_for_object(resource.ptr()));
	}
	// Resources that sit in node properties of the open scenes are swapped too.
	EditorNode::get_singleton()->replace_resources_in_scenes(selected_resources, converted_resources);
	_save_converted_resources(selected_resources, converted_resources);
}

Vector<String> FileSystemDock::_check_existing() {
	Vector<String> conflicting_items;
	for (const FileOrFolder &item : to_move) {
		const String old_path = item.path.trim_suffix("/");
		const String new_path = to_move_path.path_join(old_path.get_file());
		const bool taken = item.is_file ? FileAccess::exists(new_path) : DirAccess::exists(new_path);
		if (taken) {
			conflicting_items.push_back(old_path);
		}
	}
	return conflicting_items;
}

void FileSystemDock::_show_overwrite_dialog(const Vector<String> &in_conflicts, bool in_copy) {
	overwrite_dialog_header->set_text(vformat(TTR("The following files or folders conflict with items in the target location '%s':"), to_move_path));
	overwrite_dialog_file_list->set_text(String("\n").join(in_conflicts));
	overwrite_dialog_footer->set_text(in_copy ? TTRC("Do you wish to overwrite them or rename the copied files?") : TTRC("Do you wish to overwrite them or rename the moved files?"));
	overwrite_dialog->popup_centered_ratio(0.6);
}

Vector<String> FileSystemDock::_get_move_targets(const String &in_to_path, bool in_rename_on_conflict) const {
	Vector<String> targets;
	for (const FileOrFolder &item : to_move) {
		targets.push_back(in_rename_on_conflict ? _get_unique_name(item, in_to_path) : in_to_path.path_join(item.path.trim_suffix("/").get_file()));
	}
	return targets;
}

void FileSystemDock::_copy_items_to(const Vector<String> &in_new_paths) {
	for (int i = 0; i < to_move.size(); i++) {
		if (to_move[i].path != in_new_paths[i]) {
			_try_duplicate_item(to_move[i], in_new_paths[i]);
			select_after_scan = in_new_paths[i];
		}
	}
}

void FileSystemDock::_move_items_to(const String &in_to_path, const Vector<String> &in_new_paths) {
	for (int i = 0; i < to_move.size(); i++) {
		if (to_move[i].is_file && EditorFileSystem::get_singleton()->is_group_file(to_move[i].path)) {
			EditorFileSystem::get_singleton()->move_group_file(to_move[i].path, in_new_paths[i]);
		}
	}

	HashSet<String> file_owners; // The files that use these moved/renamed resource files.
	_before_move(to_move, file_owners);

	bool is_moved = false;
	HashMap<String, String> file_renames;
	HashMap<String, String> folder_renames;
	for (int i = 0; i < to_move.size(); i++) {
		if (to_move[i].path != in_new_paths[i]) {
			_try_move_item(to_move[i], in_new_paths[i], file_renames, folder_renames);
			is_moved = true;
		}
	}
	if (!is_moved) {
		return;
	}

	_refresh_after_move(file_renames, folder_renames, file_owners);
	print_verbose("FileSystem: calling rescan.");
	_rescan();
	current_path = in_to_path;
	current_path_line_edit->set_text(current_path);
}

void FileSystemDock::_move_operation_confirm(const String &in_to_path, bool in_copy, Overwrite in_overwrite) {
	if (in_overwrite == OVERWRITE_UNDECIDED) {
		to_move_path = in_to_path;
		to_move_or_copy = in_copy;

		const Vector<String> conflicting_items = _check_existing();
		if (!conflicting_items.is_empty()) {
			_show_overwrite_dialog(conflicting_items, in_copy);
			return;
		}
	}

	const Vector<String> new_paths = _get_move_targets(in_to_path, in_overwrite == OVERWRITE_RENAME);
	if (in_copy) {
		_copy_items_to(new_paths);
	} else {
		_move_items_to(in_to_path, new_paths);
	}
}

void FileSystemDock::_before_move(const Vector<FileOrFolder> &in_items, HashSet<String> &out_file_owners) const {
	HashSet<String> renamed_files;
	for (const FileOrFolder &item : in_items) {
		if (item.is_file) {
			renamed_files.insert(item.path);
			continue;
		}
		EditorFileSystemDirectory *folder = EditorFileSystem::get_singleton()->get_filesystem_path(item.path);
		CONTINUE_IF(folder == nullptr);
		Vector<String> files_inside;
		Vector<String> folders_inside;
		_get_all_items_in_dir(folder, files_inside, folders_inside);
		for (const String &file_path : files_inside) {
			renamed_files.insert(file_path);
		}
	}

	_find_file_owners(EditorFileSystem::get_singleton()->get_filesystem(), renamed_files, out_file_owners);

	// Open scenes that depend on the moved files reload afterwards. Saving them first keeps unsaved edits.
	EditorNode::get_singleton()->save_scene_list(out_file_owners);
}
