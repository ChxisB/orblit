/**************************************************************************/
/*  game_view_debugger.cpp                                                */

#include "game_view_debugger.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/run/game_view_session_setup.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_toaster.h"

void GameViewDebugger::_broadcast(const String &in_message, const Array &in_args) {
	for (Ref<EditorDebuggerSession> &session : sessions) {
		if (session->is_active()) {
			session->send_message(in_message, in_args);
		}
	}
}

void GameViewDebugger::_session_started(Ref<EditorDebuggerSession> in_session) {
	const bool native = EditorRunBar::get_singleton()->is_running_natively();

	// The game reads these in order, so the setup goes first and the view last.
	in_session->send_message("scene:runtime_node_select_setup", { GameViewSessionSetup::runtime_select_settings(native) });
	in_session->send_message("scene:runtime_node_select_set_node_type", { state.node_type });
	in_session->send_message("scene:runtime_node_select_set_selection_visible", { state.selection_visible });
	in_session->send_message("scene:runtime_node_select_set_ci_tool", { state.ci_tool, false });
	if (!native) {
		in_session->send_message("scene:runtime_node_select_set_ci_local_space", { state.ci_local_space });
	}
	in_session->send_message("scene:runtime_node_select_set_n3d_tool", { state.n3d_tool });
	in_session->send_message("scene:runtime_node_select_set_avoid_locked", { state.selection_avoid_locked });
	in_session->send_message("scene:runtime_node_select_set_prefer_group", { state.selection_prefer_group });
	in_session->send_message("scene:debug_mute_audio", { state.mute_audio });
	in_session->send_message("scene:setup_embedded_shortcuts", { GameViewSessionSetup::embedded_shortcuts(native) });
	in_session->send_message("scene:setup_game_view", Array());

	emit_signal(CACHED_NAME("session_started"));
}

void GameViewDebugger::_session_stopped() {
	if (!feature_gate.hears_stop()) {
		return;
	}
	feature_gate.settle();
	emit_signal(CACHED_NAME("session_stopped"));
}

void GameViewDebugger::_feature_profile_changed() {
	feature_gate.refresh();
}

void GameViewDebugger::setup_session(int in_session_id) {
	Ref<EditorDebuggerSession> session = get_session(in_session_id);
	RETURN_IF(session.is_null());

	sessions.append(session);

	session->connect("started", member_callable(this, &GameViewDebugger::_session_started).bind(session));
	session->connect("stopped", member_callable(this, &GameViewDebugger::_session_stopped));
}

bool GameViewDebugger::add_screenshot_callback(const Callable &in_callback, const Rect2i &in_rect) {
	bool requested = false;
	for (Ref<EditorDebuggerSession> &session : sessions) {
		if (!session->is_active()) {
			continue;
		}
		pending_screenshots[next_screenshot_id] = { in_callback, in_rect };
		session->send_message("scene:rq_screenshot", { next_screenshot_id });
		next_screenshot_id++;
		requested = true;
	}
	return requested;
}

bool GameViewDebugger::_msg_get_screenshot(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 4, false, "get_screenshot: invalid number of arguments");

	const int64_t id = in_args[0];
	const int64_t width = in_args[1];
	const int64_t height = in_args[2];
	const String &path = in_args[3];

	const PendingScreenshot *found = pending_screenshots.getptr(id);
	if (found) {
		// A copy, because the callback may ask for another screenshot and grow the map.
		const PendingScreenshot pending = *found;
		if (pending.callback.is_valid()) {
			pending.callback.call(width, height, path, pending.rect);
		}
		pending_screenshots.erase(id);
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
	// Without a session there is nothing to answer, so the message counts as handled.
	RETURN_VALUE_IF(get_session(in_session_arg).is_null(), true);

	if (in_message == "game_view:get_screenshot") {
		return _msg_get_screenshot(in_data_arg);
	}
	if (in_message == "game_view:show_toaster") {
		return _msg_show_toaster(in_data_arg);
	}
	if (in_message == "game_view:open_scene") {
		return _msg_open_scene(in_data_arg);
	}
	if (in_message == "game_view:setup_complete") {
		emit_signal(CACHED_NAME("setup_complete"));
		return true;
	}
	if (in_message == "game_view:window_size") {
		emit_signal(CACHED_NAME("game_window_size_received"), in_data_arg);
		return true;
	}
	if (in_message == "game_view:hdr_state") {
		emit_signal(CACHED_NAME("hdr_state_received"), in_data_arg);
		return true;
	}
	PRINT_WARNING("GameViewDebugger unknown message: " + in_message);
	return false;
}

