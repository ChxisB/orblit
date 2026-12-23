/**************************************************************************/
/*  filesystem_dock_actions.cpp                                           */

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_dock_terminal.h"
#include "editor/docks/import_dock.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/scene_create_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/directory_create_dialog.h"
#include "editor/widgets/editor_dir_dialog.h"
#include "systems/display/display_system.h"

#ifdef WEB_ENABLED
#include "core/os/time.h"
#include "editor/export/project_zip_packer.h"
extern "C" {
extern void orblit_js_os_download_buffer(const uint8_t *in_buf_arg, int in_buf_size_arg, const char *in_name_arg, const char *in_mime);
}
#endif // WEB_ENABLED

namespace {

// The program that edits a file outside the editor, or empty to let the system choose.
String external_program_for(const String &in_resource_path, const String &in_global_file) {
	const String extension = in_global_file.get_extension();
	const String resource_type = ResourceLoader::get_resource_type(in_resource_path);

	if (ClassRegistry::is_parent_class(resource_type, "Script") || extension == "ores" || extension == "oscn") {
		return GET_EDITOR_SETTING("text_editor/external/exec_path");
	}
	// Binary resources have no editor outside Orblit, so the system default has to do.
	if (extension == "oresb" || extension == "oscnb") {
		return String();
	}
	if (resource_type == "CompressedTexture2D" || resource_type == "StreamedTexture2D" || resource_type == "Image") {
		const bool is_vector = extension == "svg" || extension == "svgz";
		return GET_EDITOR_SETTING(is_vector ? "filesystem/external_programs/vector_image_editor" : "filesystem/external_programs/raster_image_editor");
	}
	if (ClassRegistry::is_parent_class(resource_type, "AudioStream")) {
		return GET_EDITOR_SETTING("filesystem/external_programs/audio_editor");
	}
	if (resource_type == "Prefab") {
		return GET_EDITOR_SETTING("filesystem/external_programs/spatial_model_editor");
	}
	return String();
}

#ifdef WEB_ENABLED
void send_file_to_browser(const String &in_path, const char *in_download_name, const char *in_mime) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_IF_MSG(file.is_null(), vformat("Failed to open file %s", in_path));
	LocalVector<uint8_t> buffer;
	buffer.resize(file->get_length());
	file->get_buffer(buffer.ptr(), buffer.size());
	orblit_js_os_download_buffer(buffer.ptr(), buffer.size(), in_download_name, in_mime);
}

void send_folder_zip_to_browser(const String &in_resource_path, const String &in_global_path) {
	String zip_name;
	if (in_resource_path == "res://") {
		zip_name = ProjectZIPPacker::get_project_zip_safe_name();
	} else {
		const String folder_name = in_global_path.rstrip("/").get_file().to_lower().replace_char(' ', '_');
		const String datetime_safe = Time::get_singleton()->get_datetime_string_from_system(false, true).replace_char(' ', '_');
		zip_name = vformat("%s_%s.zip", folder_name, datetime_safe);
	}
	const String zip_path = String("/tmp").path_join(zip_name);
	ProjectZIPPacker::pack_zip_absolute_path(zip_path, in_global_path);

	Ref<FileAccess> zip = FileAccess::open(zip_path, FileAccess::READ);
	RETURN_IF_MSG(zip.is_null(), "Unable to create ZIP file.");
	LocalVector<uint8_t> buffer;
	buffer.resize(zip->get_length());
	zip->get_buffer(buffer.ptr(), buffer.size());
	orblit_js_os_download_buffer(buffer.ptr(), buffer.size(), zip_name.utf8().get_data(), "application/zip");
	zip.unref();

	// The browser has its own copy now.
	DirAccess::remove_file_or_error(zip_path);
}
#endif // WEB_ENABLED

} // namespace

bool FileSystemDock::_get_menu_target_path(const Vector<String> &in_selected, String &out_path) const {
	if (current_path != "Favorites") {
		out_path = current_path;
		return true;
	}
	// The favorites list has no path of its own, so the active item stands in for it.
	if (in_selected.is_empty()) {
		return false;
	}
	out_path = in_selected[0];
	return true;
}

String FileSystemDock::_get_new_item_directory() const {
	return current_path.ends_with("/") ? current_path : current_path.get_base_dir();
}

