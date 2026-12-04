/**************************************************************************/
/*  input_event_joypad.cpp                                                */

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"

void InputEventJoypadMotion::set_axis(JoyAxis in_axis) {
	RETURN_IF(in_axis < JoyAxis::INVALID || in_axis > JoyAxis::MAX);

	axis = in_axis;
	emit_changed();
}

void InputEventJoypadMotion::set_axis_value(float in_value) {
	axis_value = in_value;
	pressed = Math::abs(axis_value) >= InputMap::DEFAULT_TOGGLE_DEADZONE;
	emit_changed();
}

bool InputEventJoypadMotion::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEventJoypadMotion> motion = in_event;
	if (motion.is_null() || axis != motion->axis) {
		return false;
	}
	const bool same_side = (axis_value < 0) == (motion->axis_value < 0);
	if (in_exact_match && !same_side) {
		return false;
	}

	// The other side of the axis still matches, as released, so that it lets the action go.
	const bool toward_binding = same_side || motion->axis_value == 0;
	const float travel = Math::abs(motion->axis_value);
	const bool down = toward_binding && travel >= in_deadzone;
	float amount = 0.0f;
	if (down) {
		amount = in_deadzone == 1.0f ? 1.0f : CLAMP(Math::inverse_lerp(in_deadzone, 1.0f, travel), 0.0f, 1.0f);
	}
	if (out_pressed) {
		*out_pressed = down;
	}
	if (out_strength) {
		*out_strength = amount;
	}
	if (out_raw_strength) {
		// The raw strength ignores the deadzone.
		*out_raw_strength = toward_binding ? travel : 0.0f;
	}
	return true;
}

bool InputEventJoypadMotion::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	const Ref<InputEventJoypadMotion> motion = in_event;
	if (motion.is_null() || axis != motion->axis) {
		return false;
	}
	return !in_exact_match || (axis_value < 0) == (motion->axis_value < 0);
}

static const char *_joy_axis_descriptions[(size_t)JoyAxis::MAX] = {
	TTRC("Left Stick X-Axis, Joystick 0 X-Axis"),
	TTRC("Left Stick Y-Axis, Joystick 0 Y-Axis"),
	TTRC("Right Stick X-Axis, Joystick 1 X-Axis"),
	TTRC("Right Stick Y-Axis, Joystick 1 Y-Axis"),
	TTRC("Joystick 2 X-Axis, Left Trigger, Sony L2, Xbox LT"),
	TTRC("Joystick 2 Y-Axis, Right Trigger, Sony R2, Xbox RT"),
	TTRC("Joystick 3 X-Axis"),
	TTRC("Joystick 3 Y-Axis"),
	TTRC("Joystick 4 X-Axis"),
	TTRC("Joystick 4 Y-Axis"),
};

String InputEventJoypadMotion::as_text() const {
	// set_axis accepts INVALID and MAX. Neither has a name.
	const bool named = axis > JoyAxis::INVALID && axis < JoyAxis::MAX;
	const String description = named ? RTR(_joy_axis_descriptions[(size_t)axis]) : RTR("Unknown Joypad Axis");
	return vformat(RTR("Joypad Motion on Axis %d (%s) with Value %.2f"), axis, description, axis_value);
}

String InputEventJoypadMotion::_to_string() {
	return vformat("InputEventJoypadMotion: axis=%d, axis_value=%.2f", axis, axis_value);
}

Ref<InputEventJoypadMotion> InputEventJoypadMotion::create_reference(JoyAxis in_axis, float in_value, int in_device_arg) {
	Ref<InputEventJoypadMotion> reference;
	reference.instantiate();
	reference->set_axis(in_axis);
	reference->set_axis_value(in_value);
	reference->set_device(in_device_arg);
	return reference;
}

void InputEventJoypadMotion::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_axis", "axis"), &InputEventJoypadMotion::set_axis);
	ClassRegistry::bind_method(D_METHOD("get_axis"), &InputEventJoypadMotion::get_axis);

	ClassRegistry::bind_method(D_METHOD("set_axis_value", "axis_value"), &InputEventJoypadMotion::set_axis_value);
	ClassRegistry::bind_method(D_METHOD("get_axis_value"), &InputEventJoypadMotion::get_axis_value);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "axis"), "set_axis", "get_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "axis_value"), "set_axis_value", "get_axis_value");
}

bool InputEventJoypadButton::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEventJoypadButton> press = in_event;
	if (press.is_null() || button_index != press->button_index) {
		return false;
	}
	_write_button_match(press->is_pressed(), out_pressed, out_strength, out_raw_strength);
	return true;
}

bool InputEventJoypadButton::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	const Ref<InputEventJoypadButton> press = in_event;
	return press.is_valid() && button_index == press->button_index;
}

static const char *_joy_button_descriptions[(size_t)JoyButton::SDL_MAX] = {
	TTRC("Bottom Action, Sony Cross, Xbox A, Nintendo B"),
	TTRC("Right Action, Sony Circle, Xbox B, Nintendo A"),
	TTRC("Left Action, Sony Square, Xbox X, Nintendo Y"),
	TTRC("Top Action, Sony Triangle, Xbox Y, Nintendo X"),
	TTRC("Back, Sony Select, Xbox Back, Nintendo -"),
	TTRC("Guide, Sony PS, Xbox Home"),
	TTRC("Start, Xbox Menu, Nintendo +"),
	TTRC("Left Stick, Sony L3, Xbox L/LS"),
	TTRC("Right Stick, Sony R3, Xbox R/RS"),
	TTRC("Left Shoulder, Sony L1, Xbox LB"),
	TTRC("Right Shoulder, Sony R1, Xbox RB"),
	TTRC("D-pad Up"),
	TTRC("D-pad Down"),
	TTRC("D-pad Left"),
	TTRC("D-pad Right"),
	TTRC("Xbox Share, PS5 Microphone, Nintendo Capture"),
	TTRC("Xbox Paddle 1"),
	TTRC("Xbox Paddle 2"),
	TTRC("Xbox Paddle 3"),
	TTRC("Xbox Paddle 4"),
	TTRC("PS4/5 Touchpad"),
};

String InputEventJoypadButton::as_text() const {
	const String text = vformat(RTR("Joypad Button %d"), (int64_t)button_index);
	if (button_index <= JoyButton::INVALID || button_index >= JoyButton::SDL_MAX) {
		return text;
	}
	return text + vformat(" (%s)", RTR(_joy_button_descriptions[(size_t)button_index]));
}

String InputEventJoypadButton::_to_string() {
	return vformat("InputEventJoypadButton: button_index=%d, pressed=%s", button_index, _bool_text(is_pressed()));
}

Ref<InputEventJoypadButton> InputEventJoypadButton::create_reference(JoyButton in_btn_index, int in_device_arg) {
	Ref<InputEventJoypadButton> reference;
	reference.instantiate();
	reference->set_button_index(in_btn_index);
	reference->set_device(in_device_arg);
	return reference;
}

void InputEventJoypadButton::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_button_index", "button_index"), &InputEventJoypadButton::set_button_index);
	ClassRegistry::bind_method(D_METHOD("get_button_index"), &InputEventJoypadButton::get_button_index);

	ClassRegistry::bind_method(D_METHOD("set_pressed", "pressed"), &InputEventJoypadButton::set_pressed);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "button_index"), "set_button_index", "get_button_index");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pressed"), "set_pressed", "is_pressed");
}
