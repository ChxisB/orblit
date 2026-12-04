/**************************************************************************/
/*  embedded_game_view_plugin.mm                                          */

#include "embedded_game_view_plugin.h"

#include "embedded_process_macos.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/widgets/window_wrapper.h"
#include "scene/stage/window.h"
#include "systems/display/display_system.h"

HashMap<String, GameViewDebuggerMacOS::ParseMessageFunc> GameViewDebuggerMacOS::parse_message_handlers;

bool GameViewDebuggerMacOS::_msg_set_context_id(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "set_context_id: invalid number of arguments.");

	embedded_process->set_context_id(in_args[0]);
	return true;
}

bool GameViewDebuggerMacOS::_msg_cursor_set_shape(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "cursor_set_shape: invalid number of arguments.");

	Control::CursorShape shape = Control::CursorShape(in_args[0]);
	embedded_process->get_layer_host()->set_default_cursor_shape(static_cast<Control::CursorShape>(shape));

	return true;
}

bool GameViewDebuggerMacOS::_msg_cursor_set_custom_image(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 3, false, "cursor_set_custom_image: invalid number of arguments.");

	Ref<Image> image;
	image.instantiate();
	PackedByteArray cursor_data = in_args[0];
	if (!cursor_data.is_empty()) {
		image->load_png_from_buffer(cursor_data);
	}
	DisplaySystemEnums::CursorShape shape = DisplaySystemEnums::CursorShape(in_args[1]);
	Vector2 hotspot = in_args[2];

	embedded_process->get_layer_host()->cursor_set_custom_image(image, shape, hotspot);

	return true;
}

bool GameViewDebuggerMacOS::_msg_mouse_set_mode(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "mouse_set_mode: invalid number of arguments.");

	DisplaySystemEnums::MouseMode mode = DisplaySystemEnums::MouseMode(in_args[0]);
	embedded_process->mouse_set_mode(mode);

	return true;
}

bool GameViewDebuggerMacOS::_msg_window_set_ime_active(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "window_set_ime_active: invalid number of arguments.");

	bool active = in_args[0];
	DisplaySystemEnums::WindowID wid = embedded_process->get_window()->get_window_id();
	DisplaySystem::get_singleton()->window_set_ime_active(active, wid);
	return true;
}

bool GameViewDebuggerMacOS::_msg_window_set_ime_position(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "window_set_ime_position: invalid number of arguments.");

	Point2i pos = in_args[0];
	Point2i xpos = embedded_process->get_layer_host()->get_global_transform_with_canvas().xform(pos);
	DisplaySystemEnums::WindowID wid = embedded_process->get_window()->get_window_id();
	DisplaySystem::get_singleton()->window_set_ime_position(xpos, wid);
	return true;
}

bool GameViewDebuggerMacOS::_msg_joy_start(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 3, false, "joy_start: invalid number of arguments.");

	int joy_id = in_args[0];
	float duration = in_args[1];
	Vector2 strength = in_args[2];
	Input::get_singleton()->start_joy_vibration(joy_id, strength.x, strength.y, duration);
	return true;
}

bool GameViewDebuggerMacOS::_msg_joy_stop(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "joy_stop: invalid number of arguments.");

	int joy_id = in_args[0];
	Input::get_singleton()->stop_joy_vibration(joy_id);
	return true;
}

bool GameViewDebuggerMacOS::_msg_warp_mouse(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, false, "warp_mouse: invalid number of arguments.");

	// Position arrives in points; convert to editor pixels.
	Vector2i pos = in_args[0];
	float scale = DisplaySystem::get_singleton()->screen_get_max_scale();
	embedded_process->get_layer_host()->warp_mouse(Vector2i(Vector2(pos) * scale));
	return true;
}

bool GameViewDebuggerMacOS::_msg_alert(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 2, false, "alert: invalid number of arguments.");

	OS::get_singleton()->alert(in_args[0], in_args[1]);
	return true;
}

void GameViewDebuggerMacOS::_init_capture_message_handlers() {
	parse_message_handlers["game_view:set_context_id"] = &GameViewDebuggerMacOS::_msg_set_context_id;
	parse_message_handlers["game_view:cursor_set_shape"] = &GameViewDebuggerMacOS::_msg_cursor_set_shape;
	parse_message_handlers["game_view:cursor_set_custom_image"] = &GameViewDebuggerMacOS::_msg_cursor_set_custom_image;
	parse_message_handlers["game_view:mouse_set_mode"] = &GameViewDebuggerMacOS::_msg_mouse_set_mode;
	parse_message_handlers["game_view:window_set_ime_active"] = &GameViewDebuggerMacOS::_msg_window_set_ime_active;
	parse_message_handlers["game_view:window_set_ime_position"] = &GameViewDebuggerMacOS::_msg_window_set_ime_position;
	parse_message_handlers["game_view:warp_mouse"] = &GameViewDebuggerMacOS::_msg_warp_mouse;
	parse_message_handlers["game_view:alert"] = &GameViewDebuggerMacOS::_msg_alert;
}

bool GameViewDebuggerMacOS::capture(const String &in_message, const Array &in_data_arg, int in_session_arg) {
	Ref<EditorDebuggerSession> session = get_session(in_session_arg);
	RETURN_VALUE_IF(session.is_null(), true);

	ParseMessageFunc *fn_ptr = parse_message_handlers.getptr(in_message);
	if (fn_ptr) {
		return (this->**fn_ptr)(in_data_arg);
	} else {
		return GameViewDebugger::capture(in_message, in_data_arg, in_session_arg);
	}

	return true;
}

GameViewDebuggerMacOS::GameViewDebuggerMacOS(EmbeddedProcessMacOS *in_embedded_process) :
		embedded_process(in_embedded_process) {
	if (parse_message_handlers.is_empty()) {
		_init_capture_message_handlers();
	}
}

GameViewPluginMacOS::GameViewPluginMacOS() {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}

	EmbeddedProcessMacOS *embedded_process = heap_new(EmbeddedProcessMacOS);

	Ref<GameViewDebuggerMacOS> debugger;
	debugger.instantiate(embedded_process);

	setup(debugger, embedded_process);
}

extern "C" GameViewPluginBase *get_game_view_plugin() {
	return heap_new(GameViewPluginMacOS);
}
