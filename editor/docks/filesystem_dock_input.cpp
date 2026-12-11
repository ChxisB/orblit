/**************************************************************************/
/*  filesystem_dock_input.cpp                                             */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "scene/ui/slider.h"

namespace {

constexpr int THUMBNAIL_ZOOM_STEP = 16;

[[nodiscard]] bool is_new_key_press(const Ref<InputEventKey> &in_key) {
	return in_key.is_valid() && in_key->is_pressed() && !in_key->is_echo();
}

// False when the file has another extension than the files found before it. The search stops then
// and the list is cleared.
bool add_imported_file(const String &in_path, String &io_extension, Vector<String> &io_files) {
	if (!FileAccess::exists(in_path + ".import")) {
		return true;
	}
	if (io_extension.is_empty()) {
		io_extension = in_path.get_extension();
	} else if (io_extension != in_path.get_extension()) {
		io_files.clear();
		return false;
	}
	io_files.push_back(in_path);
	return true;
}

} // namespace

void FileSystemDock::_deselect_tree_items() {
	for (TreeItem *item = tree->get_next_selected(tree->get_root()); item; item = tree->get_next_selected(item)) {
		item->deselect(0);
	}
}

void FileSystemDock::_select_folder_under_drag(const Ref<InputEventMouseMotion> &in_motion) {
	TreeItem *item = tree->get_item_at_position(in_motion->get_position());
	if (!item || !holding_branch) {
		return;
	}
	// A file stands for the folder it sits in.
	String path = item->get_metadata(0);
	while (!path.ends_with("/") && path != "res://" && item->get_parent()) {
		item = item->get_parent();
		path = item->get_metadata(0);
	}

	_deselect_tree_items();
	item->select(0);
	if (display_mode == DisplayMode::DISPLAY_MODE_TREE_ONLY) {
		return;
	}
	files->deselect_all();
	const int list_index = files->find_metadata(path);
	if (list_index != -1) {
		files->select(list_index);
	}
}

void FileSystemDock::_select_tree_item_under_list_drag(const Ref<InputEventMouseMotion> &in_motion) {
	const int index = files->get_item_at_position(in_motion->get_position(), true);
	files->deselect_all();
	String path = get_current_directory();
	if (index != -1) {
		path = files->get_item_metadata(index);
		if (path.ends_with("/") || path == "res://") {
			files->select(index);
		}
	}

	_deselect_tree_items();
	// The row that has the text of the hovered item wins over the row of the folder around it.
	TreeItem *row = index != -1 ? tree->get_item_with_text(files->get_item_text(index)) : nullptr;
	if (!row) {
		row = tree->get_item_with_text(FileSystemDockDrag::parent_row_text(path));
	}
	if (row) {
		row->select(0);
	}
}

void FileSystemDock::_zoom_thumbnails_by_wheel(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button.is_valid() || !in_button->is_command_or_control_pressed() || file_list_display_mode != FILE_LIST_DISPLAY_THUMBNAILS) {
		return;
	}
	const MouseButton wheel = in_button->get_button_index();
	if (wheel != MouseButton::WHEEL_UP && wheel != MouseButton::WHEEL_DOWN) {
		return;
	}
	const int step = wheel == MouseButton::WHEEL_UP ? THUMBNAIL_ZOOM_STEP : -THUMBNAIL_ZOOM_STEP;
	thumbnail_size_slider->set_value(thumbnail_size_setting + step);
	_update_file_list(true);
}

void FileSystemDock::_tree_gui_input(Ref<InputEvent> in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_select_folder_under_drag(motion);
	}

	const Ref<InputEventKey> key = in_event;
	if (!is_new_key_press(key)) {
		return;
	}
	const int option_id = _get_menu_option_from_key(key);
	if (option_id > -1) {
		_tree_rmb_option(option_id);
	} else if (!_handle_custom_context_callback(in_event, _tree_get_selected(false))) {
		return;
	}
	accept_event();
}

