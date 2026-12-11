/**************************************************************************/
/*  filesystem_dock_selection.cpp                                         */

#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/line_edit.h"

namespace {

// Several items can go away along one path, so this climbs to the closest folder that is left.
[[nodiscard]] String nearest_existing_directory(const String &in_path) {
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	String directory = in_path.get_base_dir();
	while (!access->dir_exists(directory)) {
		directory = directory.get_base_dir();
	}
	return directory;
}

} // namespace

void FileSystemDock::_tree_multi_selected(Object *in_item, int in_column, bool in_selected) {
	import_dock_needs_update = true;
	member_callable(this, &FileSystemDock::_update_import_dock).call_deferred();

	// Only a new selection moves the current path.
	if (!in_selected) {
		return;
	}
	TreeItem *selected = tree->get_selected();
	if (!selected) {
		return;
	}

	// A file in the favorites shows the favorites. A folder there leads to itself.
	const String selected_path = selected->get_metadata(0);
	const bool is_favorite_file = selected->get_parent() == favorites_item && !selected_path.ends_with("/");
	current_path = is_favorite_file ? String("Favorites") : selected_path;

	_set_current_path_line_edit_text(current_path);
	_push_to_history();
	if (!updating_tree && display_mode != DISPLAY_MODE_TREE_ONLY) {
		_update_file_list(true);
	}
}

Vector<String> FileSystemDock::get_selected_paths() const {
	Vector<String> selected_paths = _tree_get_selected(false);
	// The mode before the switch decides, so a selection survives a change of mode. The mode
	// variable is updated right after, so the old value does not stay.
	if (old_display_mode == DISPLAY_MODE_TREE_ONLY) {
		return selected_paths;
	}
	for (const String &file : _file_list_get_selected()) {
		if (!selected_paths.has(file)) {
			selected_paths.append(file);
		}
	}
	return selected_paths;
}

Vector<String> FileSystemDock::_tree_get_selected(bool remove_self_inclusion, bool in_include_unselected_cursor) const {
	Vector<String> selected_paths;

	// The row with the cursor goes first.
	TreeItem *cursor_item = tree->get_selected();
	const bool cursor_counts = cursor_item && (in_include_unselected_cursor || cursor_item->is_selected(0)) && cursor_item != favorites_item;
	if (cursor_counts) {
		selected_paths.push_back(cursor_item->get_metadata(0));
	}
	for (TreeItem *item = tree->get_next_selected(tree->get_root()); item; item = tree->get_next_selected(item)) {
		if (item != cursor_item && item != favorites_item && item->is_visible_in_tree()) {
			selected_paths.push_back(item->get_metadata(0));
		}
	}
	return remove_self_inclusion ? _remove_self_included_paths(selected_paths) : selected_paths;
}

Vector<String> FileSystemDock::_file_list_get_selected() const {
	Vector<String> selected_paths;
	for (const int index : files->get_selected_items()) {
		selected_paths.push_back(files->get_item_metadata(index));
	}
	return selected_paths;
}

Vector<String> FileSystemDock::_remove_self_included_paths(Vector<String> selected_strings) {
	if (selected_strings.size() <= 1) {
		return selected_strings;
	}

	// After sorting, everything inside a folder follows the folder.
	selected_strings.sort_custom<FileNoCaseComparator>();
	Vector<String> kept_paths;
	String last_folder;
	for (const String &path : selected_strings) {
		if (!last_folder.is_empty() && path.begins_with(last_folder)) {
			continue;
		}
		kept_paths.push_back(path);
		if (path.ends_with("/")) {
			last_folder = path;
		}
	}
	return kept_paths;
}

