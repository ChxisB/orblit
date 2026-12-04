/**************************************************************************/
/*  game_view_plugin.cpp                                                  */

#include "game_view_plugin.h"

#include "core/config/project_settings.h"
#include "core/debugger/debugger_marshalls.h"
#include "core/object/callable_mp.h"
#include "core/os/process_id.h"
#include "core/string/translation_system.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_interface.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/run/editor_run_bar.h"
#include "editor/run/embedded_process.h"
#include "editor/run/run_instances_dialog.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_bottom_panel.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/window_wrapper.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/stage/stage.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/separator.h"
#include "systems/display/display_system.h"

void GameViewDebugger::_session_started(Ref<EditorDebuggerSession> in_session_arg) {
	bool is_native = EditorRunBar::get_singleton()->is_running_natively();

	Dictionary settings;
	settings["debugger/max_node_selection"] = GET_EDITOR_SETTING("debugger/max_node_selection");
	settings["editors/planar/selection_rectangle_color"] = GET_EDITOR_SETTING("editors/planar/selection_rectangle_color");
	settings["editors/planar/locked_selection_rectangle_color"] = GET_EDITOR_SETTING("editors/planar/locked_selection_rectangle_color");
	settings["editors/panning/planar_editor_panning_scheme"] = GET_EDITOR_SETTING("editors/panning/planar_editor_panning_scheme");
	settings["editors/panning/simple_panning"] = GET_EDITOR_SETTING("editors/panning/simple_panning");
	settings["editors/panning/warped_mouse_panning"] = GET_EDITOR_SETTING("editors/panning/warped_mouse_panning");
	settings["editors/panning/planar_editor_pan_speed"] = GET_EDITOR_SETTING("editors/panning/planar_editor_pan_speed");
	settings["editors/polygon_editor/point_grab_radius"] = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	settings["canvas_item_editor/pan_view"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/pan_view"));
	settings["canvas_item_editor/cancel_transform"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/cancel_transform"));
	settings["box_selection_fill_color"] = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor));
	settings["box_selection_stroke_color"] = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor));
	if (!is_native) {
		settings["accent_color"] = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
		settings["axis_x_color"] = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
		settings["axis_y_color"] = EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
	}

#ifndef SPATIAL_DISABLED
	settings["editors/spatial/default_fov"] = GET_EDITOR_SETTING("editors/spatial/default_fov");
	settings["editors/spatial/default_z_near"] = GET_EDITOR_SETTING("editors/spatial/default_z_near");
	settings["editors/spatial/default_z_far"] = GET_EDITOR_SETTING("editors/spatial/default_z_far");
	settings["editors/spatial/navigation/invert_x_axis"] = GET_EDITOR_SETTING("editors/spatial/navigation/invert_x_axis");
	settings["editors/spatial/navigation/invert_y_axis"] = GET_EDITOR_SETTING("editors/spatial/navigation/invert_y_axis");
	settings["editors/spatial/navigation/warped_mouse_panning"] = GET_EDITOR_SETTING("editors/spatial/navigation/warped_mouse_panning");
	settings["editors/spatial/navigation/pan_mouse_button"] = GET_EDITOR_SETTING("editors/spatial/navigation/pan_mouse_button");
	settings["editors/spatial/freelook/freelook_activation_modifier"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_activation_modifier");
	settings["editors/spatial/freelook/freelook_navigation_scheme"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_navigation_scheme");
	settings["editors/spatial/freelook/freelook_base_speed"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_base_speed");
	settings["editors/spatial/freelook/freelook_sensitivity"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_sensitivity");
	settings["editors/spatial/freelook/freelook_inertia"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_inertia");
	settings["editors/spatial/freelook/freelook_speed_zoom_link"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_speed_zoom_link");
	settings["editors/spatial/freelook/freelook_invert_y_axis"] = GET_EDITOR_SETTING("editors/spatial/freelook/freelook_invert_y_axis");
	settings["editors/spatial/navigation/orbit_mouse_button"] = GET_EDITOR_SETTING("editors/spatial/navigation/orbit_mouse_button");
	settings["editors/spatial/navigation_feel/orbit_sensitivity"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/orbit_sensitivity");
	settings["editors/spatial/navigation_feel/orbit_inertia"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/orbit_inertia");
	settings["editors/spatial/navigation/zoom_style"] = GET_EDITOR_SETTING("editors/spatial/navigation/zoom_style");
	settings["editors/spatial/navigation_feel/zoom_inertia"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/zoom_inertia");
	settings["editors/spatial/navigation/zoom_mouse_button"] = GET_EDITOR_SETTING("editors/spatial/navigation/zoom_mouse_button");
	settings["editors/spatial/navigation_feel/translation_sensitivity"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/translation_sensitivity");
	settings["editors/spatial/navigation_feel/translation_inertia"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/translation_inertia");
	settings["editors/spatial/navigation_feel/angle_snap_threshold"] = GET_EDITOR_SETTING("editors/spatial/navigation_feel/angle_snap_threshold");
	settings["editors/spatial/navigation/emulate_3_button_mouse"] = GET_EDITOR_SETTING("editors/spatial/navigation/emulate_3_button_mouse");
	settings["editors/spatial/navigation/emulate_numpad"] = GET_EDITOR_SETTING("editors/spatial/navigation/emulate_numpad");
	settings["editors/spatial/selection_box_color"] = GET_EDITOR_SETTING("editors/spatial/selection_box_color");
	settings["spatial_editor/decrease_fov"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/decrease_fov"));
	settings["spatial_editor/increase_fov"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/increase_fov"));
	settings["spatial_editor/reset_fov"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/reset_fov"));
	settings["spatial_editor/viewport_pan_modifier_1"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_pan_modifier_1"));
	settings["spatial_editor/viewport_pan_modifier_2"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_pan_modifier_2"));
	settings["spatial_editor/viewport_orbit_modifier_1"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_orbit_modifier_1"));
	settings["spatial_editor/viewport_orbit_modifier_2"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_orbit_modifier_2"));
	settings["spatial_editor/viewport_orbit_snap_modifier_1"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_orbit_snap_modifier_1"));
	settings["spatial_editor/viewport_orbit_snap_modifier_2"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_orbit_snap_modifier_2"));
	settings["spatial_editor/viewport_zoom_modifier_1"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_zoom_modifier_1"));
	settings["spatial_editor/viewport_zoom_modifier_2"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/viewport_zoom_modifier_2"));
	settings["spatial_editor/freelook_forward"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_forward"));
	settings["spatial_editor/freelook_backwards"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_backwards"));
	settings["spatial_editor/freelook_left"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_left"));
	settings["spatial_editor/freelook_right"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_right"));
	settings["spatial_editor/freelook_up"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_up"));
	settings["spatial_editor/freelook_down"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_down"));
	settings["spatial_editor/freelook_toggle"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_toggle"));
	settings["spatial_editor/freelook_speed_modifier"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_speed_modifier"));
	settings["spatial_editor/freelook_slow_modifier"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("spatial_editor/freelook_slow_modifier"));
#endif // SPATIAL_DISABLED

	in_session_arg->send_message("scene:runtime_node_select_setup", { settings });
	in_session_arg->send_message("scene:runtime_node_select_set_node_type", { node_type });
	in_session_arg->send_message("scene:runtime_node_select_set_selection_visible", { selection_visible });
	in_session_arg->send_message("scene:runtime_node_select_set_ci_tool", { ci_tool, false });
	if (!is_native) {
		in_session_arg->send_message("scene:runtime_node_select_set_ci_local_space", { ci_local_space });
	}
	in_session_arg->send_message("scene:runtime_node_select_set_n3d_tool", { n3d_tool });
	in_session_arg->send_message("scene:runtime_node_select_set_avoid_locked", { selection_avoid_locked });
	in_session_arg->send_message("scene:runtime_node_select_set_prefer_group", { selection_prefer_group });
	in_session_arg->send_message("scene:debug_mute_audio", { mute_audio });

	Dictionary shortcut_settings;
	shortcut_settings["editor/suspend_resume_embedded_project"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("editor/suspend_resume_embedded_project"));
	shortcut_settings["editor/next_frame_embedded_project"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("editor/next_frame_embedded_project"));
	shortcut_settings["canvas_item_editor/select_mode"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/select_mode"));
	shortcut_settings["canvas_item_editor/pan_mode"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/pan_mode"));
	if (!is_native) {
		shortcut_settings["canvas_item_editor/move_mode"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/move_mode"));
		shortcut_settings["canvas_item_editor/rotate_mode"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/rotate_mode"));
		shortcut_settings["canvas_item_editor/scale_mode"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("canvas_item_editor/scale_mode"));
		shortcut_settings["ui_undo"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("ui_undo"));
		shortcut_settings["ui_redo"] = DebuggerMarshalls::serialize_key_shortcut(ED_GET_SHORTCUT("ui_redo"));
	}

	in_session_arg->send_message("scene:setup_embedded_shortcuts", { shortcut_settings });

	in_session_arg->send_message("scene:setup_game_view", Array());

	emit_signal(CACHED_NAME("session_started"));
}

void GameViewDebugger::_session_stopped() {
	if (!is_feature_enabled && !was_feature_disabled_mid_play) {
		return;
	}

	was_feature_disabled_mid_play = false;

	emit_signal(CACHED_NAME("session_stopped"));
}

void GameViewDebugger::window_request_size() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:window_request_size", Array());
		}
	}
}

void GameViewDebugger::hdr_output_request_state() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:hdr_output_request_state", Array());
		}
	}
}

void GameViewDebugger::set_suspend(bool in_enabled) {
	Array message;
	message.append(in_enabled);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:suspend_changed", message);
		}
	}
}

void GameViewDebugger::next_frame() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:next_frame", Array());
		}
	}
}

void GameViewDebugger::set_time_scale(double in_scale) {
	Array message;
	message.append(in_scale);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:speed_changed", message);
		}
	}
}

void GameViewDebugger::reset_time_scale() {
	Array message;
	message.append(1.0);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:speed_changed", message);
		}
	}
}

void GameViewDebugger::set_node_type(int in_type_arg) {
	node_type = in_type_arg;

	Array message;
	message.append(in_type_arg);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_node_type", message);
		}
	}
}

void GameViewDebugger::set_selection_visible(bool in_visible) {
	selection_visible = in_visible;

	Array message;
	message.append(in_visible);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_selection_visible", message);
		}
	}
}

void GameViewDebugger::set_selection_avoid_locked(bool in_enabled) {
	selection_avoid_locked = in_enabled;

	Array message;
	message.append(in_enabled);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_avoid_locked", message);
		}
	}
}

void GameViewDebugger::set_selection_prefer_group(bool in_enabled) {
	selection_prefer_group = in_enabled;

	Array message;
	message.append(in_enabled);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_prefer_group", message);
		}
	}
}

void GameViewDebugger::set_ci_tool(int in_tool) {
	ci_tool = in_tool;

	Array message;
	message.append(in_tool);
	message.append(Input::get_singleton()->is_key_pressed(Key::SHIFT));

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_ci_tool", message);
		}
	}
}

void GameViewDebugger::set_n3d_tool(int in_tool) {
	n3d_tool = in_tool;

	Array message;
	message.append(in_tool);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_n3d_tool", message);
		}
	}
}

void GameViewDebugger::set_debug_mute_audio(bool in_enabled) {
	mute_audio = in_enabled;
	EditorDebuggerNode::get_singleton()->set_debug_mute_audio(in_enabled);
}

void GameViewDebugger::toggle_hdr_output_requested() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:hdr_output_toggle_requested");
			I->send_message("scene:hdr_output_request_state", Array());
		}
	}
}

void GameViewDebugger::set_camera_override(bool in_enabled) {
	EditorDebuggerNode::get_singleton()->set_camera_override(in_enabled ? camera_override_mode : EditorDebuggerNode::OVERRIDE_NONE);
}

void GameViewDebugger::set_camera_manipulate_mode(EditorDebuggerNode::CameraOverride in_mode) {
	camera_override_mode = in_mode;

	if (EditorDebuggerNode::get_singleton()->get_camera_override() != EditorDebuggerNode::OVERRIDE_NONE) {
		set_camera_override(true);
	}
}

void GameViewDebugger::set_ci_local_space(bool in_enabled) {
	ci_local_space = in_enabled;

	Array message;
	message.append(in_enabled);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_set_ci_local_space", message);
		}
	}
}

void GameViewDebugger::report_window_focused(bool in_focused) {
	Array message;
	message.append(in_focused);

	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:report_window_focused", message);
		}
	}
}

