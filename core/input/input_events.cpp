/**************************************************************************/
/*  input_events.cpp                                                      */

// What happens to an input event once it reaches the main thread.
#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/os/os.h"

#ifdef DEV_ENABLED
#include "core/os/thread.h"
#endif

void Input::VelocityTrack::update(const Vector2 &in_delta_p, const Vector2 &in_screen_delta_p) {
	const uint64_t tick = OS::get_singleton()->get_ticks_usec();
	const uint32_t elapsed = tick - last_tick;
	const float seconds = elapsed / 1000000.0;
	last_tick = tick;

	// After a long pause the old movement says nothing about the speed now.
	if (seconds > max_ref_frame) {
		velocity = Vector2();
		screen_velocity = Vector2();
		accum = in_delta_p;
		screen_accum = in_screen_delta_p;
		accum_t = 0;
		return;
	}

	accum += in_delta_p;
	screen_accum += in_screen_delta_p;
	accum_t += seconds;
	if (accum_t < min_ref_frame) {
		return; // Too short a time to measure.
	}
	velocity = accum / accum_t;
	screen_velocity = screen_accum / accum_t;
	accum = Vector2();
	screen_accum = Vector2();
	accum_t = 0;
}

void Input::VelocityTrack::reset() {
	last_tick = OS::get_singleton()->get_ticks_usec();
	velocity = Vector2();
	screen_velocity = Vector2();
	accum = Vector2();
	screen_accum = Vector2();
	accum_t = 0;
}

Input::VelocityTrack::VelocityTrack() {
	reset();
}

static void _set_held(RBSet<Key> &io_keys, Key in_key, bool in_held) {
	if (in_key == Key::NONE) {
		return;
	}
	if (in_held) {
		io_keys.insert(in_key);
	} else {
		io_keys.erase(in_key);
	}
}

void Input::_track_keys(const InputEventKey &in_key) {
	if (in_key.is_echo()) {
		return;
	}
	_set_held(keys_pressed, in_key.get_keycode(), in_key.is_pressed());
	_set_held(physical_keys_pressed, in_key.get_physical_keycode(), in_key.is_pressed());
	_set_held(key_label_pressed, in_key.get_key_label(), in_key.is_pressed());
}

// Hands an event to the game. The lock is let go so the game can call back in.
void Input::_dispatch(const Ref<InputEvent> &in_event) {
	if (!event_dispatch_function) {
		return;
	}
	_THREAD_SAFE_UNLOCK_
	event_dispatch_function(in_event);
	_THREAD_SAFE_LOCK_
}

void Input::_handle_mouse_button(const Ref<InputEventMouseButton> &in_button, bool in_is_emulated) {
	if (in_button->is_pressed()) {
		mouse_button_mask.set_flag(mouse_button_to_mask(in_button->get_button_index()));
	} else {
		mouse_button_mask.clear_flag(mouse_button_to_mask(in_button->get_button_index()));
	}
	mouse_pos = in_button->get_global_position();

	if (!event_dispatch_function || !emulate_touch_from_mouse || in_is_emulated || in_button->get_button_index() != MouseButton::LEFT) {
		return;
	}
	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	touch->set_pressed(in_button->is_pressed());
	touch->set_canceled(in_button->is_canceled());
	touch->set_position(in_button->get_position());
	touch->set_double_tap(in_button->is_double_click());
	touch->set_window_id(in_button->get_window_id());
	touch->set_device(InputEvent::DEVICE_ID_EMULATION);
	_dispatch(touch);
}