void FileSystemDock::_tree_rmb_option(int in_option) {
	// Extra options need no paths.
	if (in_option > FILE_MENU_MAX && in_option < CONVERT_BASE_ID) {
		_file_option(in_option, {});
		return;
	}

	if (in_option == FILE_MENU_EXPAND_ALL || in_option == FILE_MENU_COLLAPSE_ALL) {
		if (_tree_get_selected(false).size() == 1) {
			tree->get_selected()->set_collapsed_recursive(in_option == FILE_MENU_COLLAPSE_ALL);
		}
		return;
	}
	// A rename also works on a row that only has the cursor.
	_file_option(in_option, _tree_get_selected(false, in_option == FILE_MENU_RENAME));
}

void FileSystemDock::_file_list_rmb_option(int in_option) {
	if (in_option > FILE_MENU_MAX && in_option < CONVERT_BASE_ID) {
		_file_option(in_option, {});
		return;
	}
	_file_option(in_option, _file_list_get_selected());
}

void FileSystemDock::_generic_rmb_option_selected(int in_option) {
	// A submenu does not know whether the list or the tree opened it. The panel with focus did.
	if (files->has_focus()) {
		_file_list_rmb_option(in_option);
	} else {
		_tree_rmb_option(in_option);
	}
}

int FileSystemDock::_get_menu_option_from_key(const Ref<InputEventKey> &in_key) {
	struct KeyOption {
		const char *shortcut;
		int option;
	};
	// The first match wins.
	static const KeyOption key_options[] = {
		{ "filesystem_dock/duplicate", FILE_MENU_DUPLICATE },
		{ "filesystem_dock/copy_path", FILE_MENU_COPY_PATH },
		{ "filesystem_dock/copy_absolute_path", FILE_MENU_COPY_ABSOLUTE_PATH },
		{ "filesystem_dock/copy_uid", FILE_MENU_COPY_UID },
		{ "filesystem_dock/delete", FILE_MENU_REMOVE },
		{ "filesystem_dock/new_folder", FILE_MENU_NEW_FOLDER },
		{ "filesystem_dock/new_scene", FILE_MENU_NEW_SCENE },
		{ "filesystem_dock/new_script", FILE_MENU_NEW_SCRIPT },
		{ "filesystem_dock/new_resource", FILE_MENU_NEW_RESOURCE },
		{ "filesystem_dock/new_textfile", FILE_MENU_NEW_TEXTFILE },
		{ "filesystem_dock/rename", FILE_MENU_RENAME },
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		{ "filesystem_dock/show_in_explorer", FILE_MENU_SHOW_IN_EXPLORER },
		{ "filesystem_dock/open_in_external_program", FILE_MENU_OPEN_EXTERNAL },
		{ "filesystem_dock/open_in_terminal", FILE_MENU_OPEN_IN_TERMINAL },
#endif
#ifdef WEB_ENABLED
		{ "filesystem_dock/download_source", FILE_MENU_DOWNLOAD },
#endif
		{ "filesystem_dock/focus_path", EXTRA_FOCUS_PATH },
		{ "editor/open_search", EXTRA_FOCUS_FILTER },
	};
	for (const KeyOption &row : key_options) {
		if (ED_IS_SHORTCUT(row.shortcut, in_key)) {
			return row.option;
		}
	}
	return -1;
}

void FileSystemDock::_show_popup_at(PopupMenu *in_popup, const Control *in_source, const Vector2 &in_position) {
	in_popup->set_position(in_source->get_screen_position() + in_position);
	in_popup->reset_size();
	in_popup->popup();
}

void FileSystemDock::_tree_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}
	tree->grab_focus(true);

	const Vector<String> paths = _tree_get_selected(false);
	tree_popup->clear();
	if (paths.is_empty()) {
		return;
	}
	tree_popup->reset_size();
	_file_and_folders_fill_popup(tree_popup, paths);
	_show_popup_at(tree_popup, tree, in_pos_arg);
}

void FileSystemDock::_tree_empty_click(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}
	// The empty space of the tree stands for the root folder.
	current_path = "res://";
	tree_popup->clear();
	_file_and_folders_fill_popup(tree_popup, PackedStringArray());
	_show_popup_at(tree_popup, tree, in_pos_arg);
}