void GameViewDebugger::reset_camera_2d_position() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_reset_camera_2d", Array());
		}
	}
}

void GameViewDebugger::reset_camera_3d_position() {
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			I->send_message("scene:runtime_node_select_reset_camera_3d", Array());
		}
	}
}

void GameViewDebugger::setup_session(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());

	sessions.append(session);

	session->connect("started", member_callable(this, &GameViewDebugger::_session_started).bind(session));
	session->connect("stopped", member_callable(this, &GameViewDebugger::_session_stopped));
}

void GameViewDebugger::_feature_profile_changed() {
	Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	is_feature_enabled = profile.is_null() || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_GAME);
	was_feature_disabled_mid_play = !is_feature_enabled && EditorRunBar::get_singleton()->is_playing();
}

void GameViewDebugger::register_members() {
	ADD_SIGNAL(MethodInfo("session_started"));
	ADD_SIGNAL(MethodInfo("session_stopped"));
	ADD_SIGNAL(MethodInfo("setup_complete"));
	ADD_SIGNAL(MethodInfo("game_window_size_received", PropertyInfo(Variant::VECTOR2I, "size")));
	ADD_SIGNAL(MethodInfo("hdr_state_received", PropertyInfo(Variant::ARRAY, "hdr_state")));
}

bool GameViewDebugger::add_screenshot_callback(const Callable &in_callaback, const Rect2i &in_rect_arg) {
	bool found = false;
	for (Ref<EditorDebuggerSession> &I : sessions) {
		if (I->is_active()) {
			ScreenshotCB sd;
			sd.cb = in_callaback;
			sd.rect = in_rect_arg;
			screenshot_callbacks[scr_rq_id] = sd;

			Array arr;
			arr.append(scr_rq_id);
			I->send_message("scene:rq_screenshot", arr);
			scr_rq_id++;
			found = true;
		}
	}
	return found;
}

bool GameViewDebugger::_msg_get_screenshot(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 4, false, "get_screenshot: invalid number of arguments");

	int64_t id = in_args[0];
	int64_t w = in_args[1];
	int64_t h = in_args[2];
	const String &path = in_args[3];

	if (screenshot_callbacks.has(id)) {
		if (screenshot_callbacks[id].cb.is_valid()) {
			screenshot_callbacks[id].cb.call(w, h, path, screenshot_callbacks[id].rect);
		}
		screenshot_callbacks.erase(id);
	}
	return true;
}

bool GameViewDebugger::_msg_show_toaster(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 2, false, "show_toaster: invalid number of arguments");
	EditorToaster::get_singleton()->popup_str(in_args[0], in_args[1]);
	return true;
}

bool GameViewDebugger::_msg_open_scene(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "open_scene: invalid number of arguments");
	EditorNode::get_singleton()->open_scene(in_args[0]);
	return true;
}

bool GameViewDebugger::capture(const String &in_message, const Array &in_data_arg, int in_session_arg) {
	Ref<EditorDebuggerSession> session = get_session(in_session_arg);
	RETURN_VALUE_IF(session.is_null(), true);

	if (in_message == "game_view:get_screenshot") {
		return _msg_get_screenshot(in_data_arg);
	} else if (in_message == "game_view:show_toaster") {
		return _msg_show_toaster(in_data_arg);
	} else if (in_message == "game_view:open_scene") {
		return _msg_open_scene(in_data_arg);
	} else if (in_message == "game_view:setup_complete") {
		emit_signal(CACHED_NAME("setup_complete"));
		return true;
	} else if (in_message == "game_view:window_size") {
		emit_signal(CACHED_NAME("game_window_size_received"), in_data_arg);
		return true;
	} else if (in_message == "game_view:hdr_state") {
		emit_signal(CACHED_NAME("hdr_state_received"), in_data_arg);
		return true;
	} else {
		// Any other messages with this prefix should be ignored.
		PRINT_WARNING("GameViewDebugger unknown message: " + in_message);
		return false;
	}

	return true;
}

bool GameViewDebugger::has_capture(const String &in_capture) const {
	return in_capture == "game_view";
}

GameViewDebugger::GameViewDebugger() {
	EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &GameViewDebugger::_feature_profile_changed));

	ED_SHORTCUT("editor/suspend_resume_embedded_project", TTRC("Suspend/Resume Embedded Game"), Key::F9);
	ED_SHORTCUT_OVERRIDE("editor/suspend_resume_embedded_project", "macos", KeyModifierMask::META | KeyModifierMask::SHIFT | Key::B);

	ED_SHORTCUT("editor/next_frame_embedded_project", TTRC("Next Frame"), Key::F10);
}

///////

void GameView::_sessions_changed() {
	// The debugger session's `session_started/stopped` signal can be unreliable, so count it manually.
	active_sessions = 0;
	Array sessions = debugger->get_sessions();
	for (int i = 0; i < sessions.size(); i++) {
		if (Object::cast_to<EditorDebuggerSession>(sessions[i])->is_active()) {
			active_sessions++;
		}
	}

	_update_ui();
	_update_debugger_buttons();

#ifdef MACOS_ENABLED
	if (!embedded_script_debugger || !embedded_script_debugger->is_session_active() || embedded_script_debugger->get_remote_pid() != embedded_process->get_embedded_pid()) {
		_attach_script_debugger();
	}
#else
	if (embedded_process->is_embedding_completed()) {
		if (!embedded_script_debugger || !embedded_script_debugger->is_session_active() || embedded_script_debugger->get_remote_pid() != embedded_process->get_embedded_pid()) {
			_attach_script_debugger();
		}
	}
#endif
}

void GameView::_instance_starting_static(int in_idx_arg, List<String> &out_arguments) {
	RETURN_IF_NULL(singleton);
	singleton->_instance_starting(in_idx_arg, out_arguments);
}

void GameView::_instance_starting(int in_idx_arg, List<String> &out_arguments) {
	if (!is_feature_enabled) {
		return;
	}

	if (in_idx_arg == 0 && embed_on_play && make_floating_on_play && window_wrapper->is_window_available() && !window_wrapper->get_window_enabled() && _get_embed_available() == EMBED_AVAILABLE) {
		// Set the Floating Window default title. Always considered in DEBUG mode, same as in Window::set_title.
		String appname = GET_PROJECT_SETTING("application/config/name");
		appname = vformat("%s (DEBUG)", TranslationSystem::get_singleton()->translate(appname));
		window_wrapper->set_window_title(appname);

		_show_update_window_wrapper();

		if (embedded_process->get_focus_mode_with_override() != FOCUS_NONE) {
			embedded_process->grab_focus();
		}
	}

	_update_arguments_for_instance(in_idx_arg, out_arguments);
}

bool GameView::_instance_rq_screenshot_static(const Callable &in_callback) {
	RETURN_VALUE_IF_NULL(singleton, false);
	return singleton->_instance_rq_screenshot(in_callback);
}

bool GameView::_instance_rq_screenshot(const Callable &in_callback) {
	if (debugger.is_null() || window_wrapper->get_window_enabled() || !embedded_process || !embedded_process->is_embedding_completed()) {
		return false;
	}
	Rect2 r = embedded_process->get_adjusted_embedded_window_rect(embedded_process->get_rect());
	r.position += embedded_process->get_global_position();
#ifndef MACOS_ENABLED
	r.position -= embedded_process->get_window()->get_position();
#endif
	return debugger->add_screenshot_callback(in_callback, r);
}

void GameView::_show_update_window_wrapper() {
	EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
	Point2 position = floating_window_rect.position;
	Size2i size = floating_window_rect.size;
	int screen = floating_window_screen;

	// Obtain the size around the embedded process control. Usually, the difference between the game view's get_size
	// and the embedded control should work. However, when the control is hidden and has never been displayed,
	// the size of the embedded control is not calculated.
	Size2 old_min_size = embedded_process->get_custom_minimum_size();
	embedded_process->set_custom_minimum_size(Size2i());

	Size2 embedded_process_min_size = get_minimum_size();
	Size2 wrapped_margins_size = window_wrapper->get_margins_size();
	Size2 wrapped_min_size = window_wrapper->get_minimum_size();
	Point2 offset_embedded_process = embedded_process->get_global_position() - get_global_position();

	// On the first startup, the global position of the embedded process control is invalid because it was
	// never displayed. We will calculate it manually using the minimum size of the window.
	if (offset_embedded_process == Point2()) {
		offset_embedded_process.y = wrapped_min_size.y;
	}
	offset_embedded_process.x += embedded_process->get_margin_size(SIDE_LEFT);
	offset_embedded_process.y += embedded_process->get_margin_size(SIDE_TOP);
	offset_embedded_process += window_wrapper->get_margins_top_left();

	embedded_process->set_custom_minimum_size(old_min_size);

	Point2 size_diff_embedded_process = Point2(0, embedded_process_min_size.y) + embedded_process->get_margins_size();

	if (placement.position != Point2i(INT_MAX, INT_MAX)) {
		position = placement.position - offset_embedded_process;
		screen = placement.screen;
	}
	if (placement.size != Size2i()) {
		size = placement.size + size_diff_embedded_process + wrapped_margins_size;
	}
	window_wrapper->restore_window_from_saved_position(Rect2(position, size), screen, Rect2i());
}