void FileSystemDock::_show_in_file_manager(const Vector<String> &in_selected) {
	String target;
	if (_get_menu_target_path(in_selected, target)) {
		OS::get_singleton()->shell_show_in_file_manager(ProjectSettings::get_singleton()->globalize_path(target), true);
	}
}

void FileSystemDock::_download_current(const Vector<String> &) {
#ifdef WEB_ENABLED
	const String global_path = ProjectSettings::get_singleton()->globalize_path(current_path);
	if (DirAccess::dir_exists_absolute(global_path)) {
		send_folder_zip_to_browser(current_path, global_path);
	} else {
		send_file_to_browser(current_path, current_path.get_file().utf8().get_data(), "application/octet-stream");
	}
#endif // WEB_ENABLED
}

void FileSystemDock::_open_externally(const Vector<String> &in_selected) {
	for (const String &path : in_selected) {
		if (path.ends_with("/")) {
			continue;
		}
		const String global_file = ProjectSettings::get_singleton()->globalize_path(path);
		const String program = external_program_for(path, global_file);
		if (program.is_empty()) {
			OS::get_singleton()->shell_open(global_file);
			continue;
		}
		List<String> program_arguments;
		program_arguments.push_back(global_file);
		OS::get_singleton()->open_with_program(program, program_arguments);
	}
}

void FileSystemDock::_open_terminal(const Vector<String> &in_selected) {
	String target;
	if (!_get_menu_target_path(in_selected, target)) {
		return;
	}

	using namespace FileSystemDockTerminal;
	const String chosen_emulator = GET_EDITOR_SETTING("filesystem/external_programs/terminal_emulator");
	const String user_flags = GET_EDITOR_SETTING("filesystem/external_programs/terminal_emulator_flags");
	const Platform platform = current_platform();

	Vector<String> candidates;
	if (chosen_emulator.is_empty()) {
		candidates = default_emulators(platform);
	} else {
		candidates.push_back(chosen_emulator);
	}
	const String emulator = pick_emulator(platform, candidates);

	// A file opens the folder that holds it.
	const String global_target = ProjectSettings::get_singleton()->globalize_path(target);
	List<String> arguments = command_arguments(platform, emulator, user_flags, !chosen_emulator.is_empty());
	fill_directory(arguments, target.ends_with("/") ? global_target : global_target.get_base_dir());

	if (OS::get_singleton()->is_stdout_verbose()) {
		String command_line = emulator;
		for (const String &argument : arguments) {
			command_line += " " + argument;
		}
		print_line("Opening terminal emulator:", command_line);
	}

	const Error err = OS::get_singleton()->create_process(emulator, arguments, nullptr, true);
	if (err != OK) {
		String joined_arguments;
		for (const String &argument : arguments) {
			joined_arguments += argument;
		}
		PRINT_EDITOR_ERROR(vformat(TTR("Couldn't run external terminal program (error code %d): %s %s\nCheck `filesystem/external_programs/terminal_emulator` and `filesystem/external_programs/terminal_emulator_flags` in the Editor Settings."), err, emulator, joined_arguments));
	}
}

void FileSystemDock::_open_items(const Vector<String> &in_selected) {
	// Folders unfold in the tree, files open.
	for (TreeItem *item = tree->get_next_selected(tree->get_root()); item; item = tree->get_next_selected(item)) {
		if (in_selected.has(item->get_metadata(0))) {
			item->set_collapsed(false);
		}
	}
	for (const String &path : in_selected) {
		_select_file(path);
	}
}

void FileSystemDock::_inherit_scene(const Vector<String> &in_selected) {
	emit_signal(CACHED_NAME("inherit"), in_selected[0]);
}

void FileSystemDock::_set_main_scene(const Vector<String> &in_selected) {
	main_scene_path = ResourceUID::path_to_uid(in_selected[0]);
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set("application/run/main_scene", main_scene_path);
	settings->save();
	_update_tree(get_uncollapsed_paths());
	_update_file_list(true);
}

