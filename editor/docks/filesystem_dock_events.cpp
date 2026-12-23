/**************************************************************************/
/*  filesystem_dock_events.cpp                                            */

#include "core/object/callable_mp.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_foot.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/slider.h"

namespace {

// True when the value changed.
template <class T>
[[nodiscard]] bool assign_if_changed(T &io_target, const T &in_value) {
	if (io_target == in_value) {
		return false;
	}
	io_target = in_value;
	return true;
}

} // namespace

void FileSystemDock::_connect_start_signals() {
	connect_signal_links(EditorFeatureProfileManager::get_singleton(), { { "current_feature_profile_changed", member_callable(this, &FileSystemDock::_feature_profile_changed) } });
	connect_signal_links(EditorFileSystem::get_singleton(), { { "filesystem_changed", member_callable(this, &FileSystemDock::_fs_changed) } });
	connect_signal_links(EditorResourcePreview::get_singleton(), { { "preview_invalidated", member_callable(this, &FileSystemDock::_preview_invalidated) } });

	connect_signal_links(button_file_list_display_mode, { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_toggle_file_display) } });
	connect_signal_links(files, { { "item_activated", member_callable(this, &FileSystemDock::_file_list_activate_file) } });
	connect_signal_links(button_hist_next, { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_fw_history) } });
	connect_signal_links(button_hist_prev, { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_bw_history) } });
	connect_signal_links(file_list_popup, { { SCENE_NAME(id_pressed), member_callable(this, &FileSystemDock::_file_list_rmb_option) } });
	connect_signal_links(tree_popup, { { SCENE_NAME(id_pressed), member_callable(this, &FileSystemDock::_tree_rmb_option) } });
	connect_signal_links(breadcrumbs, { { "path_chosen", member_callable(this, &FileSystemDock::_navigate_to_path).bind(false, true) } });
}

void FileSystemDock::_on_start() {
	_connect_start_signals();

	always_show_folders = bool(GET_EDITOR_SETTING("docks/filesystem/always_show_folders"));
	thumbnail_size_setting = GET_EDITOR_SETTING("docks/filesystem/thumbnail_size");
	thumbnail_size_slider->set_value(thumbnail_size_setting);

	_update_display_mode();

	if (EditorFileSystem::get_singleton()->is_scanning()) {
		_set_scanning_mode();
	} else {
		_update_tree(Vector<String>(), true);
	}
}

void FileSystemDock::_on_drag_begin() {
	const Dictionary drag_data = get_viewport()->gui_get_drag_data();
	if (!tree->is_visible_in_stage() || !drag_data.has("type")) {
		return;
	}

	const String type = drag_data["type"];
	if (drag_data.has("favorite")) {
		// Only a drag of all the favorites can be dropped between the rows.
		if (String(drag_data["favorite"]) == "all") {
			tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);
		}
	} else if (type == "files" || type == "files_and_dirs") {
		tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM | Tree::DROP_MODE_INBETWEEN);
	} else if (type == "nodes" || type == "resource") {
		holding_branch = true;
		for (TreeItem *item = tree->get_next_selected(tree->get_root()); item; item = tree->get_next_selected(item)) {
			tree_items_selected_on_drag_begin.push_back(item);
		}
		list_items_selected_on_drag_begin = files->get_selected_items();
	}
}

void FileSystemDock::_on_drag_end() {
	tree->set_drop_mode_flags(0);
	if (holding_branch) {
		holding_branch = false;
		_reselect_items_selected_on_drag_begin(true);
	}
}

void FileSystemDock::_update_theme_icons() {
	_update_display_mode(true);

	const char *mode_icon = "Panels1";
	if (display_mode == DISPLAY_MODE_VSPLIT) {
		mode_icon = "Panels2";
	} else if (display_mode == DISPLAY_MODE_HSPLIT) {
		mode_icon = "Panels2Alt";
	}
	button_toggle_display_mode->set_button_icon(get_editor_theme_icon(mode_icon));
	button_file_list_display_mode->set_button_icon(get_editor_theme_icon(file_list_display_mode == FILE_LIST_DISPLAY_LIST ? "FileThumbnail" : "FileList"));

	button_new->set_button_icon(get_editor_theme_icon("Add"));
	for (LineEdit *search_box : { tree_search_box, file_list_search_box }) {
		search_box->set_right_icon(get_editor_theme_icon("Search"));
	}
	for (MenuButton *sort_button : { tree_button_sort, file_list_button_sort }) {
		sort_button->set_button_icon(get_editor_theme_icon("Sort"));
	}

	// The history buttons swap their arrows when the text runs right to left.
	const bool is_rtl = is_layout_rtl();
	button_hist_next->set_button_icon(get_editor_theme_icon(is_rtl ? "Back" : "Forward"));
	button_hist_prev->set_button_icon(get_editor_theme_icon(is_rtl ? "Forward" : "Back"));

	overwrite_dialog_scroll->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), "Tree"));
}