void GameView::_play_pressed() {
	if (!is_feature_enabled) {
		return;
	}

	ProcessID current_process_id = EditorRunBar::get_singleton()->get_current_process();
	if (current_process_id == 0) {
		return;
	}

	if (!window_wrapper->get_window_enabled()) {
		screen_index_before_start = EditorNode::get_singleton()->get_editor_main_screen()->get_current_tab();
	}

	if (embed_on_play && _get_embed_available() == EMBED_AVAILABLE) {
		// It's important to disable the low power mode when unfocused because otherwise
		// the button in the editor are not responsive and if the user moves the mouse quickly,
		// the mouse clicks are not registered.
		EditorNode::get_singleton()->set_unfocused_low_processor_usage_mode_enabled(false);
		_update_embed_window_size();
		if (!window_wrapper->get_window_enabled()) {
			EditorDockManager::get_singleton()->force_focus_dock(game_dock);
			// Reset the normal size of the bottom panel when fully expanded.
			EditorNode::get_singleton()->get_bottom_panel()->set_expanded(false);

			if (embedded_process->get_focus_mode_with_override() != FOCUS_NONE) {
				embedded_process->grab_focus();
			}
		}
		embedded_process->embed_process(current_process_id);
		_update_ui();
	}

	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("edited_object_changed"), member_callable(this, &GameView::_inspector_object_changed));
}

void GameView::_stop_pressed() {
	if (!is_feature_enabled && !was_feature_disabled_mid_play) {
		return;
	}

	_detach_script_debugger();
	paused = false;

	EditorNode::get_singleton()->set_unfocused_low_processor_usage_mode_enabled(true);
	embedded_process->reset();
	_update_ui();

	if (window_wrapper->get_window_enabled()) {
		window_wrapper->set_window_enabled(false);
	}

	if (screen_index_before_start >= 0 && EditorNode::get_singleton()->get_editor_main_screen()->get_current_tab_control() == game_dock) {
		// We go back to the screen where the user was before starting the game.
		EditorNode::get_singleton()->get_editor_main_screen()->set_current_tab(screen_index_before_start);
	}

	screen_index_before_start = -1;

	was_feature_disabled_mid_play = false;

	if (InspectorDock::get_inspector_singleton()->is_connected(CACHED_NAME("edited_object_changed"), member_callable(this, &GameView::_inspector_object_changed))) {
		InspectorDock::get_inspector_singleton()->disconnect(CACHED_NAME("edited_object_changed"), member_callable(this, &GameView::_inspector_object_changed));
	}
}

void GameView::_embedding_completed() {
#ifndef MACOS_ENABLED
	_attach_script_debugger();
#endif
	_update_ui();
	if (make_floating_on_play) {
		get_window()->set_flag(Window::FLAG_ALWAYS_ON_TOP, bool(GET_PROJECT_SETTING("display/window/size/always_on_top")));
	}
}

void GameView::_embedding_failed() {
	state_label->set_text(TTRC("Connection impossible to the game process."));
}

void GameView::_embedded_process_focused() {
	if (embed_on_play && !window_wrapper->get_window_enabled()) {
		EditorDockManager::get_singleton()->force_focus_dock(game_dock);
	}
}

void GameView::_editor_or_project_settings_changed() {
	if (!is_inside_stage()) {
		return;
	}

	// Update the window size and aspect ratio.
	_update_embed_window_size();

	if (window_wrapper->get_window_enabled()) {
		_show_update_window_wrapper();
		if (embedded_process->is_embedding_completed()) {
			embedded_process->queue_update_embedded_process();
		}
	}

	_update_ui();
}

void GameView::_inspector_object_changed() {
	EditorDebuggerRemoteObjects *robjs = nullptr;
	Object *obj = InspectorDock::get_inspector_singleton()->get_edited_object();
	robjs = Object::cast_to<EditorDebuggerRemoteObjects>(obj);
	bool is_native = (active_sessions && EditorRunBar::get_singleton()->is_running_natively());
	ci_button[CanvasItemManipulator::TOOL_EDIT_PIVOT]->set_disabled(!robjs || !robjs->has_canvas_items || is_native);
}

void GameView::_update_debugger_buttons() {
	bool empty = active_sessions == 0;

	suspend_button->set_disabled(empty || !is_feature_enabled);
	camera_override_button->set_disabled(empty);
	speed_state_button->set_disabled(empty);
	game_size_label->set_visible(!empty);

	PopupMenu *menu = camera_override_menu->get_popup();

	bool disable_camera_reset = empty || !camera_override_button->is_pressed() || !menu->is_item_checked(menu->get_item_index(CAMERA_MODE_INGAME));
	menu->set_item_disabled(CAMERA_RESET_2D, disable_camera_reset);
	menu->set_item_disabled(CAMERA_RESET_3D, disable_camera_reset);

	if (empty) {
		suspend_button->set_pressed(false);
		camera_override_button->set_pressed(false);
		_reset_time_scales();
		game_size_label->set_text("");
		game_size_label->set_tooltip_text("");
		game_window_size = Size2i(-1, -1);
		hdr_output_enabled = false;
		output_max_linear_value = 1.0f;
	}

	next_frame_button->set_disabled(!suspend_button->is_pressed());

	// Entity manipulation is disabled for native debug builds.
	bool is_native = !empty && EditorRunBar::get_singleton()->is_running_natively();
	for (int i = 0; i < CanvasItemManipulator::TOOL_MAX; i++) {
		if (ci_button[i] &&
				i != CanvasItemManipulator::TOOL_SELECT &&
				i != CanvasItemManipulator::TOOL_LIST_SELECT &&
				i != CanvasItemManipulator::TOOL_EDIT_PIVOT &&
				i != CanvasItemManipulator::TOOL_PAN) {
			ci_button[i]->set_disabled(is_native);
		}
	}
	ci_local_space_button->set_disabled(is_native);

	menu = game_window_options_menu->get_popup();
	if (empty) {
		int menu_item_index = menu->get_item_index(WINDOW_SEPARATOR_DYNAMIC_RANGE);
		if (menu_item_index >= 0) {
			menu->remove_item(menu_item_index);
		}
		menu_item_index = menu->get_item_index(WINDOW_REQUEST_HDR_OUTPUT);
		if (menu_item_index >= 0) {
			menu->remove_item(menu_item_index);
		}
		menu_item_index = menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR);
		if (menu_item_index >= 0) {
			menu->remove_item(menu_item_index);
		}
	} else {
		int menu_item_index = menu->get_item_index(WINDOW_SEPARATOR_DYNAMIC_RANGE);
		if (menu_item_index < 0) {
			menu->add_separator(TTRC("Window Dynamic Range"), WINDOW_SEPARATOR_DYNAMIC_RANGE);
		}
		if (menu->get_item_index(WINDOW_REQUEST_HDR_OUTPUT) < 0) {
			if (menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR) < 0) {
				menu->add_item(TTRC("Loading..."), WINDOW_HDR_OUTPUT_ERROR);
				menu->set_item_disabled(menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR), true);
				menu->set_item_tooltip(menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR), "");
			}
		}
	}
}

void GameView::_suspend_button_toggled(bool in_pressed) {
	_update_debugger_buttons();

	debugger->set_suspend(in_pressed);
}

void GameView::_node_type_pressed(int in_option) {
	RuntimeEntitySelect::NodeType type = (RuntimeEntitySelect::NodeType)in_option;
	ci_bar->set_visible(type == RuntimeEntitySelect::NODE_TYPE_2D);
	n3d_bar->set_visible(type == RuntimeEntitySelect::NODE_TYPE_3D);

	_update_debugger_buttons();

	debugger->set_node_type(type);
}

void GameView::_selection_options_menu_id_pressed(int in_id_arg) {
	switch (in_id_arg) {
		case SELECTION_AVOID_LOCKED: {
			selection_avoid_locked = !selection_avoid_locked;
			debugger->set_selection_avoid_locked(selection_avoid_locked);
			EditorSettings::get_singleton()->set_project_metadata("game_view", "selection_avoid_locked", selection_avoid_locked);
		} break;
		case SELECTION_PREFER_GROUP: {
			selection_prefer_group = !selection_prefer_group;
			debugger->set_selection_prefer_group(selection_prefer_group);
			EditorSettings::get_singleton()->set_project_metadata("game_view", "selection_prefer_group", selection_prefer_group);
		} break;
	}

	PopupMenu *menu = n3d_options_menu->get_popup();
	menu->set_item_checked(menu->get_item_index(SELECTION_AVOID_LOCKED), selection_avoid_locked);
	menu->set_item_checked(menu->get_item_index(SELECTION_PREFER_GROUP), selection_prefer_group);
}

void GameView::_game_embed_mode_pressed(int in_option) {
	EmbedMode mode = (EmbedMode)in_option;
	switch (mode) {
		case EMBED_TYPE_DISABLED: {
			embed_on_play = false;
			make_floating_on_play = false;
		} break;
		case EMBED_TYPE_FLOATING: {
			embed_on_play = true;
			make_floating_on_play = true;
		} break;
		case EMBED_TYPE_EDITOR: {
			embed_on_play = true;
			make_floating_on_play = false;
		} break;
		case EMBED_TYPE_MAX:
			break;
	}

	EditorSettings::get_singleton()->set_project_metadata("game_view", "embed_on_play", embed_on_play);
	EditorSettings::get_singleton()->set_project_metadata("game_view", "make_floating_on_play", make_floating_on_play);

	_update_ui();
}

void GameView::_game_window_options_menu_menu_id_pressed(int in_id_arg) {
	switch (in_id_arg) {
		case WINDOW_SIZE_MODE_FIXED:
		case WINDOW_SIZE_MODE_KEEP_ASPECT:
		case WINDOW_SIZE_MODE_STRETCH: {
			switch (in_id_arg) {
				case WINDOW_SIZE_MODE_FIXED: {
					embed_size_mode = EmbedSizeMode::SIZE_MODE_FIXED;
				} break;
				case WINDOW_SIZE_MODE_KEEP_ASPECT: {
					embed_size_mode = EmbedSizeMode::SIZE_MODE_KEEP_ASPECT;
				} break;
				case WINDOW_SIZE_MODE_STRETCH: {
					embed_size_mode = EmbedSizeMode::SIZE_MODE_STRETCH;
				} break;
			}
			EditorSettings::get_singleton()->set_project_metadata("game_view", "embed_size_mode", embed_size_mode);

			_update_embed_window_size();
		} break;
		case WINDOW_REQUEST_HDR_OUTPUT: {
			debugger->toggle_hdr_output_requested();
		} break;
	}

	_update_embed_menu_options();
}

void GameView::_reset_time_scales() {
	time_scale_index = DEFAULT_TIME_SCALE_INDEX;
	debugger->reset_time_scale();
	if (is_inside_stage()) {
		_update_speed_state_icon(DEFAULT_TIME_SCALE_INDEX);
		_update_speed_buttons();
	}
}

