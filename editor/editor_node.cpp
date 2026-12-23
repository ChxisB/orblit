/**************************************************************************/
/*  editor_node.cpp                                                       */

#include "editor/editor_node.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/version.h"
#include "editor/ai/ai_editor_host.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/history_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_filename_rules.h"
#include "editor/editor_interface.h"
#include "editor/editor_log.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node_builder.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/project_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/import/resource_importer_layered_texture.h"
#include "editor/import/spatial/resource_importer_scene.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/plugins/editor_resource_conversion_plugin.h"
#include "editor/project_upgrade/project_upgrade_tool.h"
#include "editor/run/editor_run_bar.h"
#include "editor/run/game_view_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/particle_process_material_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/script/editor_script.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/translations/editor_translation_parser.h"
#include "editor/version_control/version_control_editor_plugin.h"
#include "editor/widgets/editor_about.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_switcher.h"
#include "editor/widgets/editor_title_bar.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/planar/entity_planar.h"
#include "scene/property_utils.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/bone_attachment_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/menu_bar.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/rich_text_label.h"
#include "startup/main.h"
#include "systems/audio/audio_system.h"
#include "systems/audio/audio_system_enums.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

#ifdef ANDROID_ENABLED
#include "editor/widgets/touch_actions_panel.h"
#endif

EditorNode *EditorNode::singleton = nullptr;

// One row holds the pill menus at the left and the view switcher, Search and Play at the right.
static constexpr int MENU_ROW_PAD_LEFT = 20;
static constexpr int MENU_ROW_PAD_RIGHT = 16;

bool EditorProgress::step(const String &in_state_arg, int in_step_arg, bool in_force_refresh) {
	if (!force_background && Thread::is_main_thread()) {
		return EditorNode::progress_task_step(task, in_state_arg, in_step_arg, in_force_refresh);
	} else {
		EditorNode::progress_task_step_bg(task, in_step_arg);
		return false;
	}
}

EditorProgress::EditorProgress(const String &in_task, const String &in_label, int in_amount, bool in_can_cancel, bool in_force_background) {
	if (!in_force_background && Thread::is_main_thread()) {
		EditorNode::progress_add_task(in_task, in_label, in_amount, in_can_cancel);
	} else {
		EditorNode::progress_add_task_bg(in_task, in_label, in_amount);
	}
	task = in_task;
	force_background = in_force_background;
}

EditorProgress::~EditorProgress() {
	if (!force_background && Thread::is_main_thread()) {
		EditorNode::progress_end_task(task);
	} else {
		EditorNode::progress_end_task_bg(task);
	}
}

void EditorNode::disambiguate_filenames(const Vector<String> in_full_paths, Vector<String> &out_filenames) {
	EditorFilenameRules::disambiguate(in_full_paths, out_filenames);
}

void EditorNode::_version_control_menu_option(int in_idx_arg) {
	VersionControlEditorPlugin *vcs_plugin = VersionControlEditorPlugin::get_singleton();
	const int action = vcs_actions_menu->get_item_id(in_idx_arg);
	if (action == VCS_METADATA) {
		vcs_plugin->popup_vcs_metadata_dialog();
	} else if (action == VCS_SETTINGS) {
		vcs_plugin->popup_vcs_set_up_dialog(gui_base);
	}
}

void EditorNode::_native_extensions_reloaded() {
	// The inspected object may be one that the reload changes.
	InspectorDock::get_inspector_singleton()->update_tree();

	// Classes may have been added or removed, so scripts are validated again.
	ScriptEditor::get_singleton()->reload_scripts(true);

	// The script doc cache is skipped. Reading it would undo the doc changes of this session.
	EditorHelp::generate_doc(true, false);
}

void EditorNode::_remove_lock_file() {
	OS::get_singleton()->remove_lock_file();
}

void EditorNode::_reload_project_settings() {
	ProjectSettings::get_singleton()->setup(ProjectSettings::get_singleton()->get_resource_path(), String(), true, true);
}

void EditorNode::_vp_resized() {
}

void EditorNode::_viewport_resized() {
	Window *w = get_window();
	if (w) {
		was_window_windowed_last = w->get_mode() == Window::MODE_WINDOWED;
	}
}