void FileSystemDock::_on_editor_settings_changed() {
	bool needs_redraw = assign_if_changed(editor_is_dark_icon_and_font, EditorThemeManager::is_dark_icon_and_font());
	needs_redraw |= assign_if_changed(always_show_folders, bool(GET_EDITOR_SETTING("docks/filesystem/always_show_folders")));

	const int new_thumbnail_size = GET_EDITOR_SETTING("docks/filesystem/thumbnail_size");
	if (assign_if_changed(thumbnail_size_setting, new_thumbnail_size)) {
		thumbnail_size_slider->set_value(thumbnail_size_setting);
		needs_redraw = true;
	}

	if (needs_redraw) {
		update_all();
	}
	if (EditorThemeManager::is_generated_theme_outdated()) {
		_update_display_mode();
	}
}

void FileSystemDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START:
			_on_start();
			break;
		case NOTIFICATION_FRAME:
			if (EditorFileSystem::get_singleton()->is_scanning()) {
				scanning_progress->set_value(EditorFileSystem::get_singleton()->get_scanning_progress() * 100.0f);
			}
			break;
		case NOTIFICATION_DRAG_BEGIN:
			_on_drag_begin();
			break;
		case NOTIFICATION_DRAG_END:
			_on_drag_end();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED:
			_update_theme_icons();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_on_editor_settings_changed();
			break;
	}
}

void FileSystemDock::_update_history_buttons() {
	button_hist_prev->set_disabled(history_pos == 0);
	button_hist_next->set_disabled(history_pos == history.size() - 1);
}

void FileSystemDock::_refresh_import_dock() {
	import_dock_needs_update = true;
	_update_import_dock();
}

void FileSystemDock::_fs_changed() {
	_update_history_buttons();
	scanning_vb->hide();
	split_box->show();
	foot->set_visible(display_mode != DISPLAY_MODE_TREE_ONLY);
	update_all();

	if (!select_after_scan.is_empty()) {
		_navigate_to_path(select_after_scan);
		select_after_scan.clear();
		_refresh_import_dock();
	}

	set_frame_enabled(false);
	if (had_focus) {
		had_focus->grab_focus();
		had_focus = nullptr;
	}
}

void FileSystemDock::_set_scanning_mode() {
	button_hist_prev->set_disabled(true);
	button_hist_next->set_disabled(true);
	split_box->hide();
	foot->hide();
	scanning_vb->show();
	set_frame_enabled(true);
	const bool is_scanning = EditorFileSystem::get_singleton()->is_scanning();
	scanning_progress->set_value(is_scanning ? EditorFileSystem::get_singleton()->get_scanning_progress() * 100 : 0);
}

void FileSystemDock::_update_history() {
	current_path = history[history_pos];
	_update_path_row();

	file_list_search_box->clear();
	tree_search_box->clear();
	searched_tokens.clear();

	if (tree->is_visible()) {
		tree->deselect_all();
		_update_tree(get_uncollapsed_paths());
		tree->grab_focus(true);
	}
	if (file_list_vb->is_visible()) {
		files->deselect_all();
		_update_file_list(false);
	}
	_update_history_buttons();
}

void FileSystemDock::_push_to_history() {
	if (history[history_pos] != current_path) {
		// A new place cuts off what was ahead in the history.
		history.resize(history_pos + 1);
		history.push_back(current_path);
		history_pos++;

		if (history.size() > history_max_size) {
			history.remove_at(0);
			history_pos = history_max_size - 1;
		}
	}
	_update_history_buttons();
}