void GameView::_speed_state_menu_pressed(int in_id_arg) {
	time_scale_index = in_id_arg;
	debugger->set_time_scale(time_scale_range[time_scale_index]);
	_update_speed_state_icon(in_id_arg);
	_update_speed_buttons();
}

void GameView::_update_speed_state_icon(int in_id_arg) {
	PopupMenu *menu = speed_state_button->get_popup();
	for (int i = 0; i < speed_state_button->get_item_count(); i++) {
		if (i == DEFAULT_TIME_SCALE_INDEX) {
			continue;
		}

		menu->set_item_icon(i, nullptr);
	}

	menu->set_item_icon(in_id_arg, get_editor_theme_icon(CACHED_NAME("KeyValue")));
	if (in_id_arg == DEFAULT_TIME_SCALE_INDEX) {
		menu->set_item_icon_modulate(in_id_arg, get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor)));
	} else {
		menu->set_item_icon(DEFAULT_TIME_SCALE_INDEX, get_editor_theme_icon(CACHED_NAME("KeyBezierHandle")));

		if (in_id_arg > DEFAULT_TIME_SCALE_INDEX) {
			menu->set_item_icon_modulate(in_id_arg, get_theme_color(CACHED_NAME("success_color"), EditorStringName(Editor)));
		} else {
			menu->set_item_icon_modulate(in_id_arg, get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
		}
	}
}

void GameView::_update_speed_buttons() {
	speed_state_button->set_text(vformat(U"%s×", time_scale_label[time_scale_index]));
	_update_speed_state_color();
}

void GameView::_update_speed_state_color() {
	Color text_color;
	if (time_scale_index == DEFAULT_TIME_SCALE_INDEX) {
		text_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	} else if (time_scale_index > DEFAULT_TIME_SCALE_INDEX) {
		text_color = get_theme_color(CACHED_NAME("success_color"), EditorStringName(Editor));
	} else if (time_scale_index < DEFAULT_TIME_SCALE_INDEX) {
		text_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	}
	speed_state_button->add_theme_color_override(SCENE_NAME(font_color), text_color);
	speed_state_button->add_theme_color_override(CACHED_NAME("font_hover_color"), text_color);
	speed_state_button->add_theme_color_override(CACHED_NAME("font_hover_pressed_color"), text_color);
	speed_state_button->add_theme_color_override(CACHED_NAME("font_pressed_color"), text_color);
}

void GameView::_update_speed_state_size() {
	if (!speed_state_button) {
		return;
	}
	float min_size = 0;
	for (const String lbl : time_scale_label) {
		min_size = MAX(speed_state_button->get_minimum_size_for_text_and_icon(vformat(U"%s×", lbl), Ref<Texture2D>()).x, min_size);
	}
	speed_state_button->set_custom_minimum_size(Vector2(min_size, 0));
}

GameView::EmbedAvailability GameView::_get_embed_available() {
	if (!DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_WINDOW_EMBEDDING)) {
		return EMBED_NOT_AVAILABLE_FEATURE_NOT_SUPPORTED;
	}
	if (get_stage()->get_root()->is_embedding_subwindows()) {
		return EMBED_NOT_AVAILABLE_SINGLE_WINDOW_MODE;
	}
	String display_driver = GET_PROJECT_SETTING("display/display_system/driver");
	if (display_driver == "headless") {
		return EMBED_NOT_AVAILABLE_PROJECT_DISPLAY_DRIVER;
	}

	if (RunInstancesDialog::get_singleton()) {
		List<String> instance_args;
		RunInstancesDialog::get_singleton()->get_argument_list_for_instance(0, instance_args);
		if (instance_args.find("--headless")) {
			return EMBED_NOT_AVAILABLE_HEADLESS;
		}
	}

	EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
	if (placement.force_fullscreen) {
		return EMBED_NOT_AVAILABLE_FULLSCREEN;
	}
	if (placement.force_maximized) {
		return EMBED_NOT_AVAILABLE_MAXIMIZED;
	}

	DisplaySystemEnums::WindowMode window_mode = (DisplaySystemEnums::WindowMode)(GET_PROJECT_SETTING("display/window/size/mode").operator int());
	if (window_mode == DisplaySystemEnums::WindowMode::WINDOW_MODE_MINIMIZED) {
		return EMBED_NOT_AVAILABLE_MINIMIZED;
	}
	if (window_mode == DisplaySystemEnums::WindowMode::WINDOW_MODE_MAXIMIZED) {
		return EMBED_NOT_AVAILABLE_MAXIMIZED;
	}
	if (window_mode == DisplaySystemEnums::WindowMode::WINDOW_MODE_FULLSCREEN || window_mode == DisplaySystemEnums::WindowMode::WINDOW_MODE_EXCLUSIVE_FULLSCREEN) {
		return EMBED_NOT_AVAILABLE_FULLSCREEN;
	}

	return EMBED_AVAILABLE;
}

void GameView::_update_ui() {
	EmbedAvailability available = _get_embed_available();

	switch (available) {
		case EMBED_AVAILABLE:
			if (embedded_process->is_embedding_completed()) {
				state_label->set_text("");
			} else if (embedded_process->is_embedding_in_progress()) {
				state_label->set_text(TTRC("Game starting..."));
			} else if (EditorRunBar::get_singleton()->is_playing()) {
				state_label->set_text(TTRC("Game running not embedded."));
			} else if (embed_on_play) {
				if (make_floating_on_play) {
					state_label->set_text(TTRC("The game will run in a floating window with an attached toolbar."));
				} else {
					state_label->set_text(TTRC("The game will run here within the Game workspace."));
				}
			} else {
				state_label->set_text(TTRC("The game will run in a floating window without the toolbar."));
			}
			break;
		case EMBED_NOT_AVAILABLE_FEATURE_NOT_SUPPORTED:
			state_label->set_text(TTRC("Game embedding not available on your OS."));
			break;
		case EMBED_NOT_AVAILABLE_PROJECT_DISPLAY_DRIVER:
			state_label->set_text(vformat(TTR("Game embedding not available for the Display Server: '%s'.\nDisplay Server can be modified in the Project Settings (Display > Display Server > Driver)."), GET_PROJECT_SETTING("display/display_system/driver")));
			break;
		case EMBED_NOT_AVAILABLE_MINIMIZED:
			state_label->set_text(TTR("Game embedding not available when the game starts minimized.") + "\n" + TTR("Consider overriding the window mode project setting with the editor feature tag to Windowed to use game embedding while leaving the exported project intact."));
			break;
		case EMBED_NOT_AVAILABLE_MAXIMIZED:
			state_label->set_text(TTR("Game embedding not available when the game starts maximized.") + "\n" + TTR("Consider overriding the window mode project setting with the editor feature tag to Windowed to use game embedding while leaving the exported project intact."));
			break;
		case EMBED_NOT_AVAILABLE_FULLSCREEN:
			state_label->set_text(TTR("Game embedding not available when the game starts in fullscreen.") + "\n" + TTR("Consider overriding the window mode project setting with the editor feature tag to Windowed to use game embedding while leaving the exported project intact."));
			break;
		case EMBED_NOT_AVAILABLE_SINGLE_WINDOW_MODE:
			state_label->set_text(TTRC("Game embedding not available in single-window mode."));
			break;
		case EMBED_NOT_AVAILABLE_HEADLESS:
			state_label->set_text(TTRC("Game embedding not available when the game starts in headless mode."));
			break;
	}

	if (available == EMBED_AVAILABLE) {
		if (state_label->has_theme_color_override(SCENE_NAME(font_color))) {
			state_label->remove_theme_color_override(SCENE_NAME(font_color));
		}
	} else {
		state_label->add_theme_color_override(SCENE_NAME(font_color), state_label->get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
	}
}

void GameView::_update_embed_menu_options() {
	PopupMenu *menu = game_window_options_menu->get_popup();
	menu->set_item_checked(menu->get_item_index(WINDOW_SIZE_MODE_FIXED), embed_size_mode == SIZE_MODE_FIXED);
	menu->set_item_checked(menu->get_item_index(WINDOW_SIZE_MODE_KEEP_ASPECT), embed_size_mode == SIZE_MODE_KEEP_ASPECT);
	menu->set_item_checked(menu->get_item_index(WINDOW_SIZE_MODE_STRETCH), embed_size_mode == SIZE_MODE_STRETCH);
}

void GameView::_update_embed_buttons() {
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_pressed(embed_on_play && !make_floating_on_play);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_pressed(make_floating_on_play && window_wrapper->is_window_available());
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_pressed(!embed_on_play && !make_floating_on_play);
}

void GameView::_update_game_window_size_label() {
	String window_size_string = game_window_size.x < 0 ? "" : vformat("%dx%d", game_window_size.x, game_window_size.y);
	game_size_label->set_text(hdr_output_enabled ? vformat("%s %s (%.2f)", window_size_string, TTRC("HDR"), output_max_linear_value)
												 : window_size_string);
	game_size_label->set_tooltip_text(
			vformat(TTR("Window size: %s\nMode: %s\nMaximum linear value: %.2f%s"),
					window_size_string,
					hdr_output_enabled ? TTRC("HDR") : TTRC("SDR"),
					output_max_linear_value,
					hdr_output_enabled ? vformat(TTR("\nReference luminance: %.0f nits\nMaximum luminance: %.0f nits"),
												 current_reference_luminance,
												 current_max_luminance)
									   : ""));
}

void GameView::_update_embed_window_size() {
	if (paused) {
		// When paused, Orblit does not re-render. As a result, resizing the game window to a larger size
		// causes artifacts and flickering. However, resizing to a smaller size seems fine.
		// To prevent artifacts and flickering, we will force the game window to maintain its size.
		// Using the same technique as SIZE_MODE_FIXED, the embedded process control will
		// prevent resizing the game to a larger size while maintaining the aspect ratio.
		embedded_process->set_window_size(size_paused);
		embedded_process->set_keep_aspect(false);

	} else {
		if (embed_size_mode == SIZE_MODE_FIXED || embed_size_mode == SIZE_MODE_KEEP_ASPECT) {
			// The embedded process control will need the desired window size.
			EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
			embedded_process->set_window_size(placement.size);
		} else {
			// Stretch... No need for the window size.
			embedded_process->set_window_size(Size2i());
		}
		embedded_process->set_keep_aspect(embed_size_mode == SIZE_MODE_KEEP_ASPECT);
	}
}

void GameView::_debug_hide_selection_button_pressed() {
	debug_hide_selection = !debug_hide_selection;
	debug_hide_selection_button->set_button_icon(EditorIconManager::get_icon(debug_hide_selection ? CACHED_NAME("GuiVisibilityHidden") : CACHED_NAME("GuiVisibilityVisible")));
	debug_hide_selection_button->set_tooltip_text(debug_hide_selection ? TTRC("Show selection indicators.") : TTRC("Hide selection indicators."));
	debugger->set_selection_visible(!debug_hide_selection);
	EditorSettings::get_singleton()->set_project_metadata("game_view", "show_selection", !debug_hide_selection);
}

void GameView::_debug_mute_audio_button_pressed() {
	debug_mute_audio = !debug_mute_audio;
	debug_mute_audio_button->set_button_icon(EditorIconManager::get_icon(debug_mute_audio ? CACHED_NAME("AudioMute") : CACHED_NAME("AudioStreamPlayer")));
	debug_mute_audio_button->set_tooltip_text(debug_mute_audio ? TTRC("Unmute game audio.") : TTRC("Mute game audio."));
	debugger->set_debug_mute_audio(debug_mute_audio);
}

void GameView::_setup_complete() {
	debugger->window_request_size();
	debugger->hdr_output_request_state();
}

void GameView::_game_window_size_received(const Array &in_state_arg) {
	RETURN_IF_MSG(in_state_arg.size() != 1, "_game_window_size_received: invalid number of arguments");
	game_window_size = in_state_arg[0];
	_update_game_window_size_label();
}

void GameView::_hdr_state_received(const Array &in_state_arg) {
	RETURN_IF_MSG(in_state_arg.size() != 7, "_hdr_state_received: invalid number of arguments");

	PopupMenu *menu = game_window_options_menu->get_popup();

	// Matches SceneDebugger::_msg_hdr_output_request_state
	bool requested = in_state_arg[0];
	hdr_output_enabled = in_state_arg[1];
	current_reference_luminance = in_state_arg[2];
	current_max_luminance = in_state_arg[3];
	output_max_linear_value = in_state_arg[4];
	display_system_supports_hdr_output = in_state_arg[5];
	renderer_supports_hdr_output = in_state_arg[6];

	int request_hdr_output_index = menu->get_item_index(WINDOW_REQUEST_HDR_OUTPUT);
	if (display_system_supports_hdr_output && renderer_supports_hdr_output) {
		if (menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR) >= 0) {
			menu->remove_item(menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR));
		}

		if (request_hdr_output_index < 0) {
			menu->add_check_item(TTRC("Request HDR Output"), WINDOW_REQUEST_HDR_OUTPUT);
		}
		menu->set_item_checked(menu->get_item_index(WINDOW_REQUEST_HDR_OUTPUT), requested);

		if (requested && !hdr_output_enabled) {
			String error_text = TTRC("Window does not support HDR output.");
			String error_tooltip_text = TTRC("Move the game window to a screen\nthat is operating in HDR mode.");
			menu->add_item(error_text, WINDOW_HDR_OUTPUT_ERROR);
			int error_item_index = menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR);
			menu->set_item_disabled(error_item_index, true);
			menu->set_item_tooltip(error_item_index, error_tooltip_text);
		}
	} else {
		if (request_hdr_output_index >= 0) {
			menu->remove_item(request_hdr_output_index);
		}
		int error_item_index = menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR);
		String error_text = !display_system_supports_hdr_output ? TTRC("Display server does not support HDR output.")
																: TTRC("Renderer does not support HDR output.");
		String error_tooltip_text = !display_system_supports_hdr_output ? TTRC("Change the display/display_system/driver\nadvanced project setting to a driver\nthat supports HDR output.")
																		: TTRC("Change the rendering/renderer/rendering_method\nproject setting to a renderer that supports HDR output and\nthe rendering/rendering_device/driver advanced project\nsetting to a driver that supports HDR output.");
		if (error_item_index < 0) {
			menu->add_item(error_text, WINDOW_HDR_OUTPUT_ERROR);
			error_item_index = menu->get_item_index(WINDOW_HDR_OUTPUT_ERROR);
			menu->set_item_disabled(error_item_index, true);
		} else {
			menu->set_item_text(error_item_index, error_text);
		}
		menu->set_item_tooltip(error_item_index, error_tooltip_text);
	}

	_update_game_window_size_label();
}

