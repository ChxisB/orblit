/**************************************************************************/
/*  export_resource_tree.cpp                                              */

#include "export_resource_tree.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_preset_rules.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/popup_menu.h"

ExportResourceTree::ExportResourceTree(ExportDialogHost *in_host) {
	host = in_host;
	set_custom_minimum_size(Size2(1, 75 * EDSCALE));
	set_theme_type_variation("TreeSecondary");
	connect("item_edited", member_callable(this, &ExportResourceTree::_item_edited));
	connect("check_propagated_to_item", member_callable(this, &ExportResourceTree::_check_propagated));
	connect("custom_popup_edited", member_callable(this, &ExportResourceTree::_popup_requested));

	mode_menu = heap_new(PopupMenu);
	// The tree shows file names as they are, but its menu is translated.
	mode_menu->set_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	mode_menu->add_item(TTRC("Strip Visuals"), EditorExportPreset::MODE_FILE_STRIP);
	mode_menu->add_item(TTRC("Keep"), EditorExportPreset::MODE_FILE_KEEP);
	mode_menu->add_item(TTRC("Remove"), EditorExportPreset::MODE_FILE_REMOVE);
	mode_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ExportResourceTree::_mode_picked));
	add_child(mode_menu);
}

void ExportResourceTree::fill(const Ref<EditorExportPreset> &in_preset) {
	const bool customized = in_preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED;
	TreeItem *root_item = create_item();
	if (customized) {
		set_columns(2);
		set_column_expand(1, false);
		set_column_custom_minimum_width(1, 250 * EDSCALE);
	} else {
		set_columns(1);
	}

	_fill_directory(EditorFileSystem::get_singleton()->get_filesystem(), root_item, in_preset);

	if (customized) {
		_relabel_all();
	}
}

void ExportResourceTree::fill_unwatched(const Ref<EditorExportPreset> &in_preset) {
	const ExportScopedFlag unwatched(filling);
	fill(in_preset);
}

bool ExportResourceTree::_fill_directory(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset) {
	_show_directory(in_dir, in_item, in_preset);
	const bool has_subdirectories = _add_subdirectories(in_dir, in_item, in_preset);
	const bool has_files = _add_files(in_dir, in_item, in_preset);
	return has_subdirectories || has_files;
}

