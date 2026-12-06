/**************************************************************************/
/*  binding_codec.cpp                                                     */

#include "binding_codec.h"

#include "core/input/input_map.h"
#include "core/math/math_funcs.h"
#include "core/os/keyboard.h"

namespace {

constexpr double MAX_SAVED_NUMBER = 1e9;

// A save file is edited by hand, so a number may be a float, huge or fractional. JSON has one number type too.
bool _read_int(const Dictionary &in_data_arg, const StringName &in_key, int &out_value_arg) {
	const Variant value = in_data_arg.get(in_key, Variant());
	if (value.get_type() != Variant::INT && value.get_type() != Variant::FLOAT) {
		return false;
	}
	const double number = value;
	if (!Math::is_finite(number) || Math::abs(number) > MAX_SAVED_NUMBER || number != Math::floor(number)) {
		return false;
	}
	out_value_arg = int(number);
	return true;
}

Ref<InputEvent> _decode_key(const Dictionary &in_data_arg) {
	int physical = 0;
	int code = 0;
	const bool has_physical = _read_int(in_data_arg, "physical_keycode", physical);
	const bool has_code = _read_int(in_data_arg, "keycode", code);
	const int shown = has_physical ? physical : code;
	if ((!has_physical && !has_code) || shown <= 0 || shown > int(KeyModifierMask::CODE_MASK)) {
		return Ref<InputEvent>();
	}
	Ref<InputEventKey> key;
	key.instantiate();
	if (has_physical) {
		key->set_physical_keycode(Key(physical));
	} else {
		key->set_keycode(Key(code));
	}
	return key;
}

Ref<InputEvent> _decode_mouse_button(const Dictionary &in_data_arg) {
	int button = 0;
	if (!_read_int(in_data_arg, "button", button) || button < int(MouseButton::LEFT) || button > int(MouseButton::MB_XBUTTON2)) {
		return Ref<InputEvent>();
	}
	Ref<InputEventMouseButton> event;
	event.instantiate();
	event->set_button_index(MouseButton(button));
	return event;
}

Ref<InputEvent> _decode_joypad_button(const Dictionary &in_data_arg) {
	int button = 0;
	if (!_read_int(in_data_arg, "button", button) || button < 0 || button >= int(JoyButton::MAX)) {
		return Ref<InputEvent>();
	}
	Ref<InputEventJoypadButton> event;
	event.instantiate();
	event->set_button_index(JoyButton(button));
	return event;
}

Ref<InputEvent> _decode_joypad_axis(const Dictionary &in_data_arg) {
	int axis = 0;
	int direction = 0;
	if (!_read_int(in_data_arg, "axis", axis) || axis < 0 || axis >= int(JoyAxis::MAX) || !_read_int(in_data_arg, "direction", direction) || (direction != -1 && direction != 1)) {
		return Ref<InputEvent>();
	}
	Ref<InputEventJoypadMotion> event;
	event.instantiate();
	event->set_axis(JoyAxis(axis));
	event->set_axis_value(float(direction));
	return event;
}

Ref<InputEvent> _make_key(const Ref<InputEventKey> &in_key) {
	if (!in_key->is_pressed() || in_key->is_echo()) {
		return Ref<InputEvent>();
	}
	Ref<InputEventKey> out;
	out.instantiate();
	if (in_key->get_physical_keycode() != Key::NONE) {
		out->set_physical_keycode(in_key->get_physical_keycode());
	} else if (in_key->get_keycode() != Key::NONE) {
		out->set_keycode(in_key->get_keycode());
	} else {
		return Ref<InputEvent>();
	}
	return out;
}

Ref<InputEvent> _make_mouse_button(const Ref<InputEventMouseButton> &in_button) {
	if (!in_button->is_pressed()) {
		return Ref<InputEvent>();
	}
	Ref<InputEventMouseButton> out;
	out.instantiate();
	out->set_button_index(in_button->get_button_index());
	return out;
}

Ref<InputEvent> _make_joypad_button(const Ref<InputEventJoypadButton> &in_button) {
	if (!in_button->is_pressed()) {
		return Ref<InputEvent>();
	}
	Ref<InputEventJoypadButton> out;
	out.instantiate();
	out->set_button_index(in_button->get_button_index());
	return out;
}

Ref<InputEvent> _make_joypad_axis(const Ref<InputEventJoypadMotion> &in_motion, float in_axis_threshold) {
	const float value = in_motion->get_axis_value();
	if (Math::abs(value) < in_axis_threshold) {
		return Ref<InputEvent>();
	}
	Ref<InputEventJoypadMotion> out;
	out.instantiate();
	out->set_axis(in_motion->get_axis());
	out->set_axis_value(value < 0.0f ? -1.0f : 1.0f);
	return out;
}

// A binding made here answers every keyboard, mouse and pad, because a menu cannot tell which player holds the pad.
Ref<InputEvent> _any_device(const Ref<InputEvent> &in_event) {
	if (in_event.is_valid()) {
		in_event->set_device(InputMap::ALL_DEVICES);
	}
	return in_event;
}

} // namespace

