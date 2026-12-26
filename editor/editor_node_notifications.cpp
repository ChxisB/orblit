/**************************************************************************/
/*  editor_node_notifications.cpp                                         */

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_system.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/resource_importer_streamed_texture.h"
#include "editor/import/resource_importer_texture.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/progress_dialog.h" // IWYU pragma: keep. It is listed as an `Entity`.
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/menu_button.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

namespace {

constexpr int SPINNER_FRAME_COUNT = 8;
constexpr uint64_t SPINNER_FRAME_MSEC = 1000 / SPINNER_FRAME_COUNT;

HashSet<String> split_extension_setting(const char *in_setting) {
	HashSet<String> extensions;
	for (const String &extension : String(GET_EDITOR_SETTING(in_setting)).split(",", false)) {
		extensions.insert(extension);
	}
	return extensions;
}

// An unset editor choice (-1) falls back to the project driver, and an empty name to the first driver.
void apply_tablet_driver_setting() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	const int chosen_index = GET_EDITOR_SETTING("interface/editor/input/tablet_driver");
	String driver = chosen_index != -1 ? display->tablet_get_driver_name(chosen_index) : String(GET_PROJECT_SETTING("input_devices/pen_tablet/driver"));
	if (driver.is_empty()) {
		driver = display->tablet_get_driver_name(0);
	}
	display->tablet_set_current_driver(driver);
	print_verbose("Using \"" + display->tablet_get_current_driver() + "\" pen tablet driver...");
}

void apply_file_dialog_defaults() {
	FileDialog::set_default_show_hidden_files(GET_EDITOR_SETTING("filesystem/file_dialog/show_hidden_files"));
	FileDialog::set_default_display_mode(GET_EDITOR_SETTING("filesystem/file_dialog/display_mode"));
}

} //namespace

void EditorNode::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED:
			_on_translation_changed();
			break;
		case NOTIFICATION_POSTINITIALIZE:
			EditorHelp::generate_doc();
			break;
		case NOTIFICATION_FRAME:
			_on_frame();
			break;
		case NOTIFICATION_ENTER_STAGE:
			_on_enter_stage();
			break;
		case NOTIFICATION_EXIT_STAGE:
			_on_exit_stage();
			break;
		case NOTIFICATION_START:
			_on_start();
			break;
		case NOTIFICATION_APPLICATION_FOCUS_IN:
			_on_focus_in();
			break;
		case NOTIFICATION_APPLICATION_FOCUS_OUT:
			_on_focus_out();
			break;
		case NOTIFICATION_WM_ABOUT:
			show_about();
			break;
		case NOTIFICATION_WM_CLOSE_REQUEST:
			_menu_option_confirm(SCENE_QUIT, false);
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			_on_editor_settings_changed();
			break;
	}
}

void EditorNode::_on_translation_changed() {
	_update_title();
	member_callable(this, &EditorNode::_titlebar_resized).call_deferred();

	const String project_method = String(GET_PROJECT_SETTING("rendering/renderer/rendering_method")).to_lower();
	const String running_method = OS::get_singleton()->get_current_rendering_method().to_lower();
	if (project_method == running_method) {
		for (int i = 0; i < renderer->get_item_count(); i++) {
			renderer->set_item_text(i, _to_rendering_method_display_name(renderer->get_item_metadata(i)));
		}
	} else {
		// TRANSLATORS: The placeholder is the rendering method that has overridden the default one.
		renderer->set_item_text(0, vformat(TTR("%s (Overridden)"), _to_rendering_method_display_name(running_method)));
	}

	EditorHelpBit::clear_cache();
}

void EditorNode::_advance_update_spinner() {
	if (!update_spinner->is_visible()) {
		return;
	}

	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	const uint64_t tick = OS::get_singleton()->get_ticks_msec();
	if (frame == update_spinner_step_frame || tick - update_spinner_step_msec <= SPINNER_FRAME_MSEC) {
		return;
	}

	update_spinner_step = (update_spinner_step + 1) % SPINNER_FRAME_COUNT;
	update_spinner_step_msec = tick;
	update_spinner_step_frame = frame + 1;
	update_spinner->set_button_icon(theme->get_icon("Progress" + itos(update_spinner_step + 1), EditorStringName(EditorIcons)));
}