void ExportResourceTree::_show_directory(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset) {
	in_item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	in_item->set_icon(0, get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog")));
	in_item->set_text(0, in_dir->get_name() + "/");
	in_item->set_editable(0, true);
	in_item->set_metadata(0, in_dir->get_path());

	if (in_preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED) {
		_show_file_mode(in_item, in_preset->get_file_export_mode(in_dir->get_path()));
	}
}

bool ExportResourceTree::_add_subdirectories(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset) {
	bool used = false;
	for (int i = 0; i < in_dir->get_subdir_count(); i++) {
		TreeItem *child = create_item(in_item);
		if (_fill_directory(in_dir->get_subdir(i), child, in_preset)) {
			used = true;
		} else {
			heap_delete(child);
		}
	}
	return used;
}

bool ExportResourceTree::_add_files(EditorFileSystemDirectory *in_dir, TreeItem *in_item, const Ref<EditorExportPreset> &in_preset) {
	const bool scenes_only = in_preset->get_export_filter() == EditorExportPreset::EXPORT_SELECTED_SCENES;
	bool used = false;
	for (int i = 0; i < in_dir->get_file_count(); i++) {
		if (export_preset_rules::lists_resource_type(in_dir->get_file_type(i), scenes_only)) {
			_add_file(in_dir, i, in_item, in_preset);
			used = true;
		}
	}
	return used;
}

void ExportResourceTree::_add_file(EditorFileSystemDirectory *in_dir, int in_file, TreeItem *in_parent, const Ref<EditorExportPreset> &in_preset) {
	const String type = in_dir->get_file_type(in_file);
	const String path = in_dir->get_file_path(in_file);

	Ref<Texture2D> icon;
	if (!type.is_empty()) {
		icon = EditorNode::get_singleton()->get_class_icon(type);
	}
	if (icon.is_null()) {
		icon = get_editor_theme_icon(CACHED_NAME("File"));
	}

	TreeItem *item = create_item(in_parent);
	item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	item->set_text(0, in_dir->get_file(in_file));
	item->set_icon(0, icon);
	item->set_editable(0, true);
	item->set_metadata(0, path);

	if (in_preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED) {
		_show_file_mode(item, in_preset->get_file_export_mode(path));
		return;
	}
	item->set_checked(0, in_preset->has_export_file(path));
	item->propagate_check(0);
}

void ExportResourceTree::_show_file_mode(TreeItem *in_item, EditorExportPreset::FileExportMode in_mode) {
	const bool customized = in_mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
	in_item->set_checked(0, customized);
	in_item->set_cell_mode(1, customized ? TreeItem::CELL_MODE_CUSTOM : TreeItem::CELL_MODE_STRING);
	in_item->set_editable(1, customized);
	in_item->set_selectable(1, customized);
	if (customized) {
		in_item->clear_custom_color(1);
	} else {
		in_item->set_custom_color(1, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	}
	in_item->set_metadata(1, in_mode);
}

void ExportResourceTree::_label_file_modes(TreeItem *in_item, EditorExportPreset::FileExportMode in_inherited) {
	EditorExportPreset::FileExportMode mode = (EditorExportPreset::FileExportMode)(int)in_item->get_metadata(1);
	const bool inherited = mode == EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
	if (inherited) {
		mode = in_inherited;
	}

	String label;
	if (mode != EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED) {
		label = mode_menu->get_item_text(mode_menu->get_item_index(mode));
		if (inherited) {
			label += " " + TTR("(Inherited)");
		}
	}
	in_item->set_text(1, label);

	for (int i = 0; i < in_item->get_child_count(); i++) {
		_label_file_modes(in_item->get_child(i), mode);
	}
}

void ExportResourceTree::_relabel_all() {
	_label_file_modes(get_root(), EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED);
}

void ExportResourceTree::_item_edited() {
	if (filling || host->is_filling()) {
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null()) {
		return;
	}
	TreeItem *item = get_edited();
	if (!item) {
		return;
	}

	if (current->get_export_filter() != EditorExportPreset::EXPORT_CUSTOMIZED) {
		item->propagate_check(0);
		return;
	}

	const String path = item->get_metadata(0);
	EditorExportPreset::FileExportMode mode = EditorExportPreset::MODE_FILE_NOT_CUSTOMIZED;
	if (item->is_checked(0)) {
		mode = current->get_file_export_mode(path, EditorExportPreset::MODE_FILE_STRIP);
	}
	current->set_file_export_mode(path, mode);
	_show_file_mode(item, mode);
	_relabel_all();
}

void ExportResourceTree::_check_propagated(Object *in_item, int in_column) {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null()) {
		return;
	}
	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	if (!item) {
		return;
	}

	const String path = item->get_metadata(0);
	if (path.ends_with("/")) {
		return;
	}
	if (item->is_checked(0)) {
		current->add_export_file(path);
	} else {
		current->remove_export_file(path);
	}
}

void ExportResourceTree::_popup_requested(bool in_arrow_clicked) {
	// The popup is placed in the space of the window that holds the tree.
	Window *parent_window = get_window();
	Rect2 bounds = get_custom_popup_rect();
	bounds.position += parent_window->get_global_canvas_transform().get_origin();
	bounds.size *= parent_window->get_global_canvas_transform().get_scale();
	if (!parent_window->is_embedding_subwindows()) {
		bounds.position += parent_window->get_position();
	}
	mode_menu->popup(bounds);
}

void ExportResourceTree::_mode_picked(int in_mode) {
	const Ref<EditorExportPreset> current = host->get_current_preset();
	if (current.is_null()) {
		return;
	}
	// A refill while the menu is open leaves no edited item.
	TreeItem *item = get_edited();
	if (!item) {
		return;
	}

	const EditorExportPreset::FileExportMode mode = (EditorExportPreset::FileExportMode)in_mode;
	current->set_file_export_mode(item->get_metadata(0), mode);
	item->set_metadata(1, mode);
	_relabel_all();
}
