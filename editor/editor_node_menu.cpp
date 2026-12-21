/**************************************************************************/
/*  editor_node_menu.cpp                                                  */

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/version.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_scene_save_rules.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/project_export.h"
#include "editor/export/project_zip_packer.h"
#include "editor/file_system/editor_paths.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/script/find_in_files.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_about.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/resources/prefab.h"
#include "scene/stage/timer.h"
#include "scene/ui/button.h"
#include "scene/ui/control.h"
#include "systems/display/display_system.h"
#include "systems/display/display_system_enums.h"

#ifndef ANDROID_ENABLED
#include "editor/export/android_sdk_manager.h"
#endif // ANDROID_ENABLED

#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
#include "editor/import/fbx_importer_manager.h"
#endif

#ifdef WEB_ENABLED
extern "C" {
extern void orblit_js_os_download_buffer(const uint8_t *in_buf_arg, int in_buf_size_arg, const char *in_name_arg, const char *in_mime);
}
#endif // WEB_ENABLED

namespace EditorNodeMenu {

constexpr int ANY_MOUSE_BUTTON = int(MouseButtonMask::LEFT | MouseButtonMask::RIGHT | MouseButtonMask::MIDDLE | MouseButtonMask::MB_XBUTTON1 | MouseButtonMask::MB_XBUTTON2);

bool is_mouse_button_down() {
	return (int(Input::get_singleton()->get_mouse_button_mask()) & ANY_MOUSE_BUTTON) != 0;
}

void set_file_filters(EditorFileDialog *in_dialog, const List<String> &in_extensions) {
	in_dialog->clear_filters();
	for (const String &extension : in_extensions) {
		in_dialog->add_filter("*." + extension, extension.to_upper());
	}
}

} //namespace EditorNodeMenu

void EditorNode::_menu_option_confirm(int in_option, bool in_confirmed) {
	if (!in_confirmed && _try_save_script_in_view(in_option)) {
		return;
	}

	// The confirmation dialogs repeat the option that opened them.
	if (!in_confirmed) {
		current_menu_option = (MenuOptions)in_option;
	}

	switch (in_option) {
		case SCENE_NEW_SCENE:
			new_scene();
			break;
		case SCENE_NEW_INHERITED_SCENE:
		case SCENE_OPEN_SCENE:
			_popup_scene_open_dialog(in_option == SCENE_OPEN_SCENE ? TTR("Open Scene") : TTR("Open Base Scene"));
			break;
		case SCENE_OPEN_PREV:
			_open_previous_scene();
			break;
		case EditorSceneTabs::SCENE_CLOSE_OTHERS:
			_close_scene_tabs(0, scene_tabs->get_option_tab(), -1);
			break;
		case EditorSceneTabs::SCENE_CLOSE_RIGHT:
			_close_scene_tabs(scene_tabs->get_option_tab() + 1, -1, -1);
			break;
		case SCENE_CLOSE_ALL:
			_close_scene_tabs(0, -1, -1);
			break;
		case SCENE_CLOSE:
			_scene_tab_closed(editor_data.get_edited_scene());
			break;
		case EditorSceneTabs::SCENE_CLOSE:
			_scene_tab_closed(scene_tabs->get_option_tab());
			break;
		case SCENE_TAB_CLOSE:
		case SCENE_SAVE_SCENE:
		case EditorSceneTabs::SCENE_SAVE_SCENE:
			if (_save_open_scene(in_option)) {
				break;
			}
			[[fallthrough]];
		case SCENE_MULTI_SAVE_AS_SCENE:
		case SCENE_SAVE_AS_SCENE:
		case EditorSceneTabs::SCENE_SAVE_AS_SCENE:
			_begin_save_scene_as(in_option);
			break;
		case EditorSceneTabs::SCENE_SET_AS_MAIN_SCENE:
			_set_tab_scene_as_main();
			break;
		case SCENE_SAVE_ALL_SCENES:
			if (!in_confirmed && _is_script_file_in_view()) {
				ScriptEditor::get_singleton()->save_all_scripts();
			}
			_save_all_scenes();
			break;
		case EditorSceneTabs::SCENE_RUN:
			_run_tab_scene();
			break;
		case SCENE_UNDO:
			_undo_with_log();
			break;
		case SCENE_REDO:
			_redo_with_log();
			break;
		case SCENE_RELOAD_SAVED_SCENE:
			_reload_saved_scene(in_confirmed);
			break;
		case EditorSceneTabs::SCENE_SHOW_IN_FILESYSTEM:
			_show_tab_scene_in_filesystem();
			break;
		case SCENE_QUICK_OPEN:
			_popup_quick_open("Resource");
			break;
		case SCENE_QUICK_OPEN_SCENE:
			_popup_quick_open("Prefab");
			break;
		case SCENE_QUICK_OPEN_SCRIPT:
			_popup_quick_open("Script");
			break;
		default:
			_project_menu_option(in_option, in_confirmed);
	}
}

