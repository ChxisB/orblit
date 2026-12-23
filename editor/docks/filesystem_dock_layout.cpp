/**************************************************************************/
/*  filesystem_dock_layout.cpp                                            */

#include "core/containers/local_vector.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/line_edit.h"

namespace {

// The dock remembers how it looked in each place, so moving it back restores that look.
struct DisplayMemory {
	const char *display_key;
	const char *file_display_key;
	FileSystemDock::DisplayMode default_display;
	FileSystemDock::FileListDisplayMode default_file_display;
};

constexpr DisplayMemory BOTTOM_MEMORY = { "_bottom_display_mode", "_bottom_file_display_mode", FileSystemDock::DISPLAY_MODE_HSPLIT, FileSystemDock::FILE_LIST_DISPLAY_THUMBNAILS };
constexpr DisplayMemory SIDE_MEMORY = { "_dock_display_mode", "_dock_file_display_mode", FileSystemDock::DISPLAY_MODE_TREE_ONLY, FileSystemDock::FILE_LIST_DISPLAY_LIST };

void swap_display_memory(FileSystemDock &io_dock, const DisplayMemory &in_save_to, const DisplayMemory &in_restore_from) {
	io_dock.set_meta(in_save_to.display_key, io_dock.get_display_mode());
	io_dock.set_meta(in_save_to.file_display_key, io_dock.get_file_list_display_mode());

	const int display = io_dock.get_meta(in_restore_from.display_key, int(in_restore_from.default_display));
	const int file_display = io_dock.get_meta(in_restore_from.file_display_key, int(in_restore_from.default_file_display));
	io_dock.set_display_mode(FileSystemDock::DisplayMode(display));
	io_dock.set_file_list_display_mode(FileSystemDock::FileListDisplayMode(file_display));
}

} // namespace

// A tall dock gives the path a row of its own, so folder names are not cut off.
void FileSystemDock::_place_breadcrumbs() {
	Entity *row = horizontal ? toolbar_hbc : toolbar_hbc->get_parent();
	breadcrumbs->reparent(row);
	row->move_child(breadcrumbs, horizontal ? 2 : 1);
	button_toggle_display_mode->set_h_size_flags(horizontal ? SIZE_FILL : SIZE_EXPAND | SIZE_SHRINK_END);
}

void FileSystemDock::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	const bool new_horizontal = in_layout == EditorDock::DOCK_LAYOUT_HORIZONTAL;
	const bool new_touches_bottom = in_slot != EditorDock::DOCK_SLOT_BOTTOM;
	if (horizontal == new_horizontal && touches_bottom == new_touches_bottom) {
		return;
	}
	horizontal = new_horizontal;
	touches_bottom = new_touches_bottom;

	_place_breadcrumbs();

	if (horizontal) {
		path_hb->reparent(toolbar_hbc);
		toolbar_hbc->move_child(path_hb, 3);
		swap_display_memory(*this, SIDE_MEMORY, BOTTOM_MEMORY);
		set_custom_minimum_size(Size2(0, 200) * EDSCALE);
	} else {
		path_hb->reparent(file_list_vb);
		file_list_vb->move_child(path_hb, 0);
		swap_display_memory(*this, BOTTOM_MEMORY, SIDE_MEMORY);
		set_custom_minimum_size(Size2(0, 0));
	}
}

void FileSystemDock::save_layout_to_config(Ref<ConfigFile> &in_layout, const String &in_section) const {
	const auto store = [&](const char *key, const Variant &value) {
		in_layout->set_value(in_section, key, value);
	};
	store("h_split_offset", get_h_split_offset());
	store("v_split_offset", get_v_split_offset());
	store("display_mode", get_display_mode());
	store("file_sort", int(get_file_sort()));
	store("file_list_display_mode", get_file_list_display_mode());
	store("selected_paths", get_selected_paths());
	// While a search is open the tree shows only matches, so the folders from before it are saved.
	store("uncollapsed_paths", searched_tokens.is_empty() ? get_uncollapsed_paths() : uncollapsed_paths_before_search);
}

