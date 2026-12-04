/**************************************************************************/
/*  editor_file_dialog.cpp                                                */

#include "editor_file_dialog.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/settings/editor_settings.h"

void EditorFileDialog::_item_menu_id_pressed(int in_option) {
	// Use dependency dialog to delete the entry in the editor, but only for project files.
	if (in_option == ITEM_MENU_DELETE && get_access() == ACCESS_RESOURCES) {
		const PackedInt32Array selected = get_file_item_list()->get_selected_items();
		if (selected.is_empty()) {
			return;
		}

		if (!dependency_remove_dialog) {
			dependency_remove_dialog = heap_new(DependencyRemoveDialog);
			add_child(dependency_remove_dialog);
		}

		const Dictionary meta = get_file_item_list()->get_item_metadata(selected[0]);
		const String delete_path = dir_access->get_current_dir().path_join(meta["name"]);

		if (meta["dir"]) {
			dependency_remove_dialog->show(Vector<String>{ delete_path }, Vector<String>());
		} else {
			dependency_remove_dialog->show(Vector<String>(), Vector<String>{ delete_path });
		}
		return;
	}
	FileDialog::_item_menu_id_pressed(in_option);
}

bool EditorFileDialog::_should_use_native_popup() const {
#ifdef ANDROID_ENABLED
	// Native file dialog on Android, returns a file URI instead of a path and does not support res://, user://, or options. This requires editor-side changes to handle properly, so disabling it for now.
	return false;
#else
	return _can_use_native_popup() && (OS::get_singleton()->is_sandboxed() || GET_EDITOR_SETTING("interface/editor/appearance/use_native_file_dialogs").operator bool());
#endif
}

bool EditorFileDialog::_should_hide_file(const String &in_file) const {
	if (get_access() != FileDialog::ACCESS_RESOURCES) {
		return false;
	}
	const String full_path = dir_access->get_current_dir().path_join(in_file);
	return EditorFileSystem::_should_skip_directory(full_path);
}

Color EditorFileDialog::_get_folder_color(const String &in_path) const {
	return FileSystemDock::get_dir_icon_color(in_path, FileDialog::_get_folder_color(in_path));
}

Vector2i EditorFileDialog::_get_list_mode_icon_size() const {
	return Vector2i();
}

void EditorFileDialog::register_members() {
}

void EditorFileDialog::_validate_property(PropertyInfo &in_property) const {
	// Hide properties controlled by editor settings.
	if (in_property.name == "use_native_dialog" || in_property.name == "show_hidden_files" || in_property.name == "display_mode") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void EditorFileDialog::_dir_contents_changed() {
	if (!EditorFileSystem::get_singleton()) {
		return;
	}

	bool scan_required = false;
	switch (get_access()) {
		case FileDialog::ACCESS_RESOURCES: {
			scan_required = true;
		} break;
		case FileDialog::ACCESS_USERDATA: {
			// Directories within the project dir are unlikely to be accessed.
		} break;
		case FileDialog::ACCESS_FILESYSTEM: {
			// Directories within the project dir may still be accessed.
			const String localized_path = ProjectSettings::get_singleton()->localize_path(get_current_dir());
			scan_required = localized_path.is_resource_file();
		} break;
	}
	if (scan_required) {
		EditorFileSystem::get_singleton()->scan_changes();
	}
}

void EditorFileDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				// Synchronize back favorites and recent directories if they have changed.
				if (favorites_changed) {
					Vector<String> settings_favorites = EditorSettings::get_singleton()->get_favorites();
					Vector<String> current_favorites = get_favorite_list();
					LocalVector<String> to_erase;

					// The favorite list in EditorSettings may have files in between. They need to be handled properly to preserve order.
					for (const String &fav : settings_favorites) {
						if (!fav.ends_with("/")) {
							continue;
						}
						int64_t idx = current_favorites.find(fav);
						if (idx == -1) {
							to_erase.push_back(fav);
						} else {
							current_favorites.remove_at(idx);
						}
					}
					for (const String &fav : to_erase) {
						settings_favorites.erase(fav);
					}
					settings_favorites.append_array(current_favorites);
					EditorSettings::get_singleton()->set_favorites(settings_favorites, false);
				}
				if (recents_changed) {
					EditorSettings::get_singleton()->set_recent_dirs(get_recent_list(), false);
				}
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (!EditorSettings::get_singleton()->check_changed_settings_in_group("filesystem/file_dialog")) {
				break;
			}
			set_show_hidden_files(GET_EDITOR_SETTING("filesystem/file_dialog/show_hidden_files"));
			set_display_mode((DisplayMode)GET_EDITOR_SETTING("filesystem/file_dialog/display_mode").operator int());
		} break;
	}
}