bool EditorNode::_try_save_script_in_view(int in_option) {
	// On the Logic screen the save commands act on the file in view, as in a code editor.
	if (!_is_script_file_in_view() || (in_option != SCENE_SAVE_SCENE && in_option != SCENE_SAVE_AS_SCENE)) {
		return false;
	}
	if (in_option == SCENE_SAVE_SCENE) {
		ScriptEditor::get_singleton()->save_current_script();
	} else {
		ScriptEditor::get_singleton()->save_current_script_as();
	}
	return true;
}

void EditorNode::_popup_scene_open_dialog(const String &in_title) {
	file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("Prefab", &extensions);
	EditorNodeMenu::set_file_filters(file, extensions);

	if (const Entity *scene = editor_data.get_edited_scene_root()) {
		file->set_current_path(scene->get_scene_file_path());
	}
	file->set_title(in_title);
	file->popup_file_dialog();
}

void EditorNode::_popup_quick_open(const StringName &in_base_type) {
	quick_open_dialog->popup_dialog({ in_base_type }, member_callable(this, &EditorNode::_quick_opened), true);
}

void EditorNode::_open_previous_scene() {
	if (prev_closed_scenes.is_empty()) {
		return;
	}
	const String path = ResourceUID::ensure_path_nocheck(prev_closed_scenes[prev_closed_scenes.size() - 1]);
	if (!path.is_empty() && ResourceLoader::exists(path)) {
		open_scene(path);
	} else {
		prev_closed_scenes.resize(prev_closed_scenes.size() - 1);
	}
}

void EditorNode::_close_scene_tabs(int in_first, int in_except, int in_menu_option) {
	tab_closing_menu_option = in_menu_option;
	for (int tab = in_first; tab < editor_data.get_edited_scene_count(); tab++) {
		if (tab != in_except) {
			tabs_to_close.push_back(editor_data.get_scene_path(tab));
		}
	}
	_proceed_closing_scene_tabs();
}

bool EditorNode::_save_open_scene(int in_option) {
	int tab = -1;
	if (in_option == SCENE_TAB_CLOSE) {
		tab = tab_closing_idx;
	} else if (in_option == EditorSceneTabs::SCENE_SAVE_SCENE) {
		tab = scene_tabs->get_option_tab();
	}
	const Entity *scene = editor_data.get_edited_scene_root(tab);
	if (!scene || scene->get_scene_file_path().is_empty()) {
		return false;
	}

	const String scene_path = scene->get_scene_file_path();
	if (!DirAccess::exists(scene_path.get_base_dir())) {
		show_save_accept(vformat(TTR("%s no longer exists! Please specify a new save location."), scene_path.get_base_dir()));
		return true;
	}
	if (tab != editor_data.get_edited_scene()) {
		_save_scene_with_preview(scene_path, tab);
	} else {
		_save_scene_with_preview(scene_path);
	}
	if (tab != -1) {
		_discard_changes();
	}
	save_editor_layout_delayed();
	return true;
}