void EditorNode::_titlebar_resized() {
	DisplaySystem::get_singleton()->window_set_window_buttons_offset(Vector2i(title_bar->get_global_position().y + title_bar->get_size().y / 2, title_bar->get_global_position().y + title_bar->get_size().y / 2), DisplaySystemEnums::MAIN_WINDOW_ID);
	const Vector3i &margin = DisplaySystem::get_singleton()->window_get_safe_title_margins(DisplaySystemEnums::MAIN_WINDOW_ID);
	const int left_edge = (gui_base->is_layout_rtl()) ? margin.y : margin.x;
	left_menu_spacer->set_custom_minimum_size(Size2(left_edge + EDSCALE_RND(MENU_ROW_PAD_LEFT), 0));
	const int right_edge = (gui_base->is_layout_rtl()) ? margin.x : margin.y;
	right_menu_spacer->set_custom_minimum_size(Size2(right_edge + EDSCALE_RND(MENU_ROW_PAD_RIGHT), 0));
	if (title_bar) {
		title_bar->set_custom_minimum_size(Size2(0, EditorTitleBar::get_row_height(menu_type == MENU_TYPE_FULL, margin.z - title_bar->get_global_position().y)));
	}
}

// Define a minimum window size to prevent UI elements from overlapping or being cut off.
// The header row is one line of menus and controls, so the window never gets narrower than it.
void EditorNode::_update_window_minimum_size() {
	Window *w = Object::cast_to<Window>(Stage::get_singleton()->get_root());
	if (!w) {
		return;
	}
	const Size2 display_size = DisplaySystem::get_singleton()->screen_get_usable_rect(DisplaySystemEnums::SCREEN_OF_MAIN_WINDOW).size;
	Size2 editor_minimum_size = Size2(1024, 600) * EDSCALE;
	if (title_bar) {
		// The window border margin sits on both sides of the row.
		const int border = 2 * theme->get_constant(CACHED_NAME("window_border_margin"), EditorStringName(Editor));
		editor_minimum_size.x = MAX(editor_minimum_size.x, title_bar->get_combined_minimum_size().x + border);
	}
	// Each axis fits its own display axis. A wide, short display must not shrink the width below what the docks need.
	const Size2 computed_minimum_size = editor_minimum_size.min(display_size);
	w->set_min_size(computed_minimum_size); // Calling it this early doesn't sync the property with DS.
	DisplaySystem::get_singleton()->window_set_min_size(computed_minimum_size);
}

void EditorNode::_update_undo_redo_allowed() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	edit_menu->set_item_disabled(edit_menu->get_item_index(SCENE_UNDO), !undo_redo->has_undo());
	edit_menu->set_item_disabled(edit_menu->get_item_index(SCENE_REDO), !undo_redo->has_redo());
}

void EditorNode::_node_renamed() {
	if (InspectorDock::get_inspector_singleton()) {
		InspectorDock::get_inspector_singleton()->update_tree();
	}
}

void EditorNode::_open_command_palette() {
	command_palette->open_popup();
}

Error EditorNode::load_scene_or_resource(const String &in_path, bool in_ignore_broken_deps, bool in_change_scene_tab_if_already_open) {
	if (ClassRegistry::is_parent_class(ResourceLoader::get_resource_type(in_path), "Prefab")) {
		if (!in_change_scene_tab_if_already_open && EditorNode::get_singleton()->is_scene_open(in_path)) {
			return OK;
		}
		return EditorNode::get_singleton()->open_scene(in_path, in_ignore_broken_deps);
	}
	return EditorNode::get_singleton()->load_resource(in_path, in_ignore_broken_deps);
}

void EditorNode::edit_entity(Entity *in_node_arg) {
	push_item(in_node_arg);
}

void EditorNode::edit_resource(const Ref<Resource> &in_resource) {
	InspectorDock::get_singleton()->edit_resource(in_resource);
}

bool EditorNode::_is_script_file_in_view() const {
	ScriptEditor *scripts = ScriptEditor::get_singleton();
	return scripts != nullptr && editor_main_screen->get_current_tab_control() == scripts && scripts->get_current_editor() != nullptr;
}