void GameView::_camera_override_button_toggled(bool in_pressed) {
	_update_debugger_buttons();

	debugger->set_camera_override(in_pressed);
}

void GameView::_camera_override_menu_id_pressed(int in_id_arg) {
	PopupMenu *menu = camera_override_menu->get_popup();
	if (in_id_arg != CAMERA_RESET_2D && in_id_arg != CAMERA_RESET_3D) {
		for (int i = 0; i < menu->get_item_count(); i++) {
			menu->set_item_checked(i, false);
		}
	}

	switch (in_id_arg) {
		case CAMERA_RESET_2D: {
			debugger->reset_camera_2d_position();
		} break;
		case CAMERA_RESET_3D: {
			debugger->reset_camera_3d_position();
		} break;
		case CAMERA_MODE_INGAME: {
			debugger->set_camera_manipulate_mode(EditorDebuggerNode::OVERRIDE_INGAME);
			menu->set_item_checked(menu->get_item_index(in_id_arg), true);

			_update_debugger_buttons();

			EditorSettings::get_singleton()->set_project_metadata("game_view", "camera_override_mode", in_id_arg);
		} break;
		case CAMERA_MODE_EDITORS: {
			debugger->set_camera_manipulate_mode(EditorDebuggerNode::OVERRIDE_EDITORS);
			menu->set_item_checked(menu->get_item_index(in_id_arg), true);

			_update_debugger_buttons();

			EditorSettings::get_singleton()->set_project_metadata("game_view", "camera_override_mode", in_id_arg);
		} break;
	}
}

void GameView::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			const String show_list_tooltip = vformat(TTR("%s+RMB: Show list of all nodes at position clicked, including locked."), keycode_get_string((Key)KeyModifierMask::ALT));

			ci_button[CanvasItemManipulator::TOOL_SELECT]->set_tooltip_text(vformat(TTR("%s+Drag: Rotate selected node around pivot."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL)) + "\n" + vformat(TTR("%s+Drag: Move selected node."), keycode_get_string((Key)KeyModifierMask::ALT)) + "\n" + vformat(TTR("%s+%s+Drag: Scale selected node."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL), keycode_get_string((Key)KeyModifierMask::ALT)) + "\n" + TTR("V: Set selected node's pivot position.") + "\n" + show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_MOVE]->set_tooltip_text(show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_ROTATE]->set_tooltip_text(show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_SCALE]->set_tooltip_text(TTR("Shift: Scale proportionally.") + "\n" + show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_LIST_SELECT]->set_tooltip_text(TTR("Show list of selectable nodes at position clicked.") + "\n" + show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_EDIT_PIVOT]->set_tooltip_text(TTR("Click to change object's pivot.") + "\n" + TTR("Shift: Set temporary pivot.") + "\n" + TTR("Click this button while holding Shift to put the temporary pivot in the center of the selected nodes.") + "\n" + show_list_tooltip);
			ci_button[CanvasItemManipulator::TOOL_PAN]->set_tooltip_text(TTR("You can also use Pan View shortcut (Space by default) to pan in any mode.") + "\n" + show_list_tooltip);

			n3d_button[RuntimeEntitySelect::SELECT_MODE_SINGLE]->set_tooltip_text(vformat(TTR("%s+%s+RMB: Show list of all nodes at position clicked."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL), keycode_get_string((Key)KeyModifierMask::ALT)));

			_update_ui();
		} break;

		case NOTIFICATION_POST_ENTER_STAGE: {
			_update_speed_state_size();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_speed_state_icon(time_scale_index);
			_update_speed_state_size();
			_update_speed_state_color();
		} break;

		case NOTIFICATION_START: {
			if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_WINDOW_EMBEDDING)) {
				// Embedding available.
				int game_mode = GET_EDITOR_SETTING("run/window_placement/game_embed_mode");
				switch (game_mode) {
					case -1: { // Disabled.
						embed_on_play = false;
						make_floating_on_play = false;
					} break;
					case 1: { // Embed.
						embed_on_play = true;
						make_floating_on_play = false;
					} break;
					case 2: { // Floating.
						embed_on_play = true;
						make_floating_on_play = true;
					} break;
					default: {
						embed_on_play = EditorSettings::get_singleton()->get_project_metadata("game_view", "embed_on_play", true);
						make_floating_on_play = EditorSettings::get_singleton()->get_project_metadata("game_view", "make_floating_on_play", false);
					} break;
				}
				embed_size_mode = (EmbedSizeMode)(int)EditorSettings::get_singleton()->get_project_metadata("game_view", "embed_size_mode", SIZE_MODE_FIXED);
				_update_embed_buttons();
				_update_embed_menu_options();

				EditorRunBar::get_singleton()->connect("play_pressed", member_callable(this, &GameView::_play_pressed));
				EditorRunBar::get_singleton()->connect("stop_pressed", member_callable(this, &GameView::_stop_pressed));
				EditorRun::instance_starting_callback = _instance_starting_static;
				EditorRun::instance_rq_screenshot_callback = _instance_rq_screenshot_static;

				// Listen for project settings changes to update the window size and aspect ratio.
				ProjectSettings::get_singleton()->connect("settings_changed", member_callable(this, &GameView::_editor_or_project_settings_changed));
				EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &GameView::_editor_or_project_settings_changed));
			} else {
				// Embedding not available.
				embedding_hb->hide();
			}

			_update_ui();
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			if (embed_on_play) {
				debugger->report_window_focused(in_what == NOTIFICATION_WM_WINDOW_FOCUS_IN);
			}
		} break;

		case NOTIFICATION_WM_POSITION_CHANGED: {
			if (window_wrapper->get_window_enabled()) {
				_update_floating_window_settings();
			}
		} break;
	}
}

void GameView::set_window_layout(Ref<ConfigFile> in_layout) {
	floating_window_rect = in_layout->get_value("GameView", "floating_window_rect", Rect2i());
	floating_window_screen = in_layout->get_value("GameView", "floating_window_screen", -1);
}

void GameView::get_window_layout(Ref<ConfigFile> in_layout) {
	if (window_wrapper->get_window_enabled()) {
		_update_floating_window_settings();
	}

	in_layout->set_value("GameView", "floating_window_rect", floating_window_rect);
	in_layout->set_value("GameView", "floating_window_screen", floating_window_screen);
}

void GameView::_update_floating_window_settings() {
	if (window_wrapper->get_window_enabled()) {
		floating_window_rect = window_wrapper->get_window_rect();
		floating_window_screen = window_wrapper->get_window_screen();
	}
}

void GameView::_attach_script_debugger() {
	_detach_script_debugger();

	int i = 0;
	while (ScriptEditorDebugger *script_debugger = EditorDebuggerNode::get_singleton()->get_debugger(i)) {
		if (script_debugger->is_session_active() && script_debugger->get_remote_pid() == embedded_process->get_embedded_pid()) {
			embedded_script_debugger = script_debugger;
			break;
		}
		i++;
	}

#ifdef MACOS_ENABLED
	embedded_process->set_script_debugger(embedded_script_debugger);
#endif

	if (embedded_script_debugger) {
		embedded_script_debugger->connect("remote_window_title_changed", member_callable(this, &GameView::_remote_window_title_changed));
	}
}