void EditorNode::_begin_save_scene_as(int in_option) {
	int tab = -1;
	if (in_option == SCENE_TAB_CLOSE) {
		tab = tab_closing_idx;
	} else if (in_option == EditorSceneTabs::SCENE_SAVE_SCENE || in_option == EditorSceneTabs::SCENE_SAVE_AS_SCENE) {
		tab = scene_tabs->get_option_tab();
		current_menu_option = SCENE_TAB_SAVE_SCENE;
	}

	const Entity *scene = editor_data.get_edited_scene_root(tab);
	if (scene) {
		_popup_save_scene_as_dialog(*scene);
	} else {
		_save_data_of_rootless_scene(in_option);
	}
}

void EditorNode::_save_data_of_rootless_scene(int in_option) {
	if (in_option == SCENE_SAVE_SCENE) {
		// Ctrl + S saves the script in view only when a scene is open, and this scene has no root node.
		// Saving it here keeps the shortcut working, like Ctrl + Alt + S does.
		ScriptEditor::get_singleton()->save_current_script();
	}

	const int saved = _save_external_resources(true);
	if (saved > 0) {
		EditorToaster::get_singleton()->popup_str(vformat(TTR("The current scene has no root node, but %d modified external resource(s) and/or plugin data were saved anyway."), saved), EditorToaster::SEVERITY_INFO);
	} else if (in_option == SCENE_SAVE_AS_SCENE) {
		// Ctrl + S stays quiet here so the dialog does not get in the way of saving the script.
		show_warning(TTR("A root node is required to save the scene. You can add a root node using the Scene dock."));
	}
}

void EditorNode::_popup_save_scene_as_dialog(const Entity &in_scene) {
	file->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);

	List<String> extensions;
	Ref<Prefab> saver_probe = heap_new(Prefab);
	ResourceSaver::get_recognized_extensions(saver_probe, &extensions);
	EditorNodeMenu::set_file_filters(file, extensions);

	const String suggested = EditorSceneSaveRules::get_suggested_path(in_scene.get_scene_file_path(), adjust_scene_name_casing(in_scene.get_name()), extensions);
	if (!suggested.is_empty()) {
		file->set_current_path(suggested);
	}
	file->set_title(TTR("Save Scene As..."));
	file->popup_file_dialog();
}

void EditorNode::_set_tab_scene_as_main() {
	const String scene_path = editor_data.get_scene_path(scene_tabs->get_option_tab());
	if (!scene_path.is_empty()) {
		ProjectSettings::get_singleton()->set("application/run/main_scene", ResourceUID::path_to_uid(scene_path));
		ProjectSettings::get_singleton()->save();
		FileSystemDock::get_singleton()->update_all();
		return;
	}
	_menu_option_confirm(EditorSceneTabs::SCENE_SAVE_AS_SCENE, true);
	current_menu_option = SCENE_TAB_SAVE_AS_MAIN_SCENE; // Replaces SCENE_TAB_SAVE_SCENE.
	file->set_title(TTR("Save new main scene..."));
}

void EditorNode::_run_tab_scene() {
	const Entity *scene = editor_data.get_edited_scene_root(scene_tabs->get_option_tab());
	if (!scene) {
		return;
	}

	const String scene_path = scene->get_scene_file_path();
	if (!scene_path.is_empty()) {
		project_run_bar->play_custom_scene(scene_path);
		return;
	}
	_menu_option_confirm(EditorSceneTabs::SCENE_SAVE_AS_SCENE, true);
	current_menu_option = SCENE_TAB_SAVE_AS_AND_RUN; // Replaces SCENE_TAB_SAVE_SCENE.
	file->set_title(TTR("Save scene before running..."));
}

void EditorNode::_show_tab_scene_in_filesystem() {
	const String path = editor_data.get_scene_path(scene_tabs->get_option_tab());
	if (!path.is_empty()) {
		FileSystemDock::get_singleton()->navigate_to_path(path);
	}
}