void EditorNode::_on_frame() {
	if (editor_data.is_scene_changed(-1)) {
		scene_tabs->update_scene_tabs();
	}
	_advance_update_spinner();
	editor_selection->update();

	ResourceImporterTexture::get_singleton()->update_imports();
	ResourceImporterStreamedTexture::get_singleton()->update_imports();

	if (requested_first_scan) {
		requested_first_scan = false;
		OS::get_singleton()->benchmark_begin_measure("Editor", "First Scan");
		EditorFileSystem *file_system = EditorFileSystem::get_singleton();
		file_system->connect("filesystem_changed", member_callable(this, &EditorNode::_execute_upgrades), CONNECT_ONE_SHOT);
		file_system->scan();
	}

	if (settings_overrides_changed) {
		EditorSettings::get_singleton()->notify_changes();
		EditorSettings::get_singleton()->emit_signal(CACHED_NAME("settings_changed"));
		settings_overrides_changed = false;
	}

#ifdef ANDROID_ENABLED
	const int keyboard_height = portrait_mode ? DisplaySystem::get_singleton()->virtual_keyboard_get_height() : last_vk_height;
	if (keyboard_height != last_vk_height) {
		last_vk_height = keyboard_height;
		vk_spacer->set_custom_minimum_size(Size2(0, keyboard_height));
	}
#endif
}

void EditorNode::_on_enter_stage() {
	Stage *stage = get_stage();
	stage->set_disable_node_threading(true); // No node threading while running editor.
	Engine::get_singleton()->set_editor_hint(true);

	if (Window *window = get_window()) {
		// The title bar changes on macOS full screen and when the view extends into it.
		window->connect("titlebar_changed", member_callable(this, &EditorNode::_titlebar_resized));
	}

	// The constructor already created the theme.
	_update_theme(true);

	OS::get_singleton()->set_low_processor_usage_mode_sleep_usec(int(GET_EDITOR_SETTING("interface/editor/timers/low_processor_mode_sleep_usec")));
	Window *root = stage->get_root();
	root->set_as_audio_listener_3d(false);
	root->set_as_audio_listener_2d(false);
	root->set_snap_2d_transforms_to_pixel(false);
	root->set_snap_2d_vertices_to_pixel(false);
	stage->set_auto_accept_quit(false);
#ifdef ANDROID_ENABLED
	stage->set_quit_on_go_back(false);
	if (DEFINE_EDITOR_SETTING("_is_editor_fullscreen", false)) {
		DisplaySystem::get_singleton()->window_set_mode(DisplaySystemEnums::WINDOW_MODE_FULLSCREEN);
	}
	DisplaySystem::get_singleton()->connect("orientation_changed", member_callable(this, &EditorNode::_screen_orientation_changed));
#endif
	root->connect("files_dropped", member_callable(this, &EditorNode::_dropped_files));

	command_palette->register_shortcuts_as_command();
	_begin_first_scan();

	DisplaySystem *display = DisplaySystem::get_singleton();
	last_dark_mode_state = display->is_dark_mode();
	last_system_accent_color = display->get_accent_color();
	last_system_base_color = display->get_base_color();
	display->set_system_theme_change_callback(member_callable(this, &EditorNode::_check_system_theme_changed));

	get_viewport()->connect("size_changed", member_callable(this, &EditorNode::_viewport_resized));
	// Scenes load only after the first scan and the reimport are done.
}

void EditorNode::_on_exit_stage() {
	singleton->active_plugins.clear();

	for (Entity *dialog : std::initializer_list<Entity *>{ progress_dialog, load_error_dialog, execute_output_dialog, warning, save_accept }) {
		if (dialog) {
			dialog->queue_destroy();
		}
	}
	EditorHelp::save_script_doc_cache();
	editor_data.save_editor_external_data();
	EditorSettings::get_singleton()->save_project_metadata();
	FileAccess::set_file_close_fail_notify_callback(nullptr);
	log->deinit(); // No more messages after this point.
	editor_data.clear_edited_scenes();
	get_viewport()->disconnect("size_changed", member_callable(this, &EditorNode::_viewport_resized));
}

void EditorNode::_record_default_bottom_docks() {
	// The bottom docks register themselves one by one, so their default order is only known at this point.
	PackedStringArray keys;
	keys.reserve_exact(bottom_panel->get_tab_count());
	for (int i = 0; i < bottom_panel->get_tab_count(); i++) {
		keys.append(Object::cast_to<EditorDock>(bottom_panel->get_tab_control(i))->get_effective_layout_key());
	}
	default_layout->set_value("docks", "dock_9", String(",").join(keys));
}

// A project created by `touch project.orblit` has an empty file, and saving gives it the default settings.
void EditorNode::_save_project_after_open() {
	if (cmdline_mode) {
		return;
	}

	ProjectSettings *project = ProjectSettings::get_singleton();
	const String settings_path = project->get_resource_path().path_join("project.orblit");
	// A file under 10 bytes counts as empty, and reading its size is cheaper than parsing it.
	if (FileAccess::get_size(settings_path) < 10) {
		for (const KeyValue<String, Variant> &setting : get_initial_settings()) {
			project->set_setting(setting.key, setting.value);
		}
	}
	project->save();
}