void GameView::_detach_script_debugger() {
	if (embedded_script_debugger) {
		embedded_script_debugger->disconnect("remote_window_title_changed", member_callable(this, &GameView::_remote_window_title_changed));
		embedded_script_debugger = nullptr;
	}
	embedded_process->set_script_debugger(nullptr);
}

void GameView::_remote_window_title_changed(const String &in_title) {
	window_wrapper->set_window_title(in_title);
}

void GameView::_update_arguments_for_instance(int in_idx_arg, List<String> &out_arguments) {
	if (in_idx_arg != 0 || !embed_on_play || _get_embed_available() != EMBED_AVAILABLE) {
		return;
	}

	// Remove duplicates/unwanted parameters.
	List<String>::Element *E = out_arguments.front();
	List<String>::Element *user_args_element = nullptr;
	HashSet<String> remove_args({ "--position", "--resolution", "--screen" });
#ifdef MACOS_ENABLED
	// macOS requires the embedded display driver.
	remove_args.insert("--display-driver");
#endif

#ifdef WAYLAND_ENABLED
	// Wayland requires its display driver.
	if (DisplaySystem::get_singleton()->get_name() == "Wayland") {
		remove_args.insert("--display-driver");
	}
#endif

#ifdef X11_ENABLED
	// X11 requires its display driver.
	if (DisplaySystem::get_singleton()->get_name() == "X11") {
		remove_args.insert("--display-driver");
	}
#endif

	while (E) {
		List<String>::Element *N = E->next();

		// For these parameters, we need to also remove the value.
		if (remove_args.has(E->get())) {
			out_arguments.erase(E);
			if (N) {
				List<String>::Element *V = N->next();
				out_arguments.erase(N);
				N = V;
			}
		} else if (E->get() == "-f" || E->get() == "--fullscreen" || E->get() == "-m" || E->get() == "--maximized" || E->get() == "-t" || E->get() == "-always-on-top") {
			out_arguments.erase(E);
		} else if (E->get() == "--" || E->get() == "++") {
			user_args_element = E;
			break;
		}

		E = N;
	}

	// Add the editor window's native ID so the started game can directly set it as its parent.
	List<String>::Element *N = out_arguments.insert_before(user_args_element, "--wid");
	N = out_arguments.insert_after(N, itos(DisplaySystem::get_singleton()->window_get_native_handle(DisplaySystemEnums::WINDOW_HANDLE, get_window()->get_window_id())));

#if MACOS_ENABLED
	N = out_arguments.insert_after(N, "--embedded");
#endif

#ifdef WAYLAND_ENABLED
	if (DisplaySystem::get_singleton()->get_name() == "Wayland") {
		N = out_arguments.insert_after(N, "--display-driver");
		N = out_arguments.insert_after(N, "wayland");
	}
#endif

#ifdef X11_ENABLED
	if (DisplaySystem::get_singleton()->get_name() == "X11") {
		N = out_arguments.insert_after(N, "--display-driver");
		N = out_arguments.insert_after(N, "x11");
	}
#endif

	// Be sure to have the correct window size in the embedded_process control.
	_update_embed_window_size();
	Rect2i rect = embedded_process->get_screen_embedded_window_rect();

	// Usually, the global rect of the embedded process control is invalid because it was hidden. We will calculate it manually.
	if (!window_wrapper->get_window_enabled()) {
		Size2 old_min_size = embedded_process->get_custom_minimum_size();
		embedded_process->set_custom_minimum_size(Size2i());

		Control *container = game_dock;
		rect = container->get_global_rect();

		Size2 wrapped_min_size = window_wrapper->get_minimum_size();
		rect.position.y += wrapped_min_size.y;
		rect.size.y -= wrapped_min_size.y;

		rect = embedded_process->get_adjusted_embedded_window_rect(rect);

		embedded_process->set_custom_minimum_size(old_min_size);
	}

	// When using the floating window, we need to force the position and size from the
	// editor/project settings, because the get_screen_embedded_window_rect of the
	// embedded_process will be updated only on the next frame.
	if (window_wrapper->get_window_enabled()) {
		EditorRun::WindowPlacement placement = EditorRun::get_window_placement();
		if (placement.position != Point2i(INT_MAX, INT_MAX)) {
			rect.position = placement.position;
		}
		if (placement.size != Size2i()) {
			rect.size = placement.size;
		}
	}

	N = out_arguments.insert_after(N, "--position");
	N = out_arguments.insert_after(N, itos(rect.position.x) + "," + itos(rect.position.y));
	N = out_arguments.insert_after(N, "--resolution");
	out_arguments.insert_after(N, itos(rect.size.x) + "x" + itos(rect.size.y));
}

void GameView::_window_close_request() {
	// Before the parent window closed, we close the embedded game. That prevents
	// the embedded game to be seen without a parent window for a fraction of second.
	if (EditorRunBar::get_singleton()->is_playing() && (embedded_process->is_embedding_completed() || embedded_process->is_embedding_in_progress())) {
		// When the embedding is not complete, we need to kill the process.
		// If the game is paused, the close request will not be processed by the game, so it's better to kill the process.
		if (paused || embedded_process->is_embedding_in_progress()) {
			if (window_wrapper->get_window_enabled()) {
				embedded_process->reset_timers();
				window_wrapper->set_window_enabled(false);
			}
			// Call deferred to prevent the _stop_pressed callback to be executed before the wrapper window actually closes.
			embedded_process->reset();
			member_callable(EditorRunBar::get_singleton(), &EditorRunBar::stop_playing).call_deferred();
		} else {
			// Try to gracefully close the window. That way, the NOTIFICATION_WM_CLOSE_REQUEST
			// notification should be propagated in the game process.
			// We shouldn't disable the window_wrapper here since if auto_accept_quit is false,
			// the game will ignore this request and stay alive.
			embedded_process->request_close();
		}
	}
}

void GameView::_debugger_breaked(bool in_breaked, bool in_can_debug) {
	if (in_breaked == paused) {
		return;
	}

	paused = in_breaked;

	if (paused) {
		size_paused = embedded_process->get_screen_embedded_window_rect().size;
	}

	_update_embed_window_size();
}

void GameView::_feature_profile_changed() {
	Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	bool is_profile_null = profile.is_null();
	is_feature_enabled = is_profile_null || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_GAME);
	was_feature_disabled_mid_play = !is_feature_enabled && EditorRunBar::get_singleton()->is_playing();

	if (!is_feature_enabled) {
		if (!node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->is_pressed()) {
			node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_pressed(true);
			_node_type_pressed(RuntimeEntitySelect::NODE_TYPE_NONE);
		}

		suspend_button->set_pressed(false);
		camera_override_button->set_pressed(false);

		_reset_time_scales();

		if (debug_mute_audio) {
			_debug_mute_audio_button_pressed();
		}

		// If the game is currently being played and embedded, stop the game.
		// Otherwise it would just get stuck in the now inaccessible Game view.
		_window_close_request();
	}

	suspend_button->set_disabled(active_sessions == 0 || !is_feature_enabled);

	bool is_3d_enabled = is_profile_null || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_3D);
	if (!is_3d_enabled && node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->is_pressed()) {
		node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_pressed(true);
		_node_type_pressed(RuntimeEntitySelect::NODE_TYPE_NONE);
	}
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_visible(is_3d_enabled);
}

Button *GameView::_setup_button(const StringName &in_icon, const Ref<ButtonGroup> &in_group_arg, const Ref<Shortcut> &in_shortcut) {
	Button *button = heap_new(Button);
	button->set_button_icon(EditorIconManager::get_icon(in_icon));
	button->set_toggle_mode(true);
	button->set_button_group(in_group_arg);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	if (in_shortcut.is_valid()) {
		button->set_shortcut(in_shortcut);
		button->set_shortcut_context(this);
	}
	return button;
}