String EditorNode::adjust_scene_name_casing(const String &in_root_name) {
	// Automatic casing keeps the casing of the root node.
	const int casing = GET_PROJECT_SETTING("editor/naming/scene_name_casing").operator int();
	if (casing == SCENE_NAME_CASING_PASCAL_CASE) {
		return in_root_name.to_pascal_case();
	}
	if (casing == SCENE_NAME_CASING_SNAKE_CASE) {
		return in_root_name.to_snake_case();
	}
	if (casing == SCENE_NAME_CASING_KEBAB_CASE) {
		return in_root_name.to_kebab_case();
	}
	if (casing == SCENE_NAME_CASING_CAMEL_CASE) {
		return in_root_name.to_camel_case();
	}
	return in_root_name;
}

String EditorNode::adjust_script_name_casing(const String &in_file_name, ScriptLanguage::ScriptNameCasing in_auto_casing) {
	int casing = GET_PROJECT_SETTING("editor/naming/script_name_casing");
	if (casing == ScriptLanguage::SCRIPT_NAME_CASING_AUTO) {
		// The script language says which casing it prefers. A language without a preference leaves the name alone.
		casing = in_auto_casing;
	}
	if (casing == ScriptLanguage::SCRIPT_NAME_CASING_PASCAL_CASE) {
		return in_file_name.to_pascal_case();
	}
	if (casing == ScriptLanguage::SCRIPT_NAME_CASING_SNAKE_CASE) {
		return in_file_name.to_snake_case();
	}
	if (casing == ScriptLanguage::SCRIPT_NAME_CASING_KEBAB_CASE) {
		return in_file_name.to_kebab_case();
	}
	if (casing == ScriptLanguage::SCRIPT_NAME_CASING_CAMEL_CASE) {
		return in_file_name.to_camel_case();
	}
	return in_file_name;
}

bool EditorNode::has_previous_closed_scenes() const {
	return !prev_closed_scenes.is_empty();
}

void EditorNode::edit_foreign_resource(Ref<Resource> in_resource) {
	open_scene(in_resource->get_path().get_slice("::", 0));
	member_callable(InspectorDock::get_singleton(), &InspectorDock::edit_resource).call_deferred(in_resource);
}

void EditorNode::request_instantiate_scene(const String &in_path) {
	StageDock::get_singleton()->instantiate(in_path);
}

void EditorNode::request_instantiate_scenes(const Vector<String> &in_files_arg) {
	StageDock::get_singleton()->instantiate_scenes(in_files_arg);
}

String EditorNode::get_multiwindow_support_tooltip_text() const {
	if (Stage::get_singleton()->get_root()->is_embedding_subwindows()) {
		if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SUBWINDOWS)) {
			return TTR("Multi-window support is not available because the `--single-window` command line argument was used to start the editor.");
		} else {
			return TTR("Multi-window support is not available because the current platform doesn't support multiple windows.");
		}
	} else if (GET_EDITOR_SETTING("interface/editor/display/single_window_mode")) {
		return TTR("Multi-window support is not available because Interface > Editor > Single Window Mode is enabled in the editor settings.");
	}

	return TTR("Multi-window support is not available because Interface > Multi Window > Enable is disabled in the editor settings.");
}

void EditorNode::_inherit_request(String in_file) {
	current_menu_option = SCENE_NEW_INHERITED_SCENE;
	_dialog_action(in_file);
}

void EditorNode::_instantiate_request(const Vector<String> &in_files_arg) {
	request_instantiate_scenes(in_files_arg);
}

void EditorNode::_close_messages() {
	old_split_ofs = center_split->get_split_offset();
	center_split->set_split_offset(0);
}

void EditorNode::_show_messages() {
	center_split->set_split_offset(old_split_ofs);
}

