/**************************************************************************/
/*  editor_node_scene_close.cpp                                           */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_restart_arguments.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/dialogs.h"
#include "startup/main.h"

namespace {
// The first message that an editor plugin gives for unsaved work in the scene, or an empty string.
String plugin_unsaved_status(EditorData &in_data, const String &in_scene_filename) {
	for (int i = 0; i < in_data.get_editor_plugin_count(); i++) {
		const String status = in_data.get_editor_plugin(i)->get_unsaved_status(in_scene_filename);
		if (!status.is_empty()) {
			return status;
		}
	}
	return String();
}

int find_tab_by_path(EditorData &in_data, const String &in_scene_path) {
	for (int tab = 0; tab < in_data.get_edited_scene_count(); tab++) {
		if (in_data.get_scene_path(tab) == in_scene_path) {
			return tab;
		}
	}
	return -1;
}

void trash_existing(const LocalVector<String> &in_paths) {
	if (in_paths.is_empty()) {
		return;
	}
	Ref<DirAccess> access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (const String &path : in_paths) {
		if (access->file_exists(path) || access->dir_exists(path)) {
			OS::get_singleton()->move_to_trash(ProjectSettings::get_singleton()->globalize_path(path));
		}
	}
}

// Everything the editor rebuilds from the project files. It is removed on exit, because the editor
// cannot delete files that it has open.
LocalVector<String> project_cache_paths() {
	return LocalVector<String>{
		"res://.orblit/imported",
		"res://.orblit/exported",
		"res://.orblit/extension_list.cfg",
		"res://.orblit/global_script_class_cache.cfg",
		"res://.orblit/scene_groups_cache.cfg",
		"res://.orblit/uid_cache.bin",
		"res://.orblit/editor/editor_script_doc_cache.oresb",
		"res://.orblit/editor/" + EditorFileSystem::CACHE_FILE_NAME,
		"res://.orblit/editor/filesystem_update4",
	};
}
} // namespace

int EditorNode::_next_unsaved_scene(bool in_valid_filename, int in_start) {
	for (int tab = in_start; tab < editor_data.get_edited_scene_count(); tab++) {
		Entity *root = editor_data.get_edited_scene_root(tab);
		if (!root) {
			continue;
		}
		const String filename = root->get_scene_file_path();
		if (in_valid_filename && filename.is_empty()) {
			continue;
		}
		const bool history_unsaved = EditorUndoRedoManager::get_singleton()->is_history_unsaved(editor_data.get_scene_history_id(tab));
		if (history_unsaved || !plugin_unsaved_status(editor_data, filename).is_empty()) {
			return tab;
		}
	}
	return -1;
}

void EditorNode::_exit_editor(int in_exit_code) {
	exiting = true;
	waiting_for_first_scan = false;
	// The preview thread must be done before the editor starts to tear down.
	resource_preview->stop();
	_save_editor_layout();

	// A dimmed window shows that the editor is busy quitting.
	dim_editor(true);

	// Add-ons get to clean up while the editor is still intact.
	unload_editor_addons();

	trash_existing(files_to_delete_on_exit);
	get_stage()->quit(in_exit_code);
}

void EditorNode::_finish_tab_close() {
	const String closed_path = editor_data.get_scene_path(tab_closing_idx);
	if (!closed_path.is_empty()) {
		_update_prev_closed_scenes(closed_path, true);
	}

	// Tabs stay while the editor quits, because the "restore_scenes_on_load" setting reads them.
	if (!_is_closing_editor()) {
		_remove_scene(tab_closing_idx);
		scene_tabs->update_scene_tabs();
	}
	_proceed_closing_scene_tabs();
}

void EditorNode::_discard_changes(const String &in_str) {
	switch (current_menu_option) {
		case SCENE_CLOSE:
		case SCENE_TAB_CLOSE:
			_finish_tab_close();
			break;
		case SCENE_RELOAD_SAVED_SCENE:
			reload_scene(editor_data.get_scene_path(editor_data.get_edited_scene()));
			confirmation->hide();
			break;
		case SCENE_QUIT:
			project_run_bar->stop_playing();
			_exit_editor(EXIT_SUCCESS);
			break;
		case PROJECT_QUIT_TO_PROJECT_MANAGER:
			_restart_editor(true);
			break;
		case PROJECT_RELOAD_CURRENT_PROJECT:
			_restart_editor();
			break;
		case TOOLS_CLEAR_PROJECT_CACHE:
			files_to_delete_on_exit = project_cache_paths();
			_restart_editor(false);
			break;
	}
}

void EditorNode::_remove_edited_scene(bool in_change_tab) {
	// The editors must hear that nothing is edited before the nodes are freed.
	hide_unused_editors(StageDock::get_singleton());
	editor_selection->clear();
	editor_selection->update(false);

	const int closing_tab = editor_data.get_edited_scene();
	int next_tab = 1;
	if (closing_tab > 0) {
		next_tab = closing_tab - 1;
	} else if (editor_data.get_edited_scene_count() <= 1) {
		// The last tab is replaced by an empty one.
		editor_data.add_edited_scene(-1);
	}

	if (in_change_tab) {
		_set_current_scene(next_tab);
	}
	editor_data.remove_scene(closing_tab);
	_update_title();
	scene_tabs->update_scene_tabs();
}