void FileSystemDock::_tree_empty_selected() {
	tree->deselect_all();
	current_path = "";
	current_path_line_edit->set_text(current_path);
	if (file_list_vb->is_visible()) {
		_update_file_list(false);
	}
	_update_selection_changed();
}

Vector<String> FileSystemDock::_get_paths_for_list_menu(int in_clicked_item) {
	// The row that goes up one folder has no menu, so it is dropped from the selection.
	const bool clicked_parent_row = files->get_item_text(in_clicked_item) == "..";
	Vector<String> paths;
	for (int i = 0; i < files->get_item_count(); i++) {
		if (!files->is_selected(i)) {
			continue;
		}
		if (clicked_parent_row) {
			files->deselect(i);
		} else {
			paths.push_back(files->get_item_metadata(i));
		}
	}
	return paths;
}

void FileSystemDock::_file_list_item_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index != MouseButton::RIGHT) {
		return;
	}
	files->grab_focus(true);

	const Vector<String> paths = _get_paths_for_list_menu(in_item);
	if (paths.is_empty()) {
		return;
	}
	file_list_popup->clear();
	_file_and_folders_fill_popup(file_list_popup, paths, searched_tokens.is_empty(), false);
	_show_popup_at(file_list_popup, files, in_pos_arg);
}

void FileSystemDock::_file_list_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	// A search shows matches from many folders, so there is no folder to act on.
	if (in_mouse_button_index != MouseButton::RIGHT || !searched_tokens.is_empty()) {
		return;
	}
	current_path = current_path_line_edit->get_text();
	// The favorites are not a folder.
	if (current_path == "Favorites") {
		return;
	}

	file_list_popup->clear();
	_file_and_folders_fill_popup(file_list_popup, PackedStringArray());
	_show_popup_at(file_list_popup, files, in_pos_arg);
}

void FileSystemDock::_file_multi_selected(int in_index, bool in_selected) {
	// The item with the cursor sets the path, unless it is a folder.
	if (files->get_current() == in_index) {
		const String path = files->get_item_metadata(in_index);
		if (!path.ends_with("/")) {
			current_path = path;
			current_path_line_edit->set_text(path);
		}
	}

	import_dock_needs_update = true;
	member_callable(this, &FileSystemDock::_update_import_dock).call_deferred();
}

void FileSystemDock::_update_selection_changed() {
	Vector<String> selection = _tree_get_selected();
	selection.append_array(_file_list_get_selected());
	if (prev_selection == selection) {
		return;
	}
	prev_selection = selection;
	emit_signal(CACHED_NAME("selection_changed"));
}

void FileSystemDock::_file_removed(const String &in_file) {
	emit_signal(CACHED_NAME("file_removed"), in_file);
	current_path = nearest_existing_directory(in_file);
	current_path_line_edit->set_text(current_path);
}

void FileSystemDock::_drop_folder_colors_under(const String &in_folder) {
	bool changed = false;
	for (const Variant &key : assigned_folder_colors.get_key_list()) {
		const String path = key;
		// The folder paths all end in a slash, so a prefix match is a subfolder.
		if (path.begins_with(in_folder)) {
			assigned_folder_colors.erase(path);
			changed = true;
		}
	}
	if (changed) {
		_update_folder_colors_setting();
	}
}

void FileSystemDock::_folder_removed(const String &in_folder) {
	emit_signal(CACHED_NAME("folder_removed"), in_folder);
	current_path = nearest_existing_directory(in_folder);
	_drop_folder_colors_under(in_folder);

	current_path_line_edit->set_text(current_path);
	EditorFileSystemDirectory *directory = EditorFileSystem::get_singleton()->get_filesystem_path(current_path);
	if (directory) {
		directory->force_update();
	}
}