void EditorNode::_project_run_started() {
	if (bool(GET_EDITOR_SETTING("run/output/always_clear_output_on_play"))) {
		log->clear();
	}

	switch (int(GET_EDITOR_SETTING("run/bottom_panel/action_on_play"))) {
		case ACTION_ON_PLAY_OPEN_OUTPUT:
			editor_dock_manager->open_dock(log, true);
			break;
		case ACTION_ON_PLAY_OPEN_DEBUGGER:
			editor_dock_manager->open_dock(EditorDebuggerNode::get_singleton(), true);
			break;
		default:
			break;
	}
}

void EditorNode::_project_run_stopped() {
	const int chosen_action = GET_EDITOR_SETTING("run/bottom_panel/action_on_stop");
	if (chosen_action == ACTION_ON_STOP_CLOSE_BUTTOM_PANEL) {
		bottom_panel->hide_bottom_panel();
	}
}

void EditorNode::notify_all_debug_sessions_exited() {
	project_run_bar->stop_playing();
}

bool EditorNode::_find_scene_in_use(Entity *in_node_arg, const String &in_path) const {
	if (in_node_arg->get_scene_file_path() == in_path) {
		return true;
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (_find_scene_in_use(in_node_arg->get_child(i), in_path)) {
			return true;
		}
	}

	return false;
}

bool EditorNode::is_scene_in_use(const String &in_path) {
	Entity *es = get_edited_scene();
	if (es) {
		return _find_scene_in_use(es, in_path);
	}
	return false;
}

ProcessID EditorNode::has_child_process(ProcessID in_pid) const {
	return project_run_bar->has_child_process(in_pid);
}

void EditorNode::stop_child_process(ProcessID in_pid) {
	project_run_bar->stop_child_process(in_pid);
}

void EditorNode::_enable_pending_addons() {
	for (const auto &addon : pending_addons) {
		set_addon_plugin_enabled(addon, true);
	}
	pending_addons.clear();
}

void EditorNode::_file_dialog_register(FileDialog *in_dialog) {
	singleton->file_dialogs.insert(in_dialog);
}

void EditorNode::_file_dialog_unregister(FileDialog *in_dialog) {
	singleton->file_dialogs.erase(in_dialog);
}

Vector<EditorNodeInitCallback> EditorNode::_init_callbacks;

void EditorNode::_begin_first_scan() {
	if (!waiting_for_first_scan) {
		return;
	}
	requested_first_scan = true;
}

Error EditorNode::export_preset(const String &in_preset, const String &in_path, bool in_debug, bool in_pack_only, bool in_android_build_template, bool in_patch_arg, const Vector<String> &in_patches) {
	export_defer.preset = in_preset;
	export_defer.path = in_path;
	export_defer.debug = in_debug;
	export_defer.pack_only = in_pack_only;
	export_defer.android_build_template = in_android_build_template;
	export_defer.patch = in_patch_arg;
	export_defer.patches = in_patches;
	cmdline_mode = true;
	return OK;
}

bool EditorNode::is_project_exporting() const {
	return project_export && project_export->is_exporting();
}

void EditorNode::show_save_accept(const String &in_text, const String &in_ok_text) {
	current_menu_option = -1;
	if (!save_accept) {
		return;
	}
	_close_save_scene_progress();
	save_accept->set_ok_button_text(in_ok_text);
	save_accept->set_text(in_text);
	save_accept->reset_size();
	EditorInterface::get_singleton()->popup_dialog_centered_clamped(save_accept, Size2i(), 0.0);
}

void EditorNode::show_warning(const String &in_text, const String &in_title) {
	if (warning) {
		_close_save_scene_progress();
		warning->set_text(in_text);
		warning->set_title(in_title);
		warning->reset_size();
		EditorInterface::get_singleton()->popup_dialog_centered_clamped(warning, Size2i(), 0.0);
	} else {
		PRINT_WARNING(in_title + " " + in_text);
	}
}

void EditorNode::_copy_warning(const String &in_str) {
	DisplaySystem::get_singleton()->clipboard_set(warning->get_text());
}

void EditorNode::undo() {
	_menu_option_confirm(SCENE_UNDO, true);
}

void EditorNode::redo() {
	_menu_option_confirm(SCENE_REDO, true);
}

