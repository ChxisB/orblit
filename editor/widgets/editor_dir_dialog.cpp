/**************************************************************************/
/*  editor_dir_dialog.cpp                                                 */

#include "editor_dir_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/directory_create_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

void EditorDirDialog::_update_dir(const Color &in_default_folder_color, const Dictionary &in_assigned_folder_colors, const HashMap<String, Color> &in_folder_colors, bool in_is_dark_icon_and_font, TreeItem *in_item, EditorFileSystemDirectory *in_dir_arg, const String &in_select_path) {
	updating = true;

	const String path = in_dir_arg->get_path();

	in_item->set_metadata(0, path);
	in_item->set_icon(0, tree->get_editor_theme_icon(CACHED_NAME("Folder")));

	if (!in_item->get_parent()) {
		in_item->set_text(0, "res://");
		in_item->set_icon_modulate(0, in_default_folder_color);
	} else {
		if (!opened_paths.has(path) && (in_select_path.is_empty() || !in_select_path.begins_with(path))) {
			in_item->set_collapsed(true);
		}

		in_item->set_text(0, in_dir_arg->get_name());

		if (in_assigned_folder_colors.has(path)) {
			const Color &folder_color = in_folder_colors[in_assigned_folder_colors[path]];
			in_item->set_icon_modulate(0, in_is_dark_icon_and_font ? folder_color : folder_color * FileSystemDock::ITEM_COLOR_SCALE);
			in_item->set_custom_bg_color(0, Color(folder_color, in_is_dark_icon_and_font ? FileSystemDock::ITEM_ALPHA_MIN : FileSystemDock::ITEM_ALPHA_MAX));
		} else {
			TreeItem *parent_item = in_item->get_parent();
			Color parent_bg_color = parent_item->get_custom_bg_color(0);
			if (parent_bg_color != Color()) {
				in_item->set_custom_bg_color(0, in_assigned_folder_colors.has(parent_item->get_metadata(0)) ? parent_bg_color.darkened(FileSystemDock::ITEM_BG_DARK_SCALE) : parent_bg_color);
				in_item->set_icon_modulate(0, parent_item->get_icon_modulate(0));
			} else {
				in_item->set_icon_modulate(0, in_default_folder_color);
			}
		}
	}

	if (path == new_dir_path || !in_item->get_parent()) {
		in_item->select(0);
	}

	updating = false;
	for (int i = 0; i < in_dir_arg->get_subdir_count(); i++) {
		TreeItem *ti = tree->create_item(in_item);
		_update_dir(in_default_folder_color, in_assigned_folder_colors, in_folder_colors, in_is_dark_icon_and_font, ti, in_dir_arg->get_subdir(i));
	}
}

void EditorDirDialog::config(const Vector<String> &in_paths) {
	RETURN_IF(in_paths.is_empty());

	if (in_paths.size() == 1) {
		String path = in_paths[0];
		if (path.ends_with("/")) {
			path = path.substr(0, path.length() - 1);
		}
		// TRANSLATORS: %s is the file name that will be moved or duplicated.
		set_title(vformat(TTR("Move/Duplicate: %s"), path.get_file()));
	} else {
		// TRANSLATORS: %d is the number of files that will be moved or duplicated.
		set_title(vformat(TTRN("Move/Duplicate %d Item", "Move/Duplicate %d Items", in_paths.size()), in_paths.size()));
	}
	base_directory_path = in_paths[0].get_base_dir();
}

void EditorDirDialog::reload(const String &in_path) {
	if (!is_visible()) {
		must_reload = true;
		return;
	}

	tree->clear();
	TreeItem *root = tree->create_item();
	_update_dir(tree->get_theme_color(CACHED_NAME("folder_icon_color"), CACHED_NAME("FileDialog")), FileSystemDock::get_singleton()->get_assigned_folder_colors(), FileSystemDock::get_singleton()->get_folder_colors(), EditorThemeManager::is_dark_icon_and_font(), root, EditorFileSystem::get_singleton()->get_filesystem(), in_path);
	_item_collapsed(root);
	new_dir_path.clear();
	must_reload = false;
}

void EditorDirDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			FileSystemDock::get_singleton()->connect("folder_color_changed", member_callable(this, &EditorDirDialog::reload).bind(""));
			EditorFileSystem::get_singleton()->connect("filesystem_changed", member_callable(this, &EditorDirDialog::reload).bind(""));
			reload();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			EditorFileSystem::get_singleton()->disconnect("filesystem_changed", member_callable(this, &EditorDirDialog::reload));
			FileSystemDock::get_singleton()->disconnect("folder_color_changed", member_callable(this, &EditorDirDialog::reload));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				if (must_reload) {
					reload();
				}

				tree->deselect_all();

				TreeItem *item = tree->get_root();
				const PackedStringArray parts = base_directory_path.trim_prefix("res://").split("/", false);
				if (parts.is_empty()) {
					item->select(0);
					tree->ensure_cursor_is_visible();
					break;
				}

				int i = 0;
				while (i < parts.size()) {
					const String &folder = parts[i];
					for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
						if (child->get_text(0) == folder) {
							i++;
							if (i == parts.size()) {
								TreeItem *parent_item = child->get_parent();
								while (parent_item) {
									parent_item->set_collapsed(false);
									parent_item = parent_item->get_parent();
								}
								child->select(0);
								tree->ensure_cursor_is_visible();
							} else {
								item = child;
							}
							break;
						}
					}
				}
			}
		} break;
	}
}

void EditorDirDialog::_item_collapsed(Object *in_item) {
	TreeItem *item = Object::cast_to<TreeItem>(in_item);

	if (updating) {
		return;
	}

	if (item->is_collapsed()) {
		opened_paths.erase(item->get_metadata(0));
	} else {
		opened_paths.insert(item->get_metadata(0));
	}
}

void EditorDirDialog::_item_activated() {
	TreeItem *ti = tree->get_selected();
	RETURN_IF_NULL(ti);
	if (ti->get_child_count() > 0) {
		ti->set_collapsed(!ti->is_collapsed());
	}
}

void EditorDirDialog::_copy_pressed() {
	TreeItem *ti = tree->get_selected();
	RETURN_IF_NULL(ti);

	hide();
	emit_signal(CACHED_NAME("copy_pressed"), ti->get_metadata(0));
}

void EditorDirDialog::ok_pressed() {
	TreeItem *ti = tree->get_selected();
	RETURN_IF_NULL(ti);

	hide();
	emit_signal(CACHED_NAME("move_pressed"), ti->get_metadata(0));
}

void EditorDirDialog::_make_dir() {
	TreeItem *ti = tree->get_selected();
	RETURN_IF_NULL(ti);
	const String &directory = ti->get_metadata(0);
	makedialog->config(directory, member_callable(this, &EditorDirDialog::_make_dir_confirm).bind(directory), DirectoryCreateDialog::MODE_DIRECTORY, TTR("Create Folder"), "new folder");
	makedialog->popup_centered();
}

void EditorDirDialog::_make_dir_confirm(const String &in_path, const String &in_base_dir) {
	FileSystemDock::get_singleton()->create_directory(in_path, in_base_dir);

	// Multiple level of directories can be created at once.
	String base_dir = in_path.get_base_dir();
	while (true) {
		opened_paths.insert(base_dir + "/");
		if (base_dir == "res://") {
			break;
		}
		base_dir = base_dir.get_base_dir();
	}

	new_dir_path = in_path + "/";
}

void EditorDirDialog::register_members() {
	ADD_SIGNAL(MethodInfo("copy_pressed", PropertyInfo(Variant::STRING, "dir")));
	ADD_SIGNAL(MethodInfo("move_pressed", PropertyInfo(Variant::STRING, "dir")));
}

EditorDirDialog::EditorDirDialog() {
	set_hide_on_ok(false);

	VBoxContainer *vb = heap_new(VBoxContainer);
	add_child(vb);

	HBoxContainer *hb = heap_new(HBoxContainer);
	vb->add_child(hb);

	hb->add_child(heap_new(Label(TTR("Choose target directory:"))));
	hb->add_spacer();

	makedir = heap_new(Button(TTR("Create Folder")));
	hb->add_child(makedir);
	makedir->connect(SCENE_NAME(pressed), member_callable(this, &EditorDirDialog::_make_dir));

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(tree);
	tree->connect("item_activated", member_callable(this, &EditorDirDialog::_item_activated));
	tree->connect("item_collapsed", member_callable(this, &EditorDirDialog::_item_collapsed), CONNECT_DEFERRED);

	set_ok_button_text(TTR("Move"));

	copy = add_button(TTR("Copy"), !DisplaySystem::get_singleton()->get_swap_cancel_ok());
	copy->connect(SCENE_NAME(pressed), member_callable(this, &EditorDirDialog::_copy_pressed));

	makedialog = heap_new(DirectoryCreateDialog);
	add_child(makedialog);
}