void FileSystemDock::_instantiate_scenes(const Vector<String> &in_selected) {
	Vector<String> scenes;
	for (const String &path : in_selected) {
		if (EditorFileSystem::get_singleton()->get_file_type(path) == "Prefab") {
			scenes.push_back(path);
		}
	}
	if (!scenes.is_empty()) {
		emit_signal(CACHED_NAME("instantiate"), scenes);
	}
}

void FileSystemDock::_add_favorites(const Vector<String> &in_selected) {
	Vector<String> favorites_list = EditorSettings::get_singleton()->get_favorites();
	for (const String &path : in_selected) {
		if (!favorites_list.has(path)) {
			favorites_list.push_back(path);
		}
	}
	EditorSettings::get_singleton()->set_favorites(favorites_list);
}

void FileSystemDock::_remove_favorites(const Vector<String> &in_selected) {
	Vector<String> favorites_list = EditorSettings::get_singleton()->get_favorites();
	for (const String &path : in_selected) {
		favorites_list.erase(path);
	}
	EditorSettings::get_singleton()->set_favorites(favorites_list);
}

void FileSystemDock::_show_in_filesystem(const Vector<String> &in_selected) {
	navigate_to_path(in_selected[0]);
}

void FileSystemDock::_show_dependencies(const Vector<String> &in_selected) {
	deps_editor->edit(in_selected[0]);
}

void FileSystemDock::_show_owners(const Vector<String> &in_selected) {
	owners_editor->show(in_selected[0]);
}

void FileSystemDock::_start_move(const Vector<String> &in_selected) {
	// Moving or copying files goes through a folder picker. The list runs from the last item to the first.
	to_move.clear();
	const Vector<String> top_paths = _remove_self_included_paths(in_selected);
	for (int i = top_paths.size() - 1; i >= 0; i--) {
		if (top_paths[i] != "res://") {
			to_move.push_back(FileOrFolder(top_paths[i], !top_paths[i].ends_with("/")));
		}
	}
	if (to_move.is_empty()) {
		return;
	}
	move_dialog->config(in_selected);
	move_dialog->popup_centered(Vector2i(260 * EDSCALE, DisplaySystem::get_singleton()->screen_get_size().y * 0.6));
}

void FileSystemDock::_start_rename(const Vector<String> &in_selected) {
	if (in_selected[0] == "res://") {
		return;
	}
	to_rename.path = in_selected[0];
	to_rename.is_file = !to_rename.path.ends_with("/");

	// A rename is a move of one item, so it ends in the move code.
	to_move.clear();
	to_move.push_back(to_rename);

	if (tree->has_focus()) {
		tree->grab_focus(!tree->has_focus(true));
		tree->edit_selected(true);
		// Only the name is selected for editing, never the extension or the trailing slash.
		const String name = to_rename.is_file ? to_rename.path.get_file() : to_rename.path.left(-1).get_file();
		tree->set_editor_selection(0, to_rename.is_file ? name.rfind_char('.') : name.length());
	} else if (files->has_focus()) {
		files->edit_selected();
	}
}

void FileSystemDock::_start_remove(const Vector<String> &in_selected) {
	Vector<String> files_to_remove;
	Vector<String> folders_to_remove;
	for (const String &path : _remove_self_included_paths(in_selected)) {
		if (path == "res://") {
			continue;
		}
		(path.ends_with("/") ? folders_to_remove : files_to_remove).push_back(path);
	}
	if (!files_to_remove.is_empty() || !folders_to_remove.is_empty()) {
		remove_dialog->show(folders_to_remove, files_to_remove);
	}
}

void FileSystemDock::_start_duplicate(const Vector<String> &in_selected) {
	if (in_selected[0] == "res://") {
		return;
	}
	to_duplicate.path = in_selected[0];
	to_duplicate.is_file = !to_duplicate.path.ends_with("/");

	const String bare_path = to_duplicate.path.trim_suffix("/");
	const String name = bare_path.get_file();
	const String heading = (to_duplicate.is_file ? TTR("Duplicating file:") : TTR("Duplicating folder:")) + " " + name;
	const DirectoryCreateDialog::Mode mode = to_duplicate.is_file ? DirectoryCreateDialog::MODE_FILE : DirectoryCreateDialog::MODE_DIRECTORY;
	make_dir_dialog->config(bare_path.get_base_dir(), member_callable(this, &FileSystemDock::_duplicate_operation_confirm), mode, heading, name);
	make_dir_dialog->popup_centered();
}