void EditorNode::run_editor_script(const Ref<Script> &in_script) {
	Error err = in_script->reload(true); // Always hard reload the script before running.
	if (err != OK || !in_script->is_script_valid()) {
		EditorToaster::get_singleton()->popup_str(TTR("Cannot run the script because it contains errors, check the output log."), EditorToaster::SEVERITY_WARNING);
		return;
	}

	// Perform additional checks on the script to evaluate if it's runnable.

	bool is_runnable = true;
	if (!ClassRegistry::is_parent_class(in_script->get_instance_base_type(), "EditorScript")) {
		is_runnable = false;

		EditorToaster::get_singleton()->popup_str(TTR("Cannot run the script because it doesn't extend EditorScript."), EditorToaster::SEVERITY_WARNING);
	}
	if (!in_script->is_tool()) {
		is_runnable = false;

		EditorToaster::get_singleton()->popup_str(TTR("Cannot run the script because it's not a tool script."), EditorToaster::SEVERITY_WARNING);
	}
	if (!is_runnable) {
		return;
	}

	Ref<EditorScript> es = heap_new(EditorScript);
	es->set_script(in_script);
	es->run();
}

void EditorNode::_immediate_dialog_confirmed() {
	immediate_dialog_confirmed = true;
}
bool EditorNode::immediate_confirmation_dialog(const String &in_text, const String &in_ok_text, const String &in_cancel_text, uint32_t in_wrap_width) {
	ConfirmationDialog *cd = heap_new(ConfirmationDialog);
	cd->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	cd->set_text(in_text);
	cd->set_ok_button_text(in_ok_text);
	cd->set_cancel_button_text(in_cancel_text);
	if (in_wrap_width > 0) {
		cd->set_autowrap(true);
		cd->get_label()->set_custom_minimum_size(Size2(in_wrap_width, 0) * EDSCALE);
	}

	cd->connect(SCENE_NAME(confirmed), member_callable(singleton, &EditorNode::_immediate_dialog_confirmed));
	singleton->gui_base->add_child(cd);

	cd->popup_centered();

	while (true) {
		DisplaySystem::get_singleton()->process_events();
		Main::iteration();
		if (singleton->immediate_dialog_confirmed || !cd->is_visible()) {
			break;
		}
	}

	heap_delete(cd);
	return singleton->immediate_dialog_confirmed;
}

bool EditorNode::is_cmdline_mode() {
	RETURN_VALUE_IF_NULL(singleton, false);
	return singleton->cmdline_mode;
}

void EditorNode::cleanup() {
	_init_callbacks.clear();
}

void EditorNode::_toggle_distraction_free_mode() {
	// With one shared mode, the button already holds the new state.
	if (!GET_EDITOR_SETTING("interface/editor/behavior/separate_distraction_mode")) {
		set_distraction_free_mode(distraction_free->is_pressed());
		return;
	}
	const bool on_script_screen = editor_main_screen->get_current_tab_control() == ScriptEditor::get_singleton();
	bool &mode_of_screen = on_script_screen ? script_distraction_free : scene_distraction_free;
	mode_of_screen = !mode_of_screen;
	set_distraction_free_mode(mode_of_screen);
}

void EditorNode::update_distraction_free_mode() {
	if (!GET_EDITOR_SETTING("interface/editor/behavior/separate_distraction_mode")) {
		return;
	}
	const bool on_script_screen = editor_main_screen->get_current_tab_control() == ScriptEditor::get_singleton();
	set_distraction_free_mode(on_script_screen ? script_distraction_free : scene_distraction_free);
}

void EditorNode::set_distraction_free_mode(bool in_enter) {
	distraction_free->set_pressed(in_enter);

	if (in_enter) {
		if (editor_dock_manager->are_docks_visible()) {
			editor_dock_manager->set_docks_visible(false);
		}
	} else {
		editor_dock_manager->set_docks_visible(true);
	}

	emit_signal(CACHED_NAME("distraction_free_mode_changed"), in_enter);
}

bool EditorNode::is_distraction_free_mode_enabled() const {
	return distraction_free->is_pressed();
}