String EditorNode::_describe_history_step(bool in_undo, int in_history_id, const String &in_action) const {
	switch (in_history_id) {
		case EditorUndoRedoManager::GLOBAL_HISTORY:
			return vformat(in_undo ? TTR("Global Undo: %s") : TTR("Global Redo: %s"), in_action);
		case EditorUndoRedoManager::REMOTE_HISTORY:
			return vformat(in_undo ? TTR("Remote Undo: %s") : TTR("Remote Redo: %s"), in_action);
		default:
			return vformat(in_undo ? TTR("Scene Undo: %s") : TTR("Scene Redo: %s"), in_action);
	}
}

void EditorNode::_undo_with_log() {
	if (EditorNodeMenu::is_mouse_button_down()) {
		log->add_message(TTR("Can't undo while mouse buttons are pressed."), EditorLog::MSG_TYPE_EDITOR);
	} else {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		// The step that is undone is the current one, so it is named before it goes.
		const String action = undo_redo->get_current_action_name();
		const int history_id = undo_redo->get_current_action_history_id();
		if (!undo_redo->undo()) {
			log->add_message(TTR("Nothing to undo."), EditorLog::MSG_TYPE_EDITOR);
		} else if (!action.is_empty()) {
			log->add_message(_describe_history_step(true, history_id, action), EditorLog::MSG_TYPE_EDITOR);
		}
	}
	_update_unsaved_cache();
}