GameView::GameView(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process, WindowWrapper *in_wrapper) {
	singleton = this;

	game_dock = heap_new(EditorDock);
	game_dock->set_name(TTRC("Game"));
	game_dock->set_icon_name("Game");
	game_dock->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN);
	game_dock->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	game_dock->set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_game"));
	dock_singleton = game_dock;

	debugger = in_debugger;
	window_wrapper = in_wrapper;
	embedded_process = in_embedded_process;

	toolbar_margin = heap_new(MarginContainer);
	toolbar_margin->set_theme_type_variation("MainToolBarMargin");
	add_child(toolbar_margin);

	FlowContainer *main_menu_fc = heap_new(FlowContainer);
	toolbar_margin->add_child(main_menu_fc);

	HBoxContainer *process_hb = heap_new(HBoxContainer);

	main_menu_fc->add_child(process_hb);
	suspend_button = heap_new(Button);
	process_hb->add_child(suspend_button);
	suspend_button->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Suspend")));
	suspend_button->set_toggle_mode(true);
	suspend_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	suspend_button->connect(SCENE_NAME(toggled), member_callable(this, &GameView::_suspend_button_toggled));
	suspend_button->set_accessibility_name(TTRC("Suspend"));
	suspend_button->set_shortcut(ED_GET_SHORTCUT("editor/suspend_resume_embedded_project"));
	suspend_button->set_tooltip_text(TTRC("Force pause at SceneTree level. Stops all processing, but you can still interact with the game."));

	next_frame_button = heap_new(Button);
	process_hb->add_child(next_frame_button);
	next_frame_button->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("NextFrame")));
	next_frame_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	next_frame_button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::next_frame));
	next_frame_button->set_accessibility_name(TTRC("Next Frame"));
	next_frame_button->set_shortcut(ED_GET_SHORTCUT("editor/next_frame_embedded_project"));

	process_hb->add_child(heap_new(VSeparator));

	speed_state_button = heap_new(MenuButton);
	process_hb->add_child(speed_state_button);
	speed_state_button->set_text(U"1.0×");
	speed_state_button->set_flat(false);
	speed_state_button->set_theme_type_variation("FlatMenuButton");
	speed_state_button->set_tooltip_text(TTRC("Change the game speed."));
	speed_state_button->set_accessibility_name(TTRC("Speed State"));

	PopupMenu *menu = speed_state_button->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameView::_speed_state_menu_pressed));
	for (String lbl : time_scale_label) {
		menu->add_item(vformat(U"%s×", lbl));
	}

	process_hb->add_child(heap_new(VSeparator));

	HBoxContainer *input_hb = EditorToolbarGroup::create(main_menu_fc);

	node_group.instantiate();

	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE] = heap_new(Button);
	input_hb->add_child(node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_text(TTRC("Input"));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("InputEventJoypadMotion")));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_toggle_mode(true);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_pressed(true);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_button_group(node_group);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_theme_type_variation("FlatButtonNoIconTint");
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_node_type_pressed).bind(RuntimeEntitySelect::NODE_TYPE_NONE));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_NONE]->set_tooltip_text(TTRC("Allow game input as usual."));

	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D] = heap_new(Button);
	input_hb->add_child(node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_text(TTRC("2D"));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("2DNodes")));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_toggle_mode(true);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_button_group(node_group);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_theme_type_variation("FlatButtonNoIconTint");
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_node_type_pressed).bind(RuntimeEntitySelect::NODE_TYPE_2D));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_2D]->set_tooltip_text(TTRC("Disable game input to allow selecting Node2Ds and Controls, as well as manipulate the 2D camera."));

	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D] = heap_new(Button);
	input_hb->add_child(node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_text(TTRC("3D"));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Entity3D")));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_toggle_mode(true);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_button_group(node_group);
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_theme_type_variation("FlatButtonNoIconTint");
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_node_type_pressed).bind(RuntimeEntitySelect::NODE_TYPE_3D));
	node_type_button[RuntimeEntitySelect::NODE_TYPE_3D]->set_tooltip_text(TTRC("Disable game input to allow selecting Node3Ds and manipulating the 3D camera."));

	main_menu_fc->add_child(heap_new(VSeparator));

	HBoxContainer *camera_hb = EditorToolbarGroup::create(main_menu_fc);

	camera_override_button = heap_new(Button);
	camera_hb->add_child(camera_override_button);
	camera_override_button->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Camera")));
	camera_override_button->set_toggle_mode(true);
	camera_override_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	camera_override_button->set_tooltip_text(TTRC("Override the in-game camera."));
	camera_override_button->connect(SCENE_NAME(toggled), member_callable(this, &GameView::_camera_override_button_toggled));

	camera_override_menu = heap_new(MenuButton);
	camera_hb->add_child(camera_override_menu);
	camera_override_menu->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));
	camera_override_menu->set_flat(false);
	camera_override_menu->set_theme_type_variation("FlatMenuButtonNoIconTint");
	camera_override_menu->set_h_size_flags(SIZE_SHRINK_END);
	camera_override_menu->set_tooltip_text(TTRC("Camera override options."));

	menu = camera_override_menu->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameView::_camera_override_menu_id_pressed));
	menu->add_item(TTRC("Reset 2D Camera"), CAMERA_RESET_2D);
	menu->add_item(TTRC("Reset 3D Camera"), CAMERA_RESET_3D);
	menu->add_separator();
	menu->add_radio_check_item(TTRC("Manipulate In-Game"), CAMERA_MODE_INGAME);
	menu->set_item_checked(menu->get_item_index(CAMERA_MODE_INGAME), true);
	menu->add_radio_check_item(TTRC("Manipulate From Editors"), CAMERA_MODE_EDITORS);

	main_menu_fc->add_child(heap_new(VSeparator));

	HBoxContainer *audio_hb = heap_new(HBoxContainer);
	main_menu_fc->add_child(audio_hb);

	debug_hide_selection = !EditorSettings::get_singleton()->get_project_metadata("game_view", "show_selection", true);

	debug_hide_selection_button = heap_new(Button);
	audio_hb->add_child(debug_hide_selection_button);
	debug_hide_selection_button->set_button_icon(EditorIconManager::get_icon(debug_hide_selection ? "GuiVisibilityHidden" : "GuiVisibilityVisible"));
	debug_hide_selection_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	debug_hide_selection_button->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_debug_hide_selection_button_pressed));
	debug_hide_selection_button->set_tooltip_text(debug_hide_selection ? TTRC("Show selection indicators.") : TTRC("Hide selection indicators."));
	debugger->set_selection_visible(!debug_hide_selection);

	debug_mute_audio_button = heap_new(Button);
	audio_hb->add_child(debug_mute_audio_button);
	debug_mute_audio_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	debug_mute_audio_button->set_button_icon(EditorIconManager::get_icon(debug_mute_audio ? CACHED_NAME("AudioMute") : CACHED_NAME("AudioStreamPlayer")));
	debug_mute_audio_button->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_debug_mute_audio_button_pressed));
	debug_mute_audio_button->set_tooltip_text(debug_mute_audio ? TTRC("Unmute game audio.") : TTRC("Mute game audio."));

	main_menu_fc->add_child(heap_new(VSeparator));

	// 2D Section

	ci_bar = heap_new(HBoxContainer);
	main_menu_fc->add_child(ci_bar);
	ci_bar->hide();

	EditorToolbarGroup *ci_etg = heap_new(EditorToolbarGroup);
	ci_bar->add_child(ci_etg);

	ci_group.instantiate();

	{
		Button *button = _setup_button(CACHED_NAME("ToolSelect"), ci_group, ED_GET_SHORTCUT("canvas_item_editor/select_mode"));
		ci_etg->get_hbox()->add_child(button);
		button->set_pressed(true);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_SELECT));
		ci_button[CanvasItemManipulator::TOOL_SELECT] = button;
	}

	VSeparator *vsep = heap_new(VSeparator);
	vsep->set_theme_type_variation("VSeparatorButtonGroup");
	ci_etg->get_hbox()->add_child(vsep);

	{
		Button *button = _setup_button(CACHED_NAME("ToolMove"), ci_group, ED_GET_SHORTCUT("canvas_item_editor/move_mode"));
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_MOVE));
		ci_button[CanvasItemManipulator::TOOL_MOVE] = button;
	}
	{
		Button *button = _setup_button(CACHED_NAME("ToolRotate"), ci_group, ED_GET_SHORTCUT("canvas_item_editor/rotate_mode"));
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_ROTATE));
		ci_button[CanvasItemManipulator::TOOL_ROTATE] = button;
	}
	{
		Button *button = _setup_button(CACHED_NAME("ToolScale"), ci_group, ED_GET_SHORTCUT("canvas_item_editor/scale_mode"));
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_SCALE));
		ci_button[CanvasItemManipulator::TOOL_SCALE] = button;
	}

	vsep = heap_new(VSeparator);
	vsep->set_theme_type_variation("VSeparatorButtonGroup");
	ci_etg->get_hbox()->add_child(vsep);

	{
		Button *button = _setup_button(CACHED_NAME("ListSelect"), ci_group);
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_LIST_SELECT));
		ci_button[CanvasItemManipulator::TOOL_LIST_SELECT] = button;
	}
	{
		Button *button = _setup_button(CACHED_NAME("EditPivot"), ci_group);
		button->set_disabled(true);
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_EDIT_PIVOT));
		ci_button[CanvasItemManipulator::TOOL_EDIT_PIVOT] = button;
	}
	{
		Button *button = _setup_button(CACHED_NAME("ToolPan"), ci_group, ED_GET_SHORTCUT("canvas_item_editor/pan_mode"));
		ci_etg->get_hbox()->add_child(button);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_ci_tool).bind(CanvasItemManipulator::TOOL_PAN));
		ci_button[CanvasItemManipulator::TOOL_PAN] = button;
	}

	vsep = heap_new(VSeparator);
	ci_bar->add_child(vsep);

	ci_local_space_button = heap_new(Button);
	ci_bar->add_child(ci_local_space_button);
	ci_local_space_button->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("Object")));
	ci_local_space_button->set_toggle_mode(true);
	ci_local_space_button->set_pressed(true);
	ci_local_space_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	ci_local_space_button->connect(SCENE_NAME(toggled), member_callable(*debugger, &GameViewDebugger::set_ci_local_space));
	ci_local_space_button->set_shortcut(ED_GET_SHORTCUT("canvas_item_editor/use_local_space"));
	ci_local_space_button->set_shortcut_context(this);

	// 3D Section

	n3d_bar = heap_new(EditorToolbarGroup);
	main_menu_fc->add_child(n3d_bar);
	n3d_bar->hide();

	n3d_group.instantiate();

	{
		Button *button = _setup_button(CACHED_NAME("ToolSelect"), n3d_group, ED_GET_SHORTCUT("spatial_editor/tool_select"));
		n3d_bar->get_hbox()->add_child(button);
		button->set_pressed(true);
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_n3d_tool).bind(RuntimeEntitySelect::SELECT_MODE_SINGLE));
		n3d_button[RuntimeEntitySelect::SELECT_MODE_SINGLE] = button;
	}
	{
		Button *button = _setup_button(CACHED_NAME("ListSelect"), n3d_group);
		n3d_bar->get_hbox()->add_child(button);
		button->set_tooltip_text(TTRC("Show list of selectable nodes at position clicked."));
		button->connect(SCENE_NAME(pressed), member_callable(*debugger, &GameViewDebugger::set_n3d_tool).bind(RuntimeEntitySelect::SELECT_MODE_LIST));
		n3d_button[RuntimeEntitySelect::SELECT_MODE_LIST] = button;
	}

	n3d_options_menu = heap_new(MenuButton);
	n3d_bar->get_hbox()->add_child(n3d_options_menu);
	n3d_options_menu->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));
	n3d_options_menu->set_flat(false);
	n3d_options_menu->set_theme_type_variation("FlatMenuButtonNoIconTint");
	n3d_options_menu->set_h_size_flags(SIZE_SHRINK_END);
	n3d_options_menu->set_tooltip_text(TTRC("Selection options."));

	PopupMenu *selection_menu = n3d_options_menu->get_popup();
	selection_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameView::_selection_options_menu_id_pressed));
	selection_menu->add_check_item(TTRC("Don't Select Locked Nodes"), SELECTION_AVOID_LOCKED);
	selection_menu->add_check_item(TTRC("Select Group Over Children"), SELECTION_PREFER_GROUP);

	selection_avoid_locked = EditorSettings::get_singleton()->get_project_metadata("game_view", "selection_avoid_locked", false);
	selection_prefer_group = EditorSettings::get_singleton()->get_project_metadata("game_view", "selection_prefer_group", false);
	selection_menu->set_item_checked(selection_menu->get_item_index(SELECTION_AVOID_LOCKED), selection_avoid_locked);
	selection_menu->set_item_checked(selection_menu->get_item_index(SELECTION_PREFER_GROUP), selection_prefer_group);

	debugger->set_selection_avoid_locked(selection_avoid_locked);
	debugger->set_selection_prefer_group(selection_prefer_group);

	embedding_hb = heap_new(HBoxContainer);
	embedding_hb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	embedding_hb->set_alignment(ALIGNMENT_END);
	main_menu_fc->add_child(embedding_hb);

	game_size_label = heap_new(Label());
	embedding_hb->add_child(game_size_label);
	game_hb = EditorToolbarGroup::create(embedding_hb);
	game_size_label->hide();
	// Setting the minimum size prevents the game workspace from resizing indefinitely
	// due to the label size oscillating by a few pixels when the game is in stretch mode
	// and the game workspace is at its minimum size.
	game_size_label->set_custom_minimum_size(Size2(80 * EDSCALE, 0));
	game_size_label->set_h_size_flags(SIZE_EXPAND_FILL);
	game_size_label->set_horizontal_alignment(HorizontalAlignment::HORIZONTAL_ALIGNMENT_RIGHT);
	game_size_label->set_mouse_filter(MouseFilter::MOUSE_FILTER_PASS);

	game_embed_group.instantiate();

	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR] = heap_new(Button);
	game_hb->add_child(game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("EmbedFused")));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_toggle_mode(true);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_button_group(game_embed_group);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_theme_type_variation("FlatMenuButtonNoIconTint");
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_game_embed_mode_pressed).bind(EmbedMode::EMBED_TYPE_EDITOR));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_EDITOR]->set_tooltip_text(TTRC("Run the game embedded in the Game workspace on the next run."));

	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING] = heap_new(Button);
	game_hb->add_child(game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("EmbedFloating")));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_toggle_mode(true);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_button_group(game_embed_group);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_theme_type_variation("FlatMenuButtonNoIconTint");
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_game_embed_mode_pressed).bind(EmbedMode::EMBED_TYPE_FLOATING));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_FLOATING]->set_tooltip_text(TTRC("Run the game in a floating window with the toolbar on the next run."));

	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED] = heap_new(Button);
	game_hb->add_child(game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("EmbedDisabled")));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_toggle_mode(true);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_button_group(game_embed_group);
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_theme_type_variation("FlatMenuButtonNoIconTint");
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->connect(SCENE_NAME(pressed), member_callable(this, &GameView::_game_embed_mode_pressed).bind(EmbedMode::EMBED_TYPE_DISABLED));
	game_embed_mode_button[EmbedMode::EMBED_TYPE_DISABLED]->set_tooltip_text(TTRC("Run the game in a floating window without the toolbar on the next run."));

	game_window_options_menu = heap_new(MenuButton);
	game_hb->add_child(game_window_options_menu);
	game_window_options_menu->set_button_icon(EditorIconManager::get_icon(CACHED_NAME("GuiDropdown")));
	game_window_options_menu->set_flat(false);
	game_window_options_menu->set_theme_type_variation("FlatMenuButtonNoIconTint");
	game_window_options_menu->set_h_size_flags(SIZE_SHRINK_END);
	game_window_options_menu->set_tooltip_text(TTRC("Game window options."));

	menu = game_window_options_menu->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &GameView::_game_window_options_menu_menu_id_pressed));
	menu->add_separator(TTRC("Embedded Window Sizing"));
	menu->add_radio_check_item(TTRC("Fixed Size"), WINDOW_SIZE_MODE_FIXED);
	menu->set_item_tooltip(menu->get_item_index(WINDOW_SIZE_MODE_FIXED), TTRC("Embedded game size is based on project settings.\nThe 'Keep Aspect' mode is used when the Game workspace is smaller than the desired size."));
	menu->add_radio_check_item(TTRC("Keep Aspect Ratio"), WINDOW_SIZE_MODE_KEEP_ASPECT);
	menu->set_item_tooltip(menu->get_item_index(WINDOW_SIZE_MODE_KEEP_ASPECT), TTRC("Keep the aspect ratio of the embedded game."));
	menu->add_radio_check_item(TTRC("Stretch to Fit"), WINDOW_SIZE_MODE_STRETCH);
	menu->set_item_tooltip(menu->get_item_index(WINDOW_SIZE_MODE_STRETCH), TTRC("Embedded game size stretches to fit the Game workspace."));

	panel = heap_new(Panel);
	add_child(panel);
	panel->set_theme_type_variation("GamePanel");
	panel->set_v_size_flags(SIZE_EXPAND_FILL);

	panel->add_child(embedded_process);
	embedded_process->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	embedded_process->connect("embedding_failed", member_callable(this, &GameView::_embedding_failed));
	embedded_process->connect("embedding_completed", member_callable(this, &GameView::_embedding_completed));
	embedded_process->connect("embedded_process_focused", member_callable(this, &GameView::_embedded_process_focused));
	embedded_process->set_custom_minimum_size(Size2i(100, 100));

	MarginContainer *state_container = heap_new(MarginContainer);
	state_container->add_theme_constant_override("margin_left", 8 * EDSCALE);
	state_container->add_theme_constant_override("margin_right", 8 * EDSCALE);
	state_container->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