void EditorNode::update_distraction_free_button_theme() {
	if (distraction_free->get_meta("_scene_tabs_owned", true)) {
		distraction_free->set_theme_type_variation("FlatMenuButton");
		distraction_free->add_theme_style_override(SCENE_NAME(pressed), theme->get_stylebox(CoreStringName(normal), "FlatMenuButton"));
	} else {
		distraction_free->set_theme_type_variation("BottomPanelButton");
		distraction_free->remove_theme_style_override(SCENE_NAME(pressed));
	}
}

void EditorNode::set_center_split_offset(int in_offset_arg) {
	center_split->set_split_offset(in_offset_arg);
}

void EditorNode::add_tool_menu_item(const String &in_name_arg, const Callable &in_callback) {
	int idx = tool_menu->get_item_count();
	tool_menu->add_item(in_name_arg, TOOLS_CUSTOM);
	tool_menu->set_item_metadata(idx, in_callback);
}

void EditorNode::add_tool_submenu_item(const String &in_name_arg, PopupMenu *in_submenu) {
	RETURN_IF_NULL(in_submenu);
	RETURN_IF(in_submenu->get_parent() != nullptr);
	tool_menu->add_submenu_entity_item(in_name_arg, in_submenu, TOOLS_CUSTOM);
}

void EditorNode::remove_tool_menu_item(const String &in_name_arg) {
	for (int i = 0; i < tool_menu->get_item_count(); i++) {
		if (tool_menu->get_item_id(i) != TOOLS_CUSTOM) {
			continue;
		}

		if (tool_menu->get_item_text(i) == in_name_arg) {
			PopupMenu *submenu = tool_menu->get_item_submenu_entity(i);
			if (submenu) {
				tool_menu->remove_child(submenu);
				heap_delete(submenu);
			}
			tool_menu->remove_item(i);
			tool_menu->reset_size();
			return;
		}
	}
}

PopupMenu *EditorNode::get_export_as_menu() {
	return export_as_menu;
}

void EditorNode::_file_access_close_error_notify(const String &in_str) {
	static_callable(&EditorNode::_file_access_close_error_notify_impl).call_deferred(in_str);
}

void EditorNode::_file_access_close_error_notify_impl(const String &in_str) {
	add_io_error(vformat(TTR("Unable to write to file '%s', file in use, locked or lacking permissions."), in_str));
}

int EditorNode::plugin_init_callback_count = 0;

void EditorNode::add_plugin_init_callback(EditorPluginInitializeCallback in_callback) {
	RETURN_IF(plugin_init_callback_count == MAX_INIT_CALLBACKS);

	plugin_init_callbacks[plugin_init_callback_count++] = in_callback;
}

EditorPluginInitializeCallback EditorNode::plugin_init_callbacks[EditorNode::MAX_INIT_CALLBACKS];

bool EditorNode::call_build() {
	if (!editor_data.call_build()) {
		PRINT_ERROR("An EditorPlugin build callback failed.");
		return false;
	}
	return true;
}

void EditorNode::call_run_scene(const String &in_scene_arg, Vector<String> &out_args_arg) {
	for (int i = 0; i < editor_data.get_editor_plugin_count(); i++) {
		EditorPlugin *plugin = editor_data.get_editor_plugin(i);
		plugin->run_scene(in_scene_arg, out_args_arg);
	}
}

void EditorNode::_inherit_imported(const String &in_action_arg) {
	open_imported->hide();
	open_scene(open_import_request, true, true);
}

void EditorNode::_open_imported() {
	open_scene(open_import_request, true, false, true);
}

void EditorNode::dim_editor(bool in_dimming) {
	dimmed = in_dimming;
	gui_base->set_modulate(in_dimming ? Color(0.5, 0.5, 0.5) : Color(1, 1, 1));
}

bool EditorNode::is_editor_dimmed() const {
	return dimmed;
}

void EditorNode::open_export_template_manager() {
	export_template_manager->popup_manager();
}

void EditorNode::add_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin) {
	resource_conversion_plugins.push_back(in_plugin);
}

void EditorNode::remove_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin) {
	resource_conversion_plugins.erase(in_plugin);
}

