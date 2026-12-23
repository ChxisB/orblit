/**************************************************************************/
/*  filesystem_dock_drag_drop.cpp                                         */

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_dock_drag.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"

namespace {

// The hand over from a drag started in the tree or in the file list.
const Vector2 NO_POINTER = Vector2(Math::INF, Math::INF);

} // namespace

bool FileSystemDock::_get_tree_drop_point(const Point2 &in_point, TreeDropPoint &out_point) const {
	// A drop without a pointer position comes from the keyboard and uses the selected row.
	const bool from_keyboard = in_point == NO_POINTER;
	out_point.item = from_keyboard ? tree->get_selected() : tree->get_item_at_position(in_point);
	if (!out_point.item) {
		return false;
	}
	out_point.section = tree->get_drop_section_at_position(from_keyboard ? tree->get_item_rect(out_point.item).position : in_point);
	return true;
}

FileSystemDockDrag::DropRow FileSystemDock::_get_drop_row(TreeItem *in_item) const {
	if (in_item == favorites_item) {
		return FileSystemDockDrag::DropRow::FAVORITES_HEADING;
	}
	if (in_item->get_parent() && favorites_item == in_item->get_parent()) {
		return FileSystemDockDrag::DropRow::FAVORITE;
	}
	return in_item == resources_item ? FileSystemDockDrag::DropRow::RESOURCES_ROOT : FileSystemDockDrag::DropRow::OTHER;
}

bool FileSystemDock::_collect_tree_drag(Vector<String> &out_paths, FileSystemDockDrag::FavoriteDrag &out_kind) const {
	int favorite_count = 0;
	int other_count = 0;
	TreeItem *favorites_row = tree->get_root()->get_first_child();
	for (TreeItem *selected = tree->get_next_selected(tree->get_root()); selected; selected = tree->get_next_selected(selected)) {
		if (selected == favorites_item) {
			// The "Favorites" item is not draggable.
			return false;
		}
		const bool is_favorite = selected->get_parent() != nullptr && favorites_row == selected->get_parent();
		(is_favorite ? favorite_count : other_count)++;
	}
	out_kind = FileSystemDockDrag::classify_favorite_drag(favorite_count, other_count);
	// Favorites are dragged as they are. Other paths drop the ones that a selected folder holds.
	out_paths = _tree_get_selected(out_kind == FileSystemDockDrag::FavoriteDrag::NONE);
	return true;
}

bool FileSystemDock::_collect_list_drag(const Point2 &in_point, Vector<String> &out_paths) const {
	// Dragging from the empty space of the file list is not allowed.
	const int pressed_item = files->get_item_at_position(in_point, true);
	if (pressed_item == -1 || !files->is_selected(pressed_item)) {
		return false;
	}
	for (int i = 0; i < files->get_item_count(); i++) {
		if (files->is_selected(i)) {
			out_paths.push_back(files->get_item_metadata(i));
		}
	}
	return true;
}

Variant FileSystemDock::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	Vector<String> paths;
	FileSystemDockDrag::FavoriteDrag favorite_kind = FileSystemDockDrag::FavoriteDrag::NONE;

	if (in_from == tree) {
		if (!_collect_tree_drag(paths, favorite_kind)) {
			return Variant();
		}
	} else if (in_from == files && !_collect_list_drag(in_point, paths)) {
		return Variant();
	}
	if (paths.is_empty()) {
		return Variant();
	}

	Dictionary drag_data = EditorNode::get_singleton()->drag_files_and_dirs(paths, in_from);
	if (favorite_kind != FileSystemDockDrag::FavoriteDrag::NONE) {
		drag_data["favorite"] = favorite_kind == FileSystemDockDrag::FavoriteDrag::ALL ? "all" : "mixed";
	}
	return drag_data;
}

bool FileSystemDock::_can_drop_favorites(const Dictionary &in_drag_data, const Point2 &in_point) const {
	// Only favorites on their own can be moved around in the list.
	if (String(in_drag_data["favorite"]) != "all") {
		return false;
	}
	TreeDropPoint drop;
	return _get_tree_drop_point(in_point, drop) && FileSystemDockDrag::accepts_favorite_drop(_get_drop_row(drop.item), drop.section);
}

bool FileSystemDock::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	const Dictionary drag_data = in_data_arg;
	if (drag_data.has("favorite")) {
		return _can_drop_favorites(drag_data, in_point);
	}
	if (!drag_data.has("type")) {
		return false;
	}

	const String type = drag_data["type"];
	String target_folder;
	bool target_is_favorites;
	if (type == "resource") {
		_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
		return !target_is_favorites;
	}
	if (type == "files" || type == "files_and_dirs") {
		_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
		if (target_is_favorites) {
			return true;
		}
		// Moving a folder into itself would fail later, so it is refused here without a message.
		const Vector<String> dragged_files = drag_data["files"];
		return !target_folder.is_empty() && !FileSystemDockDrag::drops_folder_into_itself(target_folder, dragged_files);
	}
	if (type == "nodes") {
		// A single branch can be saved as a scene.
		_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
		return !target_is_favorites && Array(drag_data["nodes"]).size() == 1;
	}
	return false;
}