void EditorNode::_remove_scene(int in_idx_arg, bool in_change_tab) {
	// Scripts may be gone and class icons may have changed, so both caches are dropped.
	// FIXME: the caches should update one script at a time instead of being cleared.
	class_icon_cache.clear();
	editor_data.clear_script_icon_cache();

	_save_editor_states(editor_data.get_scene_path(in_idx_arg), in_idx_arg);
	if (editor_data.get_edited_scene() != in_idx_arg) {
		editor_data.remove_scene(in_idx_arg);
		return;
	}
	_remove_edited_scene(in_change_tab);
}

bool EditorNode::close_scene() {
	const int tab = editor_data.get_edited_scene();
	const bool is_blank_first_tab = tab == 0 && get_edited_scene() == nullptr && editor_data.get_scene_path(tab).is_empty();
	if (is_blank_first_tab) {
		return false;
	}

	tab_closing_idx = tab;
	current_menu_option = SCENE_CLOSE;
	_discard_changes();
	changing_scene = false;
	return true;
}

void EditorNode::_proceed_closing_scene_tabs() {
	if (tabs_to_close.is_empty()) {
		if (!_is_closing_editor()) {
			current_menu_option = -1;
			save_confirmation->hide();
			return;
		}
		current_menu_option = tab_closing_menu_option;
		_menu_option_confirm(tab_closing_menu_option, true);
		return;
	}

	const String next_path = tabs_to_close.front()->get();
	tabs_to_close.pop_front();

	const int tab = find_tab_by_path(editor_data, next_path);
	if (tab < 0) {
		return;
	}
	_scene_tab_closed(tab);
}

void EditorNode::_proceed_save_asing_scene_tabs() {
	if (scenes_to_save_as.is_empty()) {
		return;
	}
	const int tab = scenes_to_save_as.front()->get();
	scenes_to_save_as.pop_front();
	_set_current_scene(tab);
	_menu_option_confirm(SCENE_MULTI_SAVE_AS_SCENE, false);
}

bool EditorNode::_is_closing_editor() const {
	switch (tab_closing_menu_option) {
		case SCENE_QUIT:
		case PROJECT_QUIT_TO_PROJECT_MANAGER:
		case PROJECT_RELOAD_CURRENT_PROJECT:
			return true;
		default:
			return false;
	}
}

void EditorNode::_restart_editor(bool in_goto_project_manager) {
	exiting = true;
	if (project_run_bar->is_playing()) {
		project_run_bar->stop_playing();
	}

	EditorRestartArguments::Plan plan;
	plan.to_project_manager = in_goto_project_manager;
	Entity *open_root = get_stage()->get_edited_scene_root();
	if (!in_goto_project_manager && open_root) {
		plan.scene_to_reopen = open_root->get_scene_file_path();
	}

	_exit_editor(EXIT_SUCCESS);

	plan.executable_dir = OS::get_singleton()->get_executable_path().get_base_dir();
	plan.project_path = ProjectSettings::get_singleton()->get_resource_path();
	plan.clear_shader_cache = !files_to_delete_on_exit.is_empty();

	List<String> forwarded;
	for (const String &argument : Main::get_forwardable_cli_arguments(Main::CLI_SCOPE_TOOL)) {
		forwarded.push_back(argument);
	}
	OS::get_singleton()->set_restart_on_exit(true, EditorRestartArguments::build(forwarded, plan));
}

String EditorNode::_describe_unsaved_scene(int in_tab) {
	const String filename = editor_data.get_edited_scene_root(in_tab)->get_scene_file_path();
	if (!EditorUndoRedoManager::get_singleton()->is_history_unsaved(editor_data.get_scene_history_id(in_tab))) {
		return plugin_unsaved_status(editor_data, filename);
	}
	if (filename.is_empty()) {
		return TTR("This scene was never saved.");
	}
	return _get_unsaved_scene_dialog_text(filename, editor_data.get_scene_time_opened(in_tab));
}

void EditorNode::_scene_tab_closed(int in_tab) {
	current_menu_option = SCENE_TAB_CLOSE;
	tab_closing_idx = in_tab;
	if (!editor_data.get_edited_scene_root(in_tab)) {
		_discard_changes();
		return;
	}

	const String unsaved_message = _describe_unsaved_scene(in_tab);
	if (unsaved_message.is_empty()) {
		_discard_changes();
	} else {
		save_confirmation->set_ok_button_text(TTR("Save & Close"));
		save_confirmation->set_text(unsaved_message + "\n\n" + TTR("Save before closing?"));
		save_confirmation->reset_size();
		save_confirmation->popup_centered();
	}

	save_editor_layout_delayed();
	scene_tabs->update_scene_tabs();
}

void EditorNode::_cancel_close_scene_tab() {
	changing_scene = false;
	tabs_to_close.clear();
	if (_is_closing_editor()) {
		tab_closing_menu_option = -1;
	}
}

void EditorNode::_cancel_confirmation() {
	stop_download_confirmation = false;
	stop_project_confirmation = false;
}

void EditorNode::_prepare_save_confirmation_popup() {
	Window *top_window = get_last_exclusive_window();
	if (save_confirmation->get_window() != top_window) {
		save_confirmation->reparent(top_window);
	}
}