bool GameViewDebugger::has_capture(const String &in_capture) const {
	return in_capture == "game_view";
}

void GameViewDebugger::window_request_size() {
	_broadcast("scene:window_request_size");
}

void GameViewDebugger::hdr_output_request_state() {
	_broadcast("scene:hdr_output_request_state");
}

void GameViewDebugger::toggle_hdr_output_requested() {
	_broadcast("scene:hdr_output_toggle_requested");
	hdr_output_request_state();
}

void GameViewDebugger::report_window_focused(bool in_focused) {
	_broadcast("scene:report_window_focused", { in_focused });
}

void GameViewDebugger::set_suspend(bool in_enabled) {
	_broadcast("scene:suspend_changed", { in_enabled });
}

void GameViewDebugger::next_frame() {
	_broadcast("scene:next_frame");
}

void GameViewDebugger::set_time_scale(double in_scale) {
	_broadcast("scene:speed_changed", { in_scale });
}

void GameViewDebugger::reset_time_scale() {
	set_time_scale(1.0);
}

void GameViewDebugger::set_debug_mute_audio(bool in_enabled) {
	state.mute_audio = in_enabled;
	EditorDebuggerNode::get_singleton()->set_debug_mute_audio(in_enabled);
}

void GameViewDebugger::set_node_type(int in_type) {
	state.node_type = in_type;
	_broadcast("scene:runtime_node_select_set_node_type", { in_type });
}

void GameViewDebugger::set_selection_visible(bool in_visible) {
	state.selection_visible = in_visible;
	_broadcast("scene:runtime_node_select_set_selection_visible", { in_visible });
}

void GameViewDebugger::set_selection_avoid_locked(bool in_enabled) {
	state.selection_avoid_locked = in_enabled;
	_broadcast("scene:runtime_node_select_set_avoid_locked", { in_enabled });
}

void GameViewDebugger::set_selection_prefer_group(bool in_enabled) {
	state.selection_prefer_group = in_enabled;
	_broadcast("scene:runtime_node_select_set_prefer_group", { in_enabled });
}

void GameViewDebugger::set_ci_tool(int in_tool) {
	state.ci_tool = in_tool;
	_broadcast("scene:runtime_node_select_set_ci_tool", { in_tool, Input::get_singleton()->is_key_pressed(Key::SHIFT) });
}

void GameViewDebugger::set_ci_local_space(bool in_enabled) {
	state.ci_local_space = in_enabled;
	_broadcast("scene:runtime_node_select_set_ci_local_space", { in_enabled });
}

void GameViewDebugger::set_n3d_tool(int in_tool) {
	state.n3d_tool = in_tool;
	_broadcast("scene:runtime_node_select_set_n3d_tool", { in_tool });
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

void GameViewDebugger::reset_camera_2d_position() {
	_broadcast("scene:runtime_node_select_reset_camera_2d");
}

void GameViewDebugger::reset_camera_3d_position() {
	_broadcast("scene:runtime_node_select_reset_camera_3d");
}

void GameViewDebugger::register_members() {
	ADD_SIGNAL(MethodInfo("session_started"));
	ADD_SIGNAL(MethodInfo("session_stopped"));
	ADD_SIGNAL(MethodInfo("setup_complete"));
	ADD_SIGNAL(MethodInfo("game_window_size_received", PropertyInfo(Variant::VECTOR2I, "size")));
	ADD_SIGNAL(MethodInfo("hdr_state_received", PropertyInfo(Variant::ARRAY, "hdr_state")));
}

GameViewDebugger::GameViewDebugger() {
	EditorFeatureProfileManager::get_singleton()->connect("current_feature_profile_changed", member_callable(this, &GameViewDebugger::_feature_profile_changed));

	ED_SHORTCUT("editor/suspend_resume_embedded_project", TTRC("Suspend/Resume Embedded Game"), Key::F9);
	ED_SHORTCUT_OVERRIDE("editor/suspend_resume_embedded_project", "macos", KeyModifierMask::META | KeyModifierMask::SHIFT | Key::B);
	ED_SHORTCUT("editor/next_frame_embedded_project", TTRC("Next Frame"), Key::F10);
}