void EditorNode::_redo_with_log() {
	if (EditorNodeMenu::is_mouse_button_down()) {
		log->add_message(TTR("Can't redo while mouse buttons are pressed."), EditorLog::MSG_TYPE_EDITOR);
		_update_unsaved_cache();
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (!undo_redo->redo()) {
		log->add_message(TTR("Nothing to redo."), EditorLog::MSG_TYPE_EDITOR);
		_update_unsaved_cache();
		return;
	}
	// The step that was redone is the current one now. A step with no name leaves the unsaved mark as it was.
	const String action = undo_redo->get_current_action_name();
	if (action.is_empty()) {
		return;
	}
	log->add_message(_describe_history_step(false, undo_redo->get_current_action_history_id(), action), EditorLog::MSG_TYPE_EDITOR);
	_update_unsaved_cache();
}

void EditorNode::_reload_saved_scene(bool in_confirmed) {
	const int tab = editor_data.get_edited_scene();
	const String scene_path = editor_data.get_scene_path(tab);
	if (scene_path.is_empty()) {
		show_warning(TTR("Can't reload a scene that was never saved."));
		return;
	}

	if (unsaved_cache && !in_confirmed) {
		confirmation->set_ok_button_text(TTRC("Save & Reload"));
		const String unsaved_message = _get_unsaved_scene_dialog_text(scene_path, editor_data.get_scene_time_opened(tab));
		confirmation->set_text(unsaved_message + "\n\n" + TTR("Save before reloading the scene?"));
		confirmation->popup_centered();
		confirmation_button->show();
		confirmation_button->grab_focus();
		return;
	}
	if (unsaved_cache) {
		_save_scene_with_preview(scene_path);
	}
	_discard_changes();
}

String EditorNode::_get_unsaved_scene_dialog_text(const String &in_scene_filename, uint64_t in_opened_timestamp) {
	const uint64_t modified_timestamp = FileAccess::get_modified_time(in_scene_filename);
	// Opening a scene counts as a save point. Without that, a project reopened a day later would read "modified 24 hours ago".
	const uint64_t seconds_since_change = Time::get_singleton()->get_unix_time_from_system() - MAX(in_opened_timestamp, modified_timestamp);
	return EditorSceneSaveRules::describe_unsaved_scene(in_scene_filename, seconds_since_change, in_opened_timestamp > modified_timestamp);
}

void EditorNode::_project_menu_option(int in_option, bool in_confirmed) {
	switch (in_option) {
		case PROJECT_EXPORT:
			project_export->popup_export();
			break;
		case PROJECT_PACK_AS_ZIP:
			_popup_pack_as_zip();
			break;
		case PROJECT_OPEN_SETTINGS:
			project_settings_editor->popup_project_settings();
			break;
		case PROJECT_FIND_IN_FILES:
		case PROJECT_REPLACE_IN_FILES:
			FindInFiles::get_singleton()->open_dock("", PROJECT_REPLACE_IN_FILES == in_option);
			break;
		case PROJECT_SETUP_ANDROID_BUILD:
			_start_android_setup(in_confirmed);
			break;
		case PROJECT_OPEN_USER_DATA_FOLDER:
			// The folder is created first because it is missing after a rename in the project settings until the project is saved.
			OS::get_singleton()->ensure_user_data_dir();
			OS::get_singleton()->shell_show_in_file_manager(OS::get_singleton()->get_user_data_dir(), true);
			break;
		case PROJECT_DOWNLOAD_SOURCE:
			_download_project_source();
			break;
		case SCENE_QUIT:
		case PROJECT_QUIT_TO_PROJECT_MANAGER:
		case TOOLS_CLEAR_PROJECT_CACHE:
		case PROJECT_RELOAD_CURRENT_PROJECT:
			_close_editor_option(in_option, in_confirmed);
			break;
		default:
			_editor_menu_option(in_option);
	}
}

void EditorNode::_editor_menu_option(int in_option) {
	switch (in_option) {
		case SPINNER_UPDATE_CONTINUOUSLY:
			_set_update_spinner_setting("interface/editor/display/update_continuously", true);
			show_warning(TTR("This option is deprecated. Situations where refresh must be forced are now considered a bug. Please report."));
			break;
		case SPINNER_UPDATE_WHEN_CHANGED:
			_set_update_spinner_setting("interface/editor/display/update_continuously", false);
			break;
		case SPINNER_UPDATE_SPINNER_HIDE:
			_set_update_spinner_setting("interface/editor/appearance/show_update_spinner", 2); // Disabled
			break;
		case EDITOR_OPEN_SETTINGS:
			editor_settings_dialog->popup_edit_settings();
			break;
		case EDITOR_OPEN_DATA_FOLDER:
			OS::get_singleton()->shell_show_in_file_manager(EditorPaths::get_singleton()->get_data_dir(), true);
			break;
		case EDITOR_OPEN_CONFIG_FOLDER:
			OS::get_singleton()->shell_show_in_file_manager(EditorPaths::get_singleton()->get_config_dir(), true);
			break;
		case EDITOR_MANAGE_EXPORT_TEMPLATES:
			export_template_manager->popup_manager();
			break;
		case EDITOR_CONFIGURE_FBX_IMPORTER:
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
			fbx_importer_manager->show_dialog();
#endif
			break;
		case EDITOR_MANAGE_FEATURE_PROFILES:
			feature_profile_manager->popup_centered_clamped(Size2(900, 800) * EDSCALE, 0.8);
			break;
		case EDITOR_TOGGLE_FULLSCREEN:
			_toggle_fullscreen();
			break;
		case EDITOR_TAKE_SCREENSHOT:
			screenshot_timer->start();
			break;
		case SETTINGS_PICK_MAIN_SCENE:
			_popup_scene_open_dialog(TTR("Pick a Main Scene"));
			break;
		case EDITOR_COMMAND_PALETTE:
			command_palette->open_popup();
			break;
		default:
			_help_menu_option(in_option);
	}
}

void EditorNode::_help_menu_option(int in_option) {
	switch (in_option) {
		case HELP_SEARCH:
			emit_signal(CACHED_NAME("request_help_search"), "");
			break;
		case HELP_DOCS:
			OS::get_singleton()->shell_open(ORBLIT_VERSION_DOCS_URL "/");
			break;
		case HELP_REPORT_A_BUG:
			OS::get_singleton()->shell_open("https://github.com/ChxisB/orblit/issues");
			break;
		case HELP_COPY_SYSTEM_INFO:
			DisplaySystem::get_singleton()->clipboard_set(_get_system_info());
			break;
		case HELP_COMMUNITY:
			OS::get_singleton()->shell_open(ORBLIT_VERSION_DOCS_URL "/community/");
			break;
		case HELP_ABOUT:
			_open_about();
			break;
	}
}

void EditorNode::_set_update_spinner_setting(const String &in_key, const Variant &in_value) {
	EditorSettings::get_singleton()->set(in_key, in_value);
	_update_update_spinner();
}

void EditorNode::_popup_pack_as_zip() {
	const String resource_path = ProjectSettings::get_singleton()->get_resource_path();
	file_pack_zip->set_current_path(resource_path.substr(0, resource_path.rfind_char('/')) + "/");
	file_pack_zip->set_current_file(ProjectZIPPacker::get_project_zip_safe_name());
	file_pack_zip->popup_file_dialog();
}

void EditorNode::_start_android_setup(bool in_confirmed) {
#ifndef ANDROID_ENABLED
	if (!(AndroidSDKManager::is_android_sdk_setup() && AndroidSDKManager::is_java_sdk_setup())) {
		const Callable setup = member_callable(this, &EditorNode::_setup_android_build).bind(in_confirmed);
		android_sdk_manager->run_setup(setup, setup);
		return;
	}
#endif
	_setup_android_build(in_confirmed);
}

void EditorNode::_download_project_source() {
#ifdef WEB_ENABLED
	const String output_name = ProjectZIPPacker::get_project_zip_safe_name();
	const String output_path = String("/tmp").path_join(output_name);
	ProjectZIPPacker::pack_project_zip(output_path);

	{
		Ref<FileAccess> f = FileAccess::open(output_path, FileAccess::READ);
		RETURN_IF_MSG(f.is_null(), "Unable to create ZIP file.");
		LocalVector<uint8_t> buf;
		buf.resize(f->get_length());
		f->get_buffer(buf.ptr(), buf.size());
		orblit_js_os_download_buffer(buf.ptr(), buf.size(), output_name.utf8().get_data(), "application/zip");
	}

	// The archive now lives in the user's own filesystem as a download, so the temporary copy goes.
	DirAccess::remove_file_or_error(output_path);
#endif
}

void EditorNode::_toggle_fullscreen() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	const DisplaySystemEnums::WindowMode mode = display->window_get_mode();
	const bool was_fullscreen = mode == DisplaySystemEnums::WINDOW_MODE_FULLSCREEN || mode == DisplaySystemEnums::WINDOW_MODE_EXCLUSIVE_FULLSCREEN;
	if (was_fullscreen) {
		display->window_set_mode(prev_mode);
	} else {
		prev_mode = mode;
		display->window_set_mode(DisplaySystemEnums::WINDOW_MODE_FULLSCREEN);
	}
#ifdef ANDROID_ENABLED
	EditorSettings::get_singleton()->set("_is_editor_fullscreen", !was_fullscreen);
	EditorSettings::get_singleton()->save();
#endif
}