void EditorNode::_on_start() {
	_record_default_bottom_docks();
	// A tab styled before its dock entered the stage holds a placeholder icon.
	editor_dock_manager->update_tab_styles();

	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->viewport_set_disable_planar(get_scene_root()->get_viewport_rid(), true);
	rendering->viewport_set_environment_mode(get_viewport()->get_viewport_rid(), RenderingSystemEnums::VIEWPORT_ENVIRONMENT_DISABLED);
	DisplaySystem::get_singleton()->screen_set_keep_on(GET_EDITOR_SETTING("interface/editor/display/keep_screen_on"));

	feature_profile_manager->notify_changed();
	_save_project_after_open();
	_titlebar_resized();

	EditorSettings *settings = EditorSettings::get_singleton();
	const int preview_mode = settings->get_project_metadata("2d_editor", "theme_preview", CanvasItemEditor::THEME_PREVIEW_PROJECT);
	update_preview_themes(preview_mode);

	const String preview_locale = settings->get_project_metadata("editor_metadata", "preview_locale", String());
	if (!preview_locale.is_empty() && TranslationSystem::get_singleton()->has_translation_for_locale(preview_locale, true)) {
		set_preview_locale(preview_locale, false);
	}

	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		EditorToaster::get_singleton()->popup_str(TTR("Recovery Mode is enabled. Editor functionality has been restricted."), EditorToaster::SEVERITY_WARNING);
	}
	// Scenes load only after the first scan and the reimport are done.
}

void EditorNode::_on_focus_in() {
	OS::get_singleton()->set_low_processor_usage_mode_sleep_usec(int(GET_EDITOR_SETTING("interface/editor/timers/low_processor_mode_sleep_usec")));

	if (_is_project_data_missing()) {
		project_data_missing->popup_centered();
	} else {
		EditorFileSystem::get_singleton()->scan_changes();
	}
	_scan_external_changes();

	member_callable(NativeExtensionManager::get_singleton(), &NativeExtensionManager::reload_extensions).call_deferred();
}

void EditorNode::_on_focus_out() {
	// Saving comes before the frame cap, so the cap does not slow the save.
	if (GET_EDITOR_SETTING("interface/editor/behavior/save_on_focus_loss")) {
		_save_scene_silently();
	}
	if (unfocused_low_processor_usage_mode_enabled) {
		OS::get_singleton()->set_low_processor_usage_mode_sleep_usec(int(GET_EDITOR_SETTING("interface/editor/timers/unfocused_low_processor_mode_sleep_usec")));
	}
}

void EditorNode::_refresh_file_extension_sets() {
	const HashSet<String> text_files = split_extension_setting("docks/filesystem/textfile_extensions");
	const HashSet<String> other_files = split_extension_setting("docks/filesystem/other_file_extensions");
	if (text_files == textfile_extensions && other_files == other_file_extensions) {
		return;
	}

	textfile_extensions = text_files;
	other_file_extensions = other_files;
	EditorFileSystem::get_singleton()->scan();
}

void EditorNode::_on_editor_settings_changed() {
	EditorSettings *settings = EditorSettings::get_singleton();
	const auto changed = [settings](const char *in_group) { return settings->check_changed_settings_in_group(in_group); };

	if (changed("filesystem/file_dialog")) {
		apply_file_dialog_defaults();
	}
	if (changed("interface/editor/input/tablet_driver")) {
		apply_tablet_driver_setting();
	}

	if (GET_EDITOR_SETTING("interface/editor/behavior/import_resources_when_unfocused")) {
		scan_changes_timer->start();
	} else {
		scan_changes_timer->stop();
	}

	follow_system_theme = GET_EDITOR_SETTING("interface/theme/follow_system_theme");
	use_system_accent_color = GET_EDITOR_SETTING("interface/theme/use_system_accent_color");
	if (EditorThemeManager::is_generated_theme_outdated()) {
		class_icon_cache.clear();
		_update_theme();
		_build_icon_type_cache();
		recent_scenes->reset_size();
	}

	if (changed("interface/editor/timers/dragging_")) {
		const float wait_msec = float(GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds")) * 1000;
		theme->set_constant("dragging_unfold_wait_msec", "Tree", wait_msec);
		theme->set_constant("hover_switch_wait_msec", "TabBar", wait_msec);
	}
	if (changed("interface/editor/docks")) {
		editor_dock_manager->update_tab_styles();
	}
	if (changed("interface/scene_tabs")) {
		scene_tabs->update_scene_tabs();
	}
	if (changed("docks/filesystem")) {
		_refresh_file_extension_sets();
	}
	if (changed("interface/editor/appearance")) {
		_update_update_spinner();
		_update_main_menu_type();
		renderer->set_visible(GET_EDITOR_SETTING("interface/editor/appearance/show_renderer_selector"));
	}
	if (changed("interface/editor/display")) {
		_update_vsync_mode();
		DisplaySystem::get_singleton()->screen_set_keep_on(GET_EDITOR_SETTING("interface/editor/display/keep_screen_on"));
	}
#ifdef ANDROID_ENABLED
	if (changed("interface/touchscreen/touch_actions_panel")) {
		_touch_actions_panel_mode_changed();
	}
#endif
}