Vector<Ref<EditorResourceConversionPlugin>> EditorNode::find_resource_conversion_plugin_for_resource(const Ref<Resource> &in_for_resource) {
	if (in_for_resource.is_null()) {
		return Vector<Ref<EditorResourceConversionPlugin>>();
	}

	Vector<Ref<EditorResourceConversionPlugin>> ret;
	for (Ref<EditorResourceConversionPlugin> resource_conversion_plugin : resource_conversion_plugins) {
		if (resource_conversion_plugin.is_valid() && resource_conversion_plugin->handles(in_for_resource)) {
			ret.push_back(resource_conversion_plugin);
		}
	}

	return ret;
}

Vector<Ref<EditorResourceConversionPlugin>> EditorNode::find_resource_conversion_plugin_for_type_name(const String &in_type_arg) {
	Vector<Ref<EditorResourceConversionPlugin>> ret;

	if (ClassRegistry::class_exists(in_type_arg) && ClassRegistry::can_instantiate(in_type_arg)) {
		Ref<Resource> temp = Object::cast_to<Resource>(ClassRegistry::instantiate(in_type_arg));
		if (temp.is_valid()) {
			for (Ref<EditorResourceConversionPlugin> resource_conversion_plugin : resource_conversion_plugins) {
				if (resource_conversion_plugin.is_valid() && resource_conversion_plugin->handles(temp)) {
					ret.push_back(resource_conversion_plugin);
				}
			}
		}
	}

	return ret;
}

void EditorNode::_resource_saved(Ref<Resource> in_resource, const String &in_path) {
	if (singleton->saving_resources_in_path.has(in_resource)) {
		// This is going to be handled by save_resource_in_path when the time is right.
		return;
	}

	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->update_file(in_path);
	}

	singleton->editor_folding.save_resource_folding(in_resource, in_path);
}

void EditorNode::_resource_loaded(Ref<Resource> in_resource, const String &in_path) {
	singleton->editor_folding.load_resource_folding(in_resource, in_path);
}