void FileSystemDock::_file_list_gui_input(Ref<InputEvent> in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && holding_branch) {
		_select_tree_item_under_list_drag(motion);
	}

	const Ref<InputEventKey> key = in_event;
	if (is_new_key_press(key)) {
		const int option_id = _get_menu_option_from_key(key);
		if (option_id > -1) {
			_file_list_rmb_option(option_id);
		} else if (!_handle_custom_context_callback(in_event, _file_list_get_selected())) {
			return;
		}
		accept_event();
	}

	_zoom_thumbnails_by_wheel(in_event);
}

bool FileSystemDock::_handle_custom_context_callback(Ref<InputEvent> in_event, const PackedStringArray &in_selected) {
	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	Callable callback = plugins->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM, in_event);
	if (callback.is_valid()) {
		plugins->invoke_callback(callback, FileSystemDock::_get_context_data(in_selected));
		return true;
	}

	callback = plugins->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_FILESYSTEM_CREATE, in_event);
	// A create shortcut needs one folder: the root with nothing selected, or the folder of the one item.
	if (!callback.is_valid() || in_selected.size() > 1) {
		return false;
	}
	const String base_dir = in_selected.is_empty() ? String("res://") : in_selected[0].get_base_dir();
	plugins->invoke_callback(callback, FileSystemDock::_get_context_data_for_create(base_dir, in_selected.is_empty()));
	return true;
}

void FileSystemDock::_restore_tree_selection(bool in_reset) {
	bool reselected = false;
	for (TreeItem *item : tree_items_selected_on_drag_begin) {
		if (item->get_tree()) {
			item->select(0);
			reselected = true;
		}
	}
	if (in_reset) {
		tree_items_selected_on_drag_begin.clear();
	}
	// With nothing left to reselect, the res:// row takes the selection.
	if (!reselected) {
		tree->get_root()->get_child(1)->select(0);
	}
}

void FileSystemDock::_reselect_items_selected_on_drag_begin(bool reset) {
	TreeItem *first_selected = tree->get_next_selected(tree->get_root());
	if (first_selected) {
		first_selected->deselect(0);
	}
	if (!tree_items_selected_on_drag_begin.is_empty()) {
		_restore_tree_selection(reset);
	}

	files->deselect_all();
	if (list_items_selected_on_drag_begin.is_empty()) {
		return;
	}
	for (const int index : list_items_selected_on_drag_begin) {
		files->select(index, false);
	}
	if (reset) {
		list_items_selected_on_drag_begin.clear();
	}
}

bool FileSystemDock::_get_imported_files(const String &in_path, String &out_extension, Vector<String> &out_files_arg) const {
	if (!in_path.ends_with("/")) {
		return add_imported_file(in_path, out_extension, out_files_arg);
	}

	const Ref<DirAccess> access = DirAccess::open(in_path);
	RETURN_VALUE_IF(access.is_null(), false);
	if (access->file_exists(".oignore")) {
		return true;
	}

	access->list_dir_begin();
	for (String name = access->get_next(); !name.is_empty(); name = access->get_next()) {
		if (name == "." || name == ".." || name.ends_with(".import")) {
			continue;
		}
		const String child_path = in_path + name + (access->current_is_dir() ? "/" : "");
		if (!_get_imported_files(child_path, out_extension, out_files_arg)) {
			return false;
		}
	}
	access->list_dir_end();
	return true;
}

Vector<String> FileSystemDock::_get_selected_for_import() const {
	return display_mode == DISPLAY_MODE_TREE_ONLY ? _tree_get_selected() : _file_list_get_selected();
}

void FileSystemDock::_update_import_dock() {
	if (!import_dock_needs_update) {
		return;
	}
	_update_selection_changed();

	const Vector<String> selected = _get_selected_for_import();
	// Scanning res:// is costly and unlikely to find anything useful.
	if (!selected.is_empty() && selected[0] == "res://") {
		return;
	}

	Vector<String> imported_files;
	String extension;
	for (const String &path : selected) {
		if (!_get_imported_files(path, extension, imported_files)) {
			break;
		}
	}

	ImportDock *import_dock = ImportDock::get_singleton();
	if (imported_files.is_empty()) {
		import_dock->clear();
	} else if (imported_files.size() == 1) {
		import_dock->set_edit_path(imported_files[0]);
	} else {
		import_dock->set_edit_multiple_paths(imported_files);
	}
	import_dock_needs_update = false;
}