void Input::_handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, bool in_is_emulated) {
	const Point2 position = in_motion->get_global_position();
	mouse_pos = position;
	mouse_velocity_track.update(in_motion->get_relative(), in_motion->get_relative_screen_position());

	if (!event_dispatch_function || !emulate_touch_from_mouse || in_is_emulated || !in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		return;
	}
	Ref<InputEventScreenDrag> drag;
	drag.instantiate();
	drag->set_position(position);
	drag->set_relative(in_motion->get_relative());
	drag->set_relative_screen_position(in_motion->get_relative_screen_position());
	drag->set_tilt(in_motion->get_tilt());
	drag->set_pen_inverted(in_motion->get_pen_inverted());
	drag->set_pressure(in_motion->get_pressure());
	drag->set_velocity(get_last_mouse_velocity());
	drag->set_screen_velocity(get_last_mouse_screen_velocity());
	drag->set_device(InputEvent::DEVICE_ID_EMULATION);
	_dispatch(drag);
}

// The first finger down drives the mouse until it lifts. Returns true when this
// touch is that finger.
bool Input::_try_claim_mouse_finger(int in_index, bool in_pressed) {
	if (in_pressed) {
		if (mouse_from_touch_index != -1) {
			return false;
		}
		mouse_from_touch_index = in_index;
		return true;
	}
	if (in_index != mouse_from_touch_index) {
		return false;
	}
	mouse_from_touch_index = -1;
	return true;
}

// A left button change made up from a touch, where the finger is.
Ref<InputEventMouseButton> Input::_make_touch_mouse_button(const Point2 &in_position, bool in_pressed) const {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_device(InputEvent::DEVICE_ID_EMULATION);
	button->set_position(in_position);
	button->set_global_position(in_position);
	button->set_pressed(in_pressed);
	button->set_button_index(MouseButton::LEFT);
	BitField<MouseButtonMask> mask = mouse_button_mask;
	if (in_pressed) {
		mask.set_flag(MouseButtonMask::LEFT);
	} else {
		mask.clear_flag(MouseButtonMask::LEFT);
	}
	button->set_button_mask(mask);
	return button;
}

void Input::_handle_screen_touch(const Ref<InputEventScreenTouch> &in_touch) {
	if (in_touch->is_pressed()) {
		touch_velocity_track[in_touch->get_index()].reset();
	} else {
		// An OS may never use this index again, so nothing is kept for it.
		touch_velocity_track.erase(in_touch->get_index());
	}

	if (!emulate_mouse_from_touch || !_try_claim_mouse_finger(in_touch->get_index(), in_touch->is_pressed())) {
		return;
	}
	const Ref<InputEventMouseButton> button = _make_touch_mouse_button(in_touch->get_position(), in_touch->is_pressed());
	button->set_canceled(in_touch->is_canceled());
	button->set_double_click(in_touch->is_double_tap());
	button->set_window_id(in_touch->get_window_id());
	_parse_input_event_impl(button, true);
}

void Input::_handle_screen_drag(const Ref<InputEventScreenDrag> &in_drag) {
	VelocityTrack &track = touch_velocity_track[in_drag->get_index()];
	track.update(in_drag->get_relative(), in_drag->get_relative_screen_position());
	in_drag->set_velocity(track.velocity);
	in_drag->set_screen_velocity(track.screen_velocity);

	if (!emulate_mouse_from_touch || in_drag->get_index() != mouse_from_touch_index) {
		return;
	}
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_device(InputEvent::DEVICE_ID_EMULATION);
	motion->set_tilt(in_drag->get_tilt());
	motion->set_pen_inverted(in_drag->get_pen_inverted());
	motion->set_pressure(in_drag->get_pressure());
	motion->set_position(in_drag->get_position());
	motion->set_global_position(in_drag->get_position());
	motion->set_relative(in_drag->get_relative());
	motion->set_relative_screen_position(in_drag->get_relative_screen_position());
	motion->set_velocity(in_drag->get_velocity());
	motion->set_screen_velocity(in_drag->get_screen_velocity());
	motion->set_button_mask(mouse_button_mask);
	motion->set_window_id(in_drag->get_window_id());
	_parse_input_event_impl(motion, true);
}