void EditorNode::register_members() {
	ClassRegistry::bind_method(D_METHOD("push_item", "object", "property", "inspector_only"), &EditorNode::push_item, DEFVAL(""), DEFVAL(false));

	ClassRegistry::bind_method("set_edited_scene", &EditorNode::set_edited_scene);

	ClassRegistry::bind_method("stop_child_process", &EditorNode::stop_child_process);

	ClassRegistry::bind_method(D_METHOD("update_node_reference", "value", "node", "remove"), &EditorNode::update_node_reference, DEFVAL(false));

	ADD_SIGNAL(MethodInfo("request_help_search"));
	ADD_SIGNAL(MethodInfo("script_add_function_request", PropertyInfo(Variant::OBJECT, "obj"), PropertyInfo(Variant::STRING, "function"), PropertyInfo(Variant::PACKED_STRING_ARRAY, "args")));
	ADD_SIGNAL(MethodInfo("resource_saved", PropertyInfo(Variant::OBJECT, "obj")));
	ADD_SIGNAL(MethodInfo("scene_saved", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("scene_changed"));
	ADD_SIGNAL(MethodInfo("scene_closed", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("preview_locale_changed"));
	ADD_SIGNAL(MethodInfo("resource_counter_changed"));
	ADD_SIGNAL(MethodInfo("distraction_free_mode_changed", PropertyInfo(Variant::BOOL, "enabled")));
}

void EditorNode::_print_handler(void *in_this, const String &in_string_arg, bool in_error_arg, bool in_rich) {
	if (!Thread::is_main_thread()) {
		static_callable(&EditorNode::_print_handler_impl).call_deferred(in_string_arg, in_error_arg, in_rich);
	} else {
		_print_handler_impl(in_string_arg, in_error_arg, in_rich);
	}
}

void EditorNode::_print_handler_impl(const String &in_string_arg, bool in_error_arg, bool in_rich) {
	if (!singleton) {
		return;
	}
	if (in_error_arg) {
		singleton->log->add_message(in_string_arg, EditorLog::MSG_TYPE_ERROR);
	} else if (in_rich) {
		singleton->log->add_message(in_string_arg, EditorLog::MSG_TYPE_STD_RICH);
	} else {
		singleton->log->add_message(in_string_arg, EditorLog::MSG_TYPE_STD);
	}
}

void EditorNode::set_unfocused_low_processor_usage_mode_enabled(bool in_enabled) {
	unfocused_low_processor_usage_mode_enabled = in_enabled;
}

void EditorNode::_add_to_main_menu(const String &in_name_arg, PopupMenu *in_menu) {
	in_menu->set_name(in_name_arg);
	main_menu_items.push_back(in_menu);
}

void EditorNode::_bottom_panel_resized() {
	bottom_panel->set_bottom_panel_offset(center_split->get_split_offset());
}

#ifdef ANDROID_ENABLED
void EditorNode::_touch_actions_panel_mode_changed() {
	int panel_mode = GET_EDITOR_SETTING("interface/touchscreen/touch_actions_panel");
	switch (panel_mode) {
		case 1: // Embedded
			if (touch_actions_panel != nullptr) {
				touch_actions_panel->queue_destroy();
			}
			touch_actions_panel = heap_new(TouchActionsPanel(false));
			main_box->call_deferred("add_child", touch_actions_panel);
			break;
		case 2: // Floating
			if (touch_actions_panel != nullptr) {
				touch_actions_panel->queue_destroy();
			}
			touch_actions_panel = heap_new(TouchActionsPanel(true));
			call_deferred("add_child", touch_actions_panel);
			break;
		case 0: // Disabled
			if (touch_actions_panel != nullptr) {
				touch_actions_panel->queue_destroy();
				touch_actions_panel = nullptr;
			}
			break;
	}
}

void EditorNode::_screen_orientation_changed(int in_new_orientation) {
	portrait_mode = in_new_orientation == DisplaySystemEnums::SENSOR_ORIENTATION_PORTRAIT;
	vk_spacer->set_custom_minimum_size(Size2()); // Reset size.
}
#endif

void EditorNode::open_setting_override(const String &in_property) {
	editor_settings_dialog->hide();
	project_settings_editor->popup_for_override(in_property);
}

void EditorNode::notify_settings_overrides_changed() {
	settings_overrides_changed = true;
}

// These settings are written into new projects and into empty `project.orblit` files, which covers
// projects that are made with `touch project.orblit`. Existing projects keep their values.
HashMap<String, Variant> EditorNode::get_initial_settings() {
	HashMap<String, Variant> initial;
	initial["rendering/lights_and_shadows/multi_bounce_occlusion/enabled"] = true;
	initial["rendering/rendering_device/driver.windows"] = "d3d12";
	initial["display/window/stretch/mode"] = "canvas_items";
	initial["display/window/stretch/aspect"] = "expand";
	initial["gui/common/auto_focus_strategy"] = Control::AutoFocusStrategy::STRATEGY_BALLOON;
	initial["input_devices/joypads/ignore_joypad_on_unfocused_application"] = true;
	return initial;
}

EditorNode::EditorNode() {
	ASSERT_IN_DEV_BUILD(!singleton);
	singleton = this;

	EditorNodeBuilder(*this).build();
}

EditorNode::~EditorNode() {
	EditorInspector::cleanup_plugins();
	EditorTranslationParser::get_singleton()->clean_parsers();
	ResourceImporterScene::clean_up_importer_plugins();
	EditorContextMenuPluginManager::cleanup();

	remove_print_handler(&print_handler);
	EditorHelp::cleanup_doc();
	heap_delete(editor_selection);
	heap_delete(editor_plugins_over);
	heap_delete(editor_plugins_force_over);
	heap_delete(editor_plugins_force_input_forwarding);
	heap_delete(progress_hb);
	heap_delete(project_upgrade_tool);
	heap_delete(ai_host);
	heap_delete(editor_dock_manager);

	EditorSettings::destroy();
	EditorThemeManager::finalize();

	NativeExtensionEditorPlugins::editor_node_add_plugin = nullptr;
	NativeExtensionEditorPlugins::editor_node_remove_plugin = nullptr;

	FileDialog::register_func = nullptr;
	FileDialog::unregister_func = nullptr;

	file_dialogs.clear();

	singleton = nullptr;
}