void EditorNode::_open_about() {
	if (!about) {
		about = heap_new(EditorAbout);
		gui_base->add_child(about);
	}
	about->popup_centered(Size2(780, 500) * EDSCALE);
}

void EditorNode::_close_editor_option(int in_option, bool in_confirmed) {
	if (in_confirmed && _try_finish_pending_step()) {
		in_confirmed = false;
	}
	if (in_confirmed) {
		_save_external_resources();
		_discard_changes();
		return;
	}

	const bool is_restart = in_option == PROJECT_RELOAD_CURRENT_PROJECT || in_option == TOOLS_CLEAR_PROJECT_CACHE;
	if (!_ask_to_stop_running(is_restart)) {
		_ask_to_save_before_closing(in_option, is_restart);
	}
}

bool EditorNode::_try_finish_pending_step() {
	if (plugin_to_save) {
		plugin_to_save->save_external_data();
		return true;
	}
	if (stop_project_confirmation && project_run_bar->is_playing()) {
		project_run_bar->stop_playing();
		stop_project_confirmation = false;
		return true;
	}
	if (stop_download_confirmation && export_template_manager->is_downloading()) {
		export_template_manager->stop_download();
		stop_download_confirmation = false;
		return true;
	}
	return false;
}

bool EditorNode::_ask_to_stop_running(bool in_restart) {
	if (!stop_project_confirmation && project_run_bar->is_playing()) {
		_popup_stop_confirmation(in_restart ? TTR("Stop running project before reloading the current project?") : TTR("Stop running project before exiting the editor?"), in_restart);
		stop_project_confirmation = true;
		return true;
	}
	if (!stop_download_confirmation && export_template_manager->is_downloading()) {
		_popup_stop_confirmation(TTR("The export templates are still being downloaded."), in_restart);
		stop_download_confirmation = true;
		return true;
	}
	return false;
}