#ifdef MACOS_ENABLED
	state_container->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
#endif

	panel->add_child(state_container);
	state_label = heap_new(Label());
	state_container->add_child(state_label);
	state_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	state_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	state_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	state_label->set_anchors_and_offsets_preset(PRESET_FULL_RECT);

	_camera_override_menu_id_pressed(EditorSettings::get_singleton()->get_project_metadata("game_view", "camera_override_mode", 0));
	_update_debugger_buttons();

	in_debugger->connect("session_started", member_callable(this, &GameView::_sessions_changed));
	in_debugger->connect("session_stopped", member_callable(this, &GameView::_sessions_changed));
	in_debugger->connect("setup_complete", member_callable(this, &GameView::_setup_complete));
	in_debugger->connect("game_window_size_received", member_callable(this, &GameView::_game_window_size_received));
	in_debugger->connect("hdr_state_received", member_callable(this, &GameView::_hdr_state_received));

	in_wrapper->set_override_close_request(true);
	in_wrapper->connect("window_close_requested", member_callable(this, &GameView::_window_close_request));
	in_wrapper->connect("window_size_changed", member_callable(this, &GameView::_update_floating_window_settings));

	EditorDebuggerNode::get_singleton()->connect("breaked", member_callable(this, &GameView::_debugger_breaked));

	EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &GameView::_feature_profile_changed));
}

///////

#ifndef ANDROID_ENABLED
void GameViewPluginBase::set_window_layout(Ref<ConfigFile> in_layout) {
	game_view->set_window_layout(in_layout);
}

void GameViewPluginBase::get_window_layout(Ref<ConfigFile> in_layout) {
	game_view->get_window_layout(in_layout);
}

void GameViewPluginBase::setup(Ref<GameViewDebugger> in_debugger, EmbeddedProcessBase *in_embedded_process) {
	debugger = in_debugger;

	window_wrapper = heap_new(WindowWrapper);
	window_wrapper->set_margins_enabled(true);

	game_view = heap_new(GameView(debugger, in_embedded_process, window_wrapper));
	game_view->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	window_wrapper->set_wrapped_control(game_view, nullptr);

	EditorDock *game_dock = GameView::get_dock();
	game_dock->add_child(window_wrapper);
	game_dock->connect(SCENE_NAME(visibility_changed), member_callable(this, &GameViewPluginBase::_dock_visibility_changed).bind(game_dock));
	_create_empty_info_label(TTRC("The Game dock is embedded in a floating window and is not available here."));
	empty_dock_info->hide();

	EditorDockManager::get_singleton()->add_dock(GameView::get_dock());
	window_wrapper->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	window_wrapper->connect("window_visibility_changed", member_callable(this, &GameViewPlugin::_window_visibility_changed));
}

#endif // ANDROID_ENABLED

void GameViewPluginBase::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
#ifndef ANDROID_ENABLED
			window_wrapper->set_window_title(vformat(TTR("%s - Orblit Engine"), TTR("Game Workspace")));
#endif
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			add_debugger_plugin(debugger);
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			remove_debugger_plugin(debugger);
		} break;
	}
}

void GameViewPluginBase::register_members() {
#ifdef ANDROID_ENABLED
	ADD_SIGNAL(MethodInfo("show_android_game_dock"));
#endif
}

void GameViewPluginBase::_window_visibility_changed(bool in_visible) {
	empty_dock_info->set_visible(in_visible);
	_focus_another_editor();
}

void GameViewPluginBase::_create_empty_info_label(const String &in_message) {
	empty_dock_info = heap_new(Label(in_message));
	empty_dock_info->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty_dock_info->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty_dock_info->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	GameView::get_dock()->add_child(empty_dock_info);
}

void GameViewPluginBase::_focus_another_editor() {
	DockTabContainer *main_screen = EditorNode::get_editor_main_screen();
	EditorDock *game_dock = GameView::get_dock();

	if (main_screen->get_current_tab_control() != game_dock) {
		// Already showing different screen, so nothing to do.
		return;
	}
	EditorDock *prev_dock = main_screen->get_dock(main_screen->get_previous_tab());
	if (prev_dock && prev_dock != game_dock && prev_dock->is_dock_open()) {
		EditorDockManager::get_singleton()->force_focus_dock(prev_dock);
		return;
	}
	// The above switch can still fail when a tab is closed. Try to open the first tab that isn't Game.
	for (int i = 0; i < main_screen->get_tab_count(); i++) {
		if (main_screen->get_dock(i) != game_dock) {
			EditorDockManager::get_singleton()->force_focus_dock(main_screen->get_dock(i));
			break;
		}
	}
}

void GameViewPluginBase::_dock_visibility_changed(EditorDock *in_dock) {
	if (!in_dock->is_visible_in_stage()) {
		return;
	}
	if (window_wrapper) {
		if (EditorRunBar::get_singleton()->is_playing() && window_wrapper->get_window_enabled()) {
			_focus_another_editor();
			window_wrapper->grab_window_focus();
		}
	} else {
		_focus_another_editor();
	}
}

bool GameViewPluginBase::_is_window_wrapper_enabled() const {
#ifdef ANDROID_ENABLED
	return true;
#else
	return window_wrapper->get_window_enabled();
#endif // ANDROID_ENABLED
}

GameViewPluginBase::GameViewPluginBase() {
#ifdef ANDROID_ENABLED
	debugger.instantiate();
#endif
}

GameViewPlugin::GameViewPlugin() {
#ifndef ANDROID_ENABLED
	Ref<GameViewDebugger> game_view_debugger;
	game_view_debugger.instantiate();
	EmbeddedProcess *embedded_process = heap_new(EmbeddedProcess);
	setup(game_view_debugger, embedded_process);
#else
	setup_android();
#endif
}

#ifdef ANDROID_ENABLED
void GameViewPluginBase::setup_android() {
	EditorDock *game_dock = heap_new(EditorDock);
	game_dock->set_name(TTRC("Game"));
	game_dock->set_icon_name("Game");
	game_dock->set_available_layouts(EditorDock::DOCK_LAYOUT_MAIN_SCREEN);
	game_dock->set_default_slot(EditorDock::DOCK_SLOT_MAIN_SCREEN);
	game_dock->set_dock_shortcut(ED_GET_SHORTCUT("editor/editor_game"));
	GameView::dock_singleton = game_dock;
	EditorDockManager::get_singleton()->add_dock(game_dock);
	game_dock->connect(SCENE_NAME(visibility_changed), member_callable(this, &GameViewPluginBase::_dock_visibility_changed).bind(game_dock));

	// Add a button to invoke the Android Game dock.
	Button *show_game_dock = heap_new(Button(TTRC("Tap to show Game dock")));
	show_game_dock->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	show_game_dock->connect(SCENE_NAME(pressed), member_callable(this, &GameViewPluginBase::_on_show_game_dock));
	GameView::get_dock()->add_child(show_game_dock);
}

void GameViewPluginBase::_on_show_game_dock() {
	emit_signal(CACHED_NAME("show_android_game_dock"));
}
#endif