void Input::_apply_to_action(const Ref<InputEvent> &in_event, const StringName &in_action, int in_slot) {
	const bool is_pressed = in_event->is_action_pressed(in_action, true);
	ActionState &state = action_states[in_action];
	ActionState::DeviceState &device = state.device_states[in_event->get_device()];
	device.pressed[in_slot] = is_pressed;
	device.strength[in_slot] = in_event->get_action_strength(in_action);
	device.raw_strength[in_slot] = in_event->get_action_raw_strength(in_action);
	device.event_type[in_slot] = in_event->get_type();

	// A release from a device also ends a press made with action_press().
	if (!is_pressed) {
		state.api_pressed = false;
		state.api_strength = 0.0;
	}
	state.exact = InputMap::get_singleton()->event_is_action(in_event, in_action, true);

	const bool was_pressed = state.cache.pressed;
	_update_action_cache(in_action, state);
	if (state.cache.pressed == was_pressed) {
		return;
	}
	ActionEdge &edge = was_pressed ? state.released_edge : state.pressed_edge;
	edge.record(in_event->get_origin_id());
}

bool Input::_try_apply_to_actions(const Ref<InputEvent> &in_event) {
	for (const KeyValue<StringName, InputMap::Action> &action : InputMap::get_singleton()->get_action_map()) {
		const int slot = InputMap::get_singleton()->event_get_index(in_event, action.key);
		if (slot == -1) {
			continue;
		}
		RETURN_VALUE_IF_MSG(slot >= (int)MAX_EVENT, false, vformat("Input singleton does not support more than %d events assigned to an action.", MAX_EVENT));
		_apply_to_action(in_event, action.key, slot);
	}
	return true;
}

// Every event ends up here, from the platform or made up from another one.
// Made up mouse events come back through, marked so they do not become touches
// again. Made up touch events go straight to the game.
void Input::_parse_input_event_impl(const Ref<InputEvent> &in_event, bool in_is_emulated) {
	ASSERT_IN_DEV_BUILD(Thread::get_caller_id() == Thread::get_main_id());

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid()) {
		_track_keys(**key);
	}
	const Ref<InputEventMouseButton> mouse_button = in_event;
	if (mouse_button.is_valid()) {
		_handle_mouse_button(mouse_button, in_is_emulated);
	}
	const Ref<InputEventMouseMotion> mouse_motion = in_event;
	if (mouse_motion.is_valid()) {
		_handle_mouse_motion(mouse_motion, in_is_emulated);
	}
	const Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		_handle_screen_touch(touch);
	}
	const Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid()) {
		_handle_screen_drag(drag);
	}
	const Ref<InputEventJoypadButton> pad_button = in_event;
	if (pad_button.is_valid()) {
		const JoyButton held = _combine_device(pad_button->get_button_index(), pad_button->get_device());
		if (pad_button->is_pressed()) {
			joy_buttons_pressed.insert(held);
		} else {
			joy_buttons_pressed.erase(held);
		}
	}
	const Ref<InputEventJoypadMotion> pad_motion = in_event;
	if (pad_motion.is_valid()) {
		set_joy_axis(pad_motion->get_device(), pad_motion->get_axis(), pad_motion->get_axis_value());
	}
	// A gesture reaches the game here and again below, after the actions.
	const Ref<InputEventGesture> gesture = in_event;
	if (gesture.is_valid()) {
		_dispatch(gesture);
	}

	if (_try_apply_to_actions(in_event)) {
		_dispatch(in_event);
	}
}

// Call this when the game window gains focus. It unsticks the mouse made up
// from touch if the OS never reported the finger lifting.
void Input::ensure_touch_mouse_raised() {
	_THREAD_SAFE_METHOD_
	if (mouse_from_touch_index == -1) {
		return;
	}
	mouse_from_touch_index = -1;
	_parse_input_event_impl(_make_touch_mouse_button(mouse_pos, false), true);
}