void FileSystemDock::_restore_view_settings(const Ref<ConfigFile> &in_layout, const String &in_section) {
	const auto has = [&](const char *key) {
		return in_layout->has_section_key(in_section, key);
	};
	const auto stored_int = [&](const char *key) {
		return int(in_layout->get_value(in_section, key));
	};
	if (has("h_split_offset")) {
		set_h_split_offset(stored_int("h_split_offset"));
	}
	if (has("v_split_offset")) {
		set_v_split_offset(stored_int("v_split_offset"));
	}
	if (has("display_mode")) {
		set_display_mode(DisplayMode(stored_int("display_mode")));
	}
	if (has("file_sort")) {
		set_file_sort(FileSortOption(stored_int("file_sort")));
	}
	if (has("file_list_display_mode")) {
		set_file_list_display_mode(FileListDisplayMode(stored_int("file_list_display_mode")));
	}
}

void FileSystemDock::_restore_uncollapsed_paths(const Ref<ConfigFile> &in_layout, const String &in_section) {
	PackedStringArray to_open = { "res://" };
	if (in_layout->has_section_key(in_section, "uncollapsed_paths")) {
		to_open = in_layout->get_value(in_section, "uncollapsed_paths");
	}
	favorites_item->set_collapsed(!to_open.has("Favorites"));

	TreeItem *resources_root = tree->get_item_with_metadata("res://", 0);
	resources_root->set_collapsed_recursive(true);

	// Level by level from res://, so the walk skips the favorites. It ends when every path is open.
	LocalVector<TreeItem *> queue;
	queue.push_back(resources_root);
	for (uint32_t next = 0; next < queue.size(); next++) {
		TreeItem *item = queue[next];
		const String path = item->get_metadata(0);
		if (to_open.has(path)) {
			item->set_collapsed(false);
			to_open.erase(path);
			if (to_open.is_empty()) {
				break;
			}
		}
		for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
			queue.push_back(child);
		}
	}
}

void FileSystemDock::_select_tree_paths(Vector<String> &io_paths) {
	LocalVector<TreeItem *> queue;
	queue.push_back(tree->get_item_with_metadata("res://", 0));
	bool first_selection = true;
	for (uint32_t next = 0; next < queue.size(); next++) {
		TreeItem *item = queue[next];
		const String path = item->get_metadata(0);
		if (io_paths.has(path)) {
			item->select(0, first_selection);
			if (first_selection) {
				first_selection = false;
				current_path = path;
				tree->ensure_cursor_is_visible();
			}
			io_paths.erase(path);
			if (io_paths.is_empty()) {
				break;
			}
		}
		// The children of a collapsed folder are not in the tree to select.
		if (item->is_collapsed()) {
			continue;
		}
		for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
			queue.push_back(child);
		}
	}
}

void FileSystemDock::_restore_multiple_selection(const PackedStringArray &in_paths) {
	const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	Vector<String> files_to_select;
	Vector<String> dirs_to_select;
	// The tree-only view shows files in the tree, so there they are selected like folders.
	for (const String &path : in_paths) {
		if (access->file_exists(path)) {
			(display_mode == DISPLAY_MODE_TREE_ONLY ? dirs_to_select : files_to_select).append(path);
		} else if (access->dir_exists(path)) {
			dirs_to_select.append(path);
		}
	}
	if (files_to_select.is_empty() && dirs_to_select.is_empty()) {
		select_file("res://");
		return;
	}

	_select_tree_paths(dirs_to_select);
	if (display_mode != DISPLAY_MODE_TREE_ONLY) {
		// A folder that is not in the tree could be a subfolder of the selected one.
		files_to_select.append_array(dirs_to_select);
		_update_file_list(!files_to_select.is_empty(), files_to_select);

		for (const int index : files->get_selected_items()) {
			const String path = files->get_item_metadata(index);
			// A subfolder is never the current path.
			if (!path.ends_with("/")) {
				current_path = path;
				break;
			}
		}
	}
	_update_path_row();
}

void FileSystemDock::load_layout_from_config(const Ref<ConfigFile> &in_layout, const String &in_section) {
	_restore_view_settings(in_layout, in_section);
	_restore_uncollapsed_paths(in_layout, in_section);

	tree->deselect_all();
	files->deselect_all();
	current_path = "";
	if (!in_layout->has_section_key(in_section, "selected_paths")) {
		return;
	}

	const PackedStringArray selected = in_layout->get_value(in_section, "selected_paths");
	if (selected.size() > 1) {
		_restore_multiple_selection(selected);
	} else if (selected.size() == 1) {
		// A single path that is gone falls back to the root folder.
		const Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		select_file(access->file_exists(selected[0]) || access->dir_exists(selected[0]) ? selected[0] : String("res://"));
	}
}