void EditorNode::_popup_stop_confirmation(const String &in_text, bool in_restart) {
	confirmation->set_text(in_text);
	confirmation->set_ok_button_text(in_restart ? TTR("Stop & Reload") : TTR("Stop & Quit"));
	confirmation_button->hide();
	confirmation->reset_size();
	confirmation->popup_centered();
}

void EditorNode::_popup_save_confirmation(const String &in_text, bool in_restart) {
	save_confirmation->set_ok_button_text(in_restart ? TTR("Save & Reload") : TTR("Save & Quit"));
	save_confirmation->set_text(in_text);
	save_confirmation->reset_size();
	save_confirmation->popup_centered();
}

void EditorNode::_ask_to_save_before_closing(int in_option, bool in_restart) {
	const bool save_each = GET_EDITOR_SETTING("interface/editor/behavior/save_each_scene_on_quit");
	if (_next_unsaved_scene(!save_each) == -1) {
		_ask_to_save_other_data(in_restart);
		return;
	}

	if (save_each) {
		_close_scene_tabs(0, -1, current_menu_option);
	} else {
		_popup_save_confirmation(_describe_unsaved_scenes(in_option, in_restart), in_restart);
	}
	DisplaySystem::get_singleton()->window_request_attention();
}

void EditorNode::_ask_to_save_other_data(bool in_restart) {
	if (EditorUndoRedoManager::get_singleton()->is_history_unsaved(EditorUndoRedoManager::GLOBAL_HISTORY)) {
		_popup_save_confirmation(in_restart ? TTR("Save modified resources before reloading?") : TTR("Save modified resources before closing?"), in_restart);
		return;
	}

	plugin_to_save = nullptr;
	for (int i = 0; i < editor_data.get_editor_plugin_count(); i++) {
		const String unsaved_status = editor_data.get_editor_plugin(i)->get_unsaved_status();
		if (!unsaved_status.is_empty()) {
			_popup_save_confirmation(unsaved_status, in_restart);
			plugin_to_save = editor_data.get_editor_plugin(i);
			return;
		}
	}
	_discard_changes();
}

String EditorNode::_describe_unsaved_scenes(int in_option, bool in_restart) {
	String unsaved_scenes;
	for (int i = _next_unsaved_scene(true, 0); i != -1; i = _next_unsaved_scene(true, i + 1)) {
		unsaved_scenes += "\n            " + editor_data.get_edited_scene_root(i)->get_scene_file_path();
	}
	if (in_restart) {
		return TTR("Save changes to the following scene(s) before reloading?") + unsaved_scenes;
	}
	return (in_option == SCENE_QUIT ? TTR("Save changes to the following scene(s) before quitting?") : TTR("Save changes to the following scene(s) before opening Project Manager?")) + unsaved_scenes;
}

void EditorNode::_menu_option(int in_option) {
	_menu_option_confirm(in_option, false);
}

void EditorNode::_menu_confirm_current() {
	_menu_option_confirm(current_menu_option, true);
}

void EditorNode::trigger_menu_option(int in_option, bool in_confirmed) {
	_menu_option_confirm(in_option, in_confirmed);
}
