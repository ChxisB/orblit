/**************************************************************************/
/*  embedded_debugger.mm                                                  */

#include "embedded_debugger.h"

#include "display_system_macos_embedded.h"

#include "core/debugger/engine_debugger.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/input_event_codec.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"

#ifdef DEBUG_ENABLED
HashMap<String, EmbeddedDebugger::ParseMessageFunc> EmbeddedDebugger::parse_message_handlers;
#endif

EmbeddedDebugger::EmbeddedDebugger(DisplaySystemMacOSEmbedded *in_ds) {
	singleton = this;

#ifdef DEBUG_ENABLED
	ds = in_ds;
	if (parse_message_handlers.is_empty()) {
		_init_parse_message_handlers();
	}
	EngineDebugger::register_message_capture("embed", EngineDebugger::Capture(this, EmbeddedDebugger::parse_message));
#endif
}

EmbeddedDebugger::~EmbeddedDebugger() {
	singleton = nullptr;
}

void EmbeddedDebugger::initialize(DisplaySystemMacOSEmbedded *in_ds) {
	if (EngineDebugger::is_active()) {
		heap_new(EmbeddedDebugger(in_ds));
	}
}

void EmbeddedDebugger::deinitialize() {
	heap_delete(singleton);
}

#ifdef DEBUG_ENABLED
void EmbeddedDebugger::_init_parse_message_handlers() {
	parse_message_handlers["window_size"] = &EmbeddedDebugger::_msg_window_size;
	parse_message_handlers["mouse_set_mode"] = &EmbeddedDebugger::_msg_mouse_set_mode;
	parse_message_handlers["event"] = &EmbeddedDebugger::_msg_event;
	parse_message_handlers["win_event"] = &EmbeddedDebugger::_msg_win_event;
	parse_message_handlers["notification"] = &EmbeddedDebugger::_msg_notification;
	parse_message_handlers["ime_update"] = &EmbeddedDebugger::_msg_ime_update;
	parse_message_handlers["ds_state"] = &EmbeddedDebugger::_msg_ds_state;
}

Error EmbeddedDebugger::_msg_window_size(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'window_size' message.");
	Size2i size = in_args[0];
	ds->_window_set_size(size);
	return OK;
}

Error EmbeddedDebugger::_msg_mouse_set_mode(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'mouse_set_mode' message.");
	DisplaySystemEnums::MouseMode mode = in_args[0];
	ds->mouse_set_mode(mode);
	return OK;
}

Error EmbeddedDebugger::_msg_event(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'event' message.");
	Input *input = Input::get_singleton();
	if (!input) {
		// Ignore if we've received an event before the process has initialized.
		return OK;
	}

	PackedByteArray data = in_args[0];
	Ref<InputEvent> event;
	decode_input_event(data, event);

	// Events arrive in points (normalized by the editor). Scale to the
	// game's pixel coordinate space.
	float scale = ds->screen_get_max_scale();

	{
		Ref<InputEventMouse> e = event;
		if (e.is_valid()) {
			e->set_position(e->get_position() * scale);
			e->set_global_position(e->get_global_position() * scale);
			Ref<InputEventMouseMotion> mm = e;
			if (mm.is_valid()) {
				mm->set_relative(mm->get_relative() * scale);
			}
			input->set_mouse_position(e->get_position());
		}
	}

	{
		Ref<InputEventMagnifyGesture> e = event;
		if (e.is_valid()) {
			e->set_position(e->get_position() * scale);
			input->set_mouse_position(e->get_position());
		}
	}

	{
		Ref<InputEventPanGesture> e = event;
		if (e.is_valid()) {
			e->set_position(e->get_position() * scale);
			input->set_mouse_position(e->get_position());
		}
	}

	if (event.is_valid()) {
		input->parse_input_event(event);
	}

	return OK;
}

Error EmbeddedDebugger::_msg_win_event(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'win_event' message.");
	DisplaySystemEnums::WindowEvent win_event = in_args[0];
	ds->send_window_event_by_id(win_event, DisplaySystemEnums::MAIN_WINDOW_ID);
	if (win_event == DisplaySystemEnums::WindowEvent::WINDOW_EVENT_MOUSE_EXIT) {
		Input::get_singleton()->release_pressed_events();
	}
	return OK;
}

Error EmbeddedDebugger::_msg_ime_update(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 2, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'ime_update' message.");
	String ime_text = in_args[0];
	Vector2i ime_selection = in_args[1];
	ds->update_im_text(ime_selection, ime_text);
	return OK;
}

Error EmbeddedDebugger::_msg_notification(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'notification' message.");
	int notification = in_args[0];
	if (OS::get_singleton()->get_main_loop()) {
		OS::get_singleton()->get_main_loop()->notification(notification);
	}
	return OK;
}

Error EmbeddedDebugger::_msg_ds_state(const Array &in_args) {
	RETURN_VALUE_IF_MSG(in_args.size() != 1, ERR_INVALID_PARAMETER, "Invalid number of arguments for 'ds_state' message.");
	PackedByteArray data = in_args[0];
	DisplaySystemMacOSEmbeddedState state;
	state.deserialize(data);
	ds->set_state(state);
	return OK;
}

Error EmbeddedDebugger::parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	EmbeddedDebugger *self = static_cast<EmbeddedDebugger *>(in_user);
	out_captured = true;

	ParseMessageFunc *fn_ptr = parse_message_handlers.getptr(in_msg_arg);
	if (fn_ptr) {
		return (self->**fn_ptr)(in_args);
	} else {
		// Any other messages with this prefix should be ignored.
		PRINT_WARNING("Unknown message: " + in_msg_arg);
		return ERR_SKIP;
	}
}
#endif