void FileSystemDock::_reimport_selected(const Vector<String> &in_selected) {
	ImportDock::get_singleton()->reimport_resources(in_selected);
}

void FileSystemDock::_start_new_folder(const Vector<String> &) {
	const String directory = _get_new_item_directory();
	make_dir_dialog->config(directory, member_callable(this, &FileSystemDock::create_directory).bind(directory), DirectoryCreateDialog::MODE_DIRECTORY, TTR("Create Folder"), "new folder");
	make_dir_dialog->popup_centered();
}

void FileSystemDock::_start_new_scene(const Vector<String> &) {
	make_scene_dialog->config(_get_new_item_directory());
	make_scene_dialog->popup_centered();
}

void FileSystemDock::_start_new_script(const Vector<String> &) {
	make_script_dialog->config("Entity", _get_new_item_directory().path_join("new_script.cs"), false, false);
	make_script_dialog->popup_centered();
}

void FileSystemDock::_start_new_resource(const Vector<String> &) {
	new_resource_dialog->popup_create(true);
}

void FileSystemDock::_start_new_text_file(const Vector<String> &) {
	const String global_directory = ProjectSettings::get_singleton()->globalize_path(_get_new_item_directory());
	ScriptEditor::get_singleton()->open_text_file_create_dialog(global_directory);
}

void FileSystemDock::_copy_path(const Vector<String> &in_selected) {
	DisplaySystem::get_singleton()->clipboard_set(in_selected[0]);
}

void FileSystemDock::_copy_absolute_path(const Vector<String> &in_selected) {
	DisplaySystem::get_singleton()->clipboard_set(ProjectSettings::get_singleton()->globalize_path(in_selected[0]));
}

void FileSystemDock::_copy_uid(const Vector<String> &in_selected) {
	const ResourceUID::ID uid = ResourceLoader::get_resource_uid(in_selected[0]);
	if (uid != ResourceUID::INVALID_ID) {
		DisplaySystem::get_singleton()->clipboard_set(ResourceUID::get_singleton()->id_to_text(uid));
	}
}

void FileSystemDock::_run_script_file(const Vector<String> &in_selected) {
	Ref<Script> script = ResourceLoader::load(in_selected[0]);
	RETURN_IF(script.is_null());
	EditorNode::get_singleton()->run_editor_script(script);
}

void FileSystemDock::_run_scene_file(const Vector<String> &in_selected) {
	EditorRunBar::get_singleton()->play_custom_scene(in_selected[0]);
}

void FileSystemDock::_focus_filter_option(const Vector<String> &) {
	focus_on_filter();
}

void FileSystemDock::_focus_path_option(const Vector<String> &) {
	focus_on_path();
}

void FileSystemDock::_activate_context_plugin_option(int in_option) {
	EditorContextMenuPluginManager *manager = EditorContextMenuPluginManager::get_singleton();
	if (!manager->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, in_option)) {
		manager->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM_CREATE, in_option);
	}
}

void FileSystemDock::_ask_to_convert(int in_option, const Vector<String> &in_selected) {
	selected_conversion_id = in_option - CONVERT_BASE_ID;
	RETURN_IF_BAD_INDEX(selected_conversion_id, (int)cached_valid_conversion_targets.size());

	to_convert = in_selected;
	int target_index = 0;
	for (const String &target : cached_valid_conversion_targets) {
		if (target_index++ == selected_conversion_id) {
			conversion_dialog->set_text(vformat(TTR("Do you wish to convert these files to %s? (This operation cannot be undone!)"), target));
			conversion_dialog->popup_centered();
			return;
		}
	}
}