bool is_bindable(const Ref<InputEvent> &in_event) {
	return Object::cast_to<InputEventKey>(in_event.ptr()) != nullptr ||
			Object::cast_to<InputEventMouseButton>(in_event.ptr()) != nullptr ||
			Object::cast_to<InputEventJoypadButton>(in_event.ptr()) != nullptr ||
			Object::cast_to<InputEventJoypadMotion>(in_event.ptr()) != nullptr;
}

Ref<InputEvent> make_binding(const Ref<InputEvent> &in_event, float in_axis_threshold) {
	if (const Ref<InputEventKey> key = in_event; key.is_valid()) {
		return _any_device(_make_key(key));
	}
	if (const Ref<InputEventMouseButton> button = in_event; button.is_valid()) {
		return _any_device(_make_mouse_button(button));
	}
	if (const Ref<InputEventJoypadButton> pad = in_event; pad.is_valid()) {
		return _any_device(_make_joypad_button(pad));
	}
	if (const Ref<InputEventJoypadMotion> motion = in_event; motion.is_valid()) {
		return _any_device(_make_joypad_axis(motion, in_axis_threshold));
	}
	return Ref<InputEvent>();
}

Dictionary encode_binding(const Ref<InputEvent> &in_event) {
	Dictionary data;
	if (const Ref<InputEventKey> key = in_event; key.is_valid()) {
		data["type"] = "key";
		if (key->get_physical_keycode() != Key::NONE) {
			data["physical_keycode"] = int(key->get_physical_keycode());
		} else {
			data["keycode"] = int(key->get_keycode());
		}
	} else if (const Ref<InputEventMouseButton> button = in_event; button.is_valid()) {
		data["type"] = "mouse_button";
		data["button"] = int(button->get_button_index());
	} else if (const Ref<InputEventJoypadButton> pad = in_event; pad.is_valid()) {
		data["type"] = "joypad_button";
		data["button"] = int(pad->get_button_index());
	} else if (const Ref<InputEventJoypadMotion> motion = in_event; motion.is_valid()) {
		data["type"] = "joypad_axis";
		data["axis"] = int(motion->get_axis());
		data["direction"] = motion->get_axis_value() < 0.0f ? -1 : 1;
	}
	return data;
}

Ref<InputEvent> decode_binding(const Dictionary &in_data_arg) {
	const Variant type = in_data_arg.get("type", Variant());
	if (type.get_type() != Variant::STRING) {
		return Ref<InputEvent>();
	}
	const String name = type;
	if (name == "key") {
		return _any_device(_decode_key(in_data_arg));
	}
	if (name == "mouse_button") {
		return _any_device(_decode_mouse_button(in_data_arg));
	}
	if (name == "joypad_button") {
		return _any_device(_decode_joypad_button(in_data_arg));
	}
	if (name == "joypad_axis") {
		return _any_device(_decode_joypad_axis(in_data_arg));
	}
	return Ref<InputEvent>();
}
