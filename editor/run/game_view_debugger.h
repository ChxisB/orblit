/**************************************************************************/
/*  game_view_debugger.h                                                  */

#pragma once

#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/editor_debugger_plugin.h"
#include "editor/run/game_view_feature_gate.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/debugger/runtime_entity_select.h"

// Talks to the running game on behalf of the Game view.
class GameViewDebugger : public EditorDebuggerPlugin {
	ORBLIT_CLASS(GameViewDebugger, EditorDebuggerPlugin);

	// What the toolbar last asked for. A game that starts later is told all of it.
	struct RuntimeState {
		int node_type = RuntimeEntitySelect::NODE_TYPE_NONE;
		bool selection_visible = true;
		int ci_tool = CanvasItemManipulator::TOOL_SELECT;
		// An int on purpose. A new session is sent a number, a live toggle a bool.
		int ci_local_space = true;
		int n3d_tool = RuntimeEntitySelect::SELECT_MODE_SINGLE;
		bool mute_audio = false;
		bool selection_avoid_locked = false;
		bool selection_prefer_group = false;
	};

	struct PendingScreenshot {
		Callable callback;
		Rect2i rect;
	};

	Vector<Ref<EditorDebuggerSession>> sessions;
	GameViewFeatureGate feature_gate;
	RuntimeState state;
	EditorDebuggerNode::CameraOverride camera_override_mode = EditorDebuggerNode::OVERRIDE_INGAME;
	int64_t next_screenshot_id = 0;
	HashMap<uint64_t, PendingScreenshot> pending_screenshots;

	void _broadcast(const String &in_message, const Array &in_args = Array());

	void _session_started(Ref<EditorDebuggerSession> in_session);
	void _session_stopped();
	void _feature_profile_changed();

	bool _msg_get_screenshot(const Array &in_args);
	bool _msg_show_toaster(const Array &in_args);
	bool _msg_open_scene(const Array &in_args);

protected:
	static void register_members();

public:
	virtual bool capture(const String &in_message, const Array &in_data_arg, int in_session_arg) override;
	virtual bool has_capture(const String &in_capture) const override;
	virtual void setup_session(int in_session_id) override;

	bool add_screenshot_callback(const Callable &in_callback, const Rect2i &in_rect);

	void window_request_size();
	void hdr_output_request_state();
	void toggle_hdr_output_requested();
	void report_window_focused(bool in_focused);

	void set_suspend(bool in_enabled);
	void next_frame();
	void set_time_scale(double in_scale);
	void reset_time_scale();
	void set_debug_mute_audio(bool in_enabled);

	void set_node_type(int in_type);
	void set_selection_visible(bool in_visible);
	void set_selection_avoid_locked(bool in_enabled);
	void set_selection_prefer_group(bool in_enabled);

	void set_ci_tool(int in_tool);
	void set_ci_local_space(bool in_enabled);
	void set_n3d_tool(int in_tool);
	// FIXME: This is present only for Android, and the code that uses it needs to be updated.
	void set_select_mode(int in_mode) {}

	void set_camera_override(bool in_enabled);
	void set_camera_manipulate_mode(EditorDebuggerNode::CameraOverride in_mode);
	void reset_camera_2d_position();
	void reset_camera_3d_position();

	GameViewDebugger();
};