const FileSystemDock::FileOptionRow *FileSystemDock::_find_file_option_row(int in_option) {
	static const FileOptionRow ROWS[] = {
		{ FILE_MENU_OPEN, SelectionNeed::NOTHING, &FileSystemDock::_open_items },
		{ FILE_MENU_INHERIT, SelectionNeed::EXACTLY_ONE, &FileSystemDock::_inherit_scene },
		{ FILE_MENU_MAIN_SCENE, SelectionNeed::EXACTLY_ONE, &FileSystemDock::_set_main_scene },
		{ FILE_MENU_INSTANTIATE, SelectionNeed::NOTHING, &FileSystemDock::_instantiate_scenes },
		{ FILE_MENU_ADD_FAVORITE, SelectionNeed::NOTHING, &FileSystemDock::_add_favorites },
		{ FILE_MENU_REMOVE_FAVORITE, SelectionNeed::NOTHING, &FileSystemDock::_remove_favorites },
		{ FILE_MENU_SHOW_IN_FILESYSTEM, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_show_in_filesystem },
		{ FILE_MENU_DEPENDENCIES, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_show_dependencies },
		{ FILE_MENU_OWNERS, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_show_owners },
		{ FILE_MENU_MOVE, SelectionNeed::NOTHING, &FileSystemDock::_start_move },
		{ FILE_MENU_RENAME, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_start_rename },
		{ FILE_MENU_REMOVE, SelectionNeed::NOTHING, &FileSystemDock::_start_remove },
		{ FILE_MENU_DUPLICATE, SelectionNeed::EXACTLY_ONE, &FileSystemDock::_start_duplicate },
		{ FILE_MENU_REIMPORT, SelectionNeed::NOTHING, &FileSystemDock::_reimport_selected },
		{ FILE_MENU_SHOW_IN_EXPLORER, SelectionNeed::NOTHING, &FileSystemDock::_show_in_file_manager },
		{ FILE_MENU_OPEN_EXTERNAL, SelectionNeed::NOTHING, &FileSystemDock::_open_externally },
		{ FILE_MENU_OPEN_IN_TERMINAL, SelectionNeed::NOTHING, &FileSystemDock::_open_terminal },
		{ FILE_MENU_DOWNLOAD, SelectionNeed::NOTHING, &FileSystemDock::_download_current },
		{ FILE_MENU_COPY_PATH, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_copy_path },
		{ FILE_MENU_COPY_ABSOLUTE_PATH, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_copy_absolute_path },
		{ FILE_MENU_COPY_UID, SelectionNeed::ONE_OR_MORE, &FileSystemDock::_copy_uid },
		{ FILE_MENU_NEW_RESOURCE, SelectionNeed::NOTHING, &FileSystemDock::_start_new_resource },
		{ FILE_MENU_NEW_TEXTFILE, SelectionNeed::NOTHING, &FileSystemDock::_start_new_text_file },
		{ FILE_MENU_NEW_FOLDER, SelectionNeed::NOTHING, &FileSystemDock::_start_new_folder },
		{ FILE_MENU_NEW_SCRIPT, SelectionNeed::NOTHING, &FileSystemDock::_start_new_script },
		{ FILE_MENU_NEW_SCENE, SelectionNeed::NOTHING, &FileSystemDock::_start_new_scene },
		{ FILE_MENU_RUN_SCRIPT, SelectionNeed::EXACTLY_ONE, &FileSystemDock::_run_script_file },
		{ FILE_MENU_RUN_SCENE, SelectionNeed::EXACTLY_ONE, &FileSystemDock::_run_scene_file },
		{ EXTRA_FOCUS_PATH, SelectionNeed::NOTHING, &FileSystemDock::_focus_path_option },
		{ EXTRA_FOCUS_FILTER, SelectionNeed::NOTHING, &FileSystemDock::_focus_filter_option },
	};
	for (const FileOptionRow &row : ROWS) {
		if (row.option == in_option) {
			return &row;
		}
	}
	return nullptr;
}

void FileSystemDock::_file_option(int in_option, const Vector<String> &in_selected) {
	// The first selected path is the active item.
	if (const FileOptionRow *row = _find_file_option_row(in_option)) {
		const int selected_count = in_selected.size();
		const bool has_what_it_needs = row->needs == SelectionNeed::NOTHING ||
				(row->needs == SelectionNeed::ONE_OR_MORE ? selected_count > 0 : selected_count == 1);
		if (has_what_it_needs) {
			(this->*(row->run))(in_selected);
		}
	} else if (in_option >= EditorContextMenuPlugin::BASE_ID) {
		_activate_context_plugin_option(in_option);
	} else if (in_option >= CONVERT_BASE_ID) {
		_ask_to_convert(in_option, in_selected);
	}
}