void FileSystemDock::_drop_favorites(const Dictionary &in_drag_data, const Point2 &in_point) {
	TreeDropPoint drop;
	if (!_get_tree_drop_point(in_point, drop)) {
		return;
	}
	const Vector<String> favorites_list = EditorSettings::get_singleton()->get_favorites();
	const Vector<String> dragged_files = in_drag_data["files"];
	const String row_path = drop.item->get_metadata(0);
	const int position = FileSystemDockDrag::favorite_insert_position(_get_drop_row(drop.item), favorites_list, row_path, drop.section);

	EditorSettings::get_singleton()->set_favorites(FileSystemDockDrag::moved_favorites(favorites_list, dragged_files, position));
	_update_tree(get_uncollapsed_paths());
	if (display_mode != DISPLAY_MODE_TREE_ONLY && current_path == "Favorites") {
		_update_file_list(true);
	}
}

void FileSystemDock::_drop_resource(const Dictionary &in_drag_data, const Point2 &in_point, Control *in_from) {
	const Ref<Resource> resource = in_drag_data["resource"];
	String target_folder;
	bool target_is_favorites;
	tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
	_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
	if (target_folder.is_empty()) {
		target_folder = get_current_directory();
	}

	if (resource.is_valid() && !target_folder.is_empty()) {
		EditorNode::get_singleton()->push_item(resource.ptr());
		EditorNode::get_singleton()->save_resource_as(resource, target_folder);
	}
}

void FileSystemDock::_move_dropped_files(const String &in_target_folder, const Vector<String> &in_files) {
	const String target_dir = in_target_folder == "res://" ? in_target_folder : in_target_folder.trim_suffix("/");
	to_move.clear();
	for (const String &dropped : in_files) {
		// A file dropped on its own folder stays where it is.
		if (dropped.trim_suffix("/").get_base_dir() != target_dir) {
			to_move.push_back(FileOrFolder(dropped, !dropped.ends_with("/")));
		}
	}
	if (to_move.is_empty()) {
		return;
	}

	confirm_move_to_dir = in_target_folder;
	const bool ask_first = GET_EDITOR_SETTING("docks/filesystem/ask_before_moving_files") && !Input::get_singleton()->is_key_pressed(Key::SHIFT);
	confirm_to_copy = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	if (!ask_first) {
		_move_operation_confirm(in_target_folder, confirm_to_copy);
		return;
	}

	const int count = to_move.size();
	const String question = confirm_to_copy ? TTRN("Copy %d selected item to \"%s\"?", "Copy %d selected items to \"%s\"?", count) : TTRN("Move %d selected item to \"%s\"?", "Move %d selected items to \"%s\"?", count);
	move_confirm_dialog_label->set_text(vformat(question, count, target_dir));
	move_confirm_dialog->popup_centered();
}

void FileSystemDock::_drop_files(const Dictionary &in_drag_data, const Point2 &in_point, Control *in_from) {
	String target_folder;
	bool target_is_favorites;
	_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
	const Vector<String> dropped_files = in_drag_data["files"];
	if (!target_folder.is_empty()) {
		_move_dropped_files(target_folder, dropped_files);
	} else if (target_is_favorites) {
		_add_favorites(dropped_files);
		_update_tree(get_uncollapsed_paths());
	}
}

void FileSystemDock::_drop_nodes(const Point2 &in_point, Control *in_from) {
	String target_folder;
	bool target_is_favorites;
	tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
	_get_drag_target_folder(target_folder, target_is_favorites, in_point, in_from);
	if (target_folder.is_empty()) {
		target_folder = get_current_directory();
	}
	StageDock::get_singleton()->save_branch_to_file(target_folder);
}

void FileSystemDock::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}
	const Dictionary drag_data = in_data_arg;
	if (drag_data.has("favorite")) {
		_drop_favorites(drag_data, in_point);
		return;
	}

	const String type = drag_data["type"];
	if (type == "resource") {
		_drop_resource(drag_data, in_point, in_from);
	} else if (type == "files" || type == "files_and_dirs") {
		_drop_files(drag_data, in_point, in_from);
	} else if (type == "nodes") {
		_drop_nodes(in_point, in_from);
	}
}

void FileSystemDock::_get_drag_target_folder(String &target, bool &target_favorites, const Point2 &in_point, Control *in_from) const {
	target = String();
	target_favorites = false;

	if (in_from == files) {
		// The file list has no folder to hover from the keyboard, so it falls back to the open folder.
		const int pressed_item = in_point == NO_POINTER ? -1 : files->get_item_at_position(in_point, true);
		if (pressed_item == -1) {
			target = get_current_directory();
			return;
		}
		const String item_path = files->get_item_metadata(pressed_item);
		target = item_path.ends_with("/") ? item_path : current_path.get_base_dir();
		return;
	}

	TreeDropPoint drop;
	if (in_from != tree || !_get_tree_drop_point(in_point, drop)) {
		return;
	}
	TreeItem *favorites_row = tree->get_root()->get_first_child();
	const FileSystemDockDrag::FolderTarget found = FileSystemDockDrag::tree_drop_target(drop.item == favorites_row, drop.item->get_parent() == favorites_row, drop.section, drop.item->get_metadata(0));
	target = found.folder;
	target_favorites = found.favorites;
}
