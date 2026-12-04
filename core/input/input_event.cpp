/**************************************************************************/
/*  input_event.cpp                                                       */

#include "input_event.h"

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"

bool InputEvent::_try_read_action(const StringName &in_action_arg, bool in_exact_match, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEvent> self(const_cast<InputEvent *>(this));
	return InputMap::get_singleton()->event_get_action_status(self, in_action_arg, in_exact_match, out_pressed, out_strength, out_raw_strength);
}

bool InputEvent::is_action(const StringName &in_action_arg, bool in_exact_match) const {
	return InputMap::get_singleton()->event_is_action(Ref<InputEvent>(const_cast<InputEvent *>(this)), in_action_arg, in_exact_match);
}

bool InputEvent::is_action_pressed(const StringName &in_action_arg, bool in_allow_echo, bool in_exact_match) const {
	bool down = false;
	if (!_try_read_action(in_action_arg, in_exact_match, &down, nullptr, nullptr)) {
		return false;
	}
	return down && (in_allow_echo || !is_echo());
}

bool InputEvent::is_action_released(const StringName &in_action_arg, bool in_exact_match) const {
	bool down = false;
	return _try_read_action(in_action_arg, in_exact_match, &down, nullptr, nullptr) && !down;
}

bool InputEvent::is_action_just_pressed_or_echo(const StringName &in_action_arg, bool in_exact_match) const {
	if (!is_action(in_action_arg, in_exact_match)) {
		return false;
	}
	return is_echo() || Input::get_singleton()->is_action_just_pressed_by_event(in_action_arg, const_cast<InputEvent *>(this));
}

float InputEvent::get_action_strength(const StringName &in_action_arg, bool in_exact_match) const {
	float amount = 0.0f;
	return _try_read_action(in_action_arg, in_exact_match, nullptr, &amount, nullptr) ? amount : 0.0f;
}

float InputEvent::get_action_raw_strength(const StringName &in_action_arg, bool in_exact_match) const {
	float amount = 0.0f;
	return _try_read_action(in_action_arg, in_exact_match, nullptr, nullptr, &amount) ? amount : 0.0f;
}

RequiredResult<InputEvent> InputEvent::xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs) const {
	return Ref<InputEvent>(const_cast<InputEvent *>(this));
}

bool InputEvent::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	return false;
}

bool InputEvent::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	return false;
}

void InputEvent::_write_button_match(bool in_pressed, bool *out_pressed, float *out_strength, float *out_raw_strength) {
	const float amount = in_pressed ? 1.0f : 0.0f;
	if (out_pressed) {
		*out_pressed = in_pressed;
	}
	if (out_strength) {
		*out_strength = amount;
	}
	if (out_raw_strength) {
		*out_raw_strength = amount;
	}
}

void InputEvent::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_device", "device"), &InputEvent::set_device);
	ClassRegistry::bind_method(D_METHOD("get_device"), &InputEvent::get_device);

	ClassRegistry::bind_method(D_METHOD("is_action", "action", "exact_match"), &InputEvent::is_action, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_pressed", "action", "allow_echo", "exact_match"), &InputEvent::is_action_pressed, DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_released", "action", "exact_match"), &InputEvent::is_action_released, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_action_strength", "action", "exact_match"), &InputEvent::get_action_strength, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("is_canceled"), &InputEvent::is_canceled);
	ClassRegistry::bind_method(D_METHOD("is_pressed"), &InputEvent::is_pressed);
	ClassRegistry::bind_method(D_METHOD("is_released"), &InputEvent::is_released);
	ClassRegistry::bind_method(D_METHOD("is_echo"), &InputEvent::is_echo);

	ClassRegistry::bind_method(D_METHOD("as_text"), &InputEvent::as_text);

	ClassRegistry::bind_method(D_METHOD("is_match", "event", "exact_match"), &InputEvent::is_match, DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("is_action_type"), &InputEvent::is_action_type);

	ClassRegistry::bind_method(D_METHOD("accumulate", "with_event"), &InputEvent::accumulate);

	ClassRegistry::bind_method(D_METHOD("xformed_by", "xform", "local_ofs"), &InputEvent::xformed_by, DEFVAL(Vector2()));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "device"), "set_device", "get_device");

	BIND_CONSTANT(DEVICE_ID_EMULATION);
	BIND_CONSTANT(DEVICE_ID_KEYBOARD);
	BIND_CONSTANT(DEVICE_ID_MOUSE);
}

void InputEventFromWindow::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_window_id", "id"), &InputEventFromWindow::set_window_id);
	ClassRegistry::bind_method(D_METHOD("get_window_id"), &InputEventFromWindow::get_window_id);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "window_id"), "set_window_id", "get_window_id");
}

void InputEventWithModifiers::set_command_or_control_autoremap(bool in_enabled) {
	if (command_or_control_autoremap == in_enabled) {
		return;
	}
	command_or_control_autoremap = in_enabled;
	// Autoremap holds the platform command key down. Turning it off releases both keys.
	const bool use_meta = OS::prefer_meta_over_ctrl();
	meta_pressed = in_enabled && use_meta;
	ctrl_pressed = in_enabled && !use_meta;
	notify_property_list_changed();
	emit_changed();
}

bool InputEventWithModifiers::is_command_or_control_pressed() const {
	return OS::prefer_meta_over_ctrl() ? meta_pressed : ctrl_pressed;
}

void InputEventWithModifiers::set_ctrl_pressed(bool in_enabled) {
	RETURN_IF_MSG(command_or_control_autoremap, "Command or Control autoremapping is enabled, cannot set Control directly!");
	ctrl_pressed = in_enabled;
	emit_changed();
}

void InputEventWithModifiers::set_meta_pressed(bool in_enabled) {
	RETURN_IF_MSG(command_or_control_autoremap, "Command or Control autoremapping is enabled, cannot set Meta directly!");
	meta_pressed = in_enabled;
	emit_changed();
}

void InputEventWithModifiers::set_modifiers_from_event(const InputEventWithModifiers *in_event) {
	set_alt_pressed(in_event->alt_pressed);
	set_shift_pressed(in_event->shift_pressed);
	set_ctrl_pressed(in_event->ctrl_pressed);
	set_meta_pressed(in_event->meta_pressed);
}

BitField<KeyModifierMask> InputEventWithModifiers::get_modifiers_mask() const {
	const struct {
		bool held;
		KeyModifierMask flag;
	} modifiers[] = {
		{ ctrl_pressed, KeyModifierMask::CTRL },
		{ shift_pressed, KeyModifierMask::SHIFT },
		{ alt_pressed, KeyModifierMask::ALT },
		{ meta_pressed, KeyModifierMask::META },
		{ command_or_control_autoremap, OS::prefer_meta_over_ctrl() ? KeyModifierMask::META : KeyModifierMask::CTRL },
	};
	BitField<KeyModifierMask> mask = {};
	for (const auto &modifier : modifiers) {
		if (modifier.held) {
			mask.set_flag(modifier.flag);
		}
	}
	return mask;
}

bool InputEventWithModifiers::_accepts_modifiers(const InputEventWithModifiers &in_event, bool in_exact_match) const {
	const Key wanted = (Key)(int64_t)get_modifiers_mask();
	const Key held = (Key)(int64_t)in_event.get_modifiers_mask();
	if (in_event.is_pressed() && (wanted & held) != wanted) {
		return false;
	}
	return !in_exact_match || wanted == held;
}

String InputEventWithModifiers::as_text() const {
	const struct {
		bool held;
		Key key;
	} modifiers[] = {
		{ ctrl_pressed, Key::CTRL },
		{ alt_pressed, Key::ALT },
		{ shift_pressed, Key::SHIFT },
		{ meta_pressed, Key::META },
	};
	Vector<String> names;
	for (const auto &modifier : modifiers) {
		if (modifier.held) {
			names.push_back(find_keycode_name(modifier.key));
		}
	}
	return String("+").join(names);
}

void InputEventWithModifiers::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_command_or_control_autoremap", "enable"), &InputEventWithModifiers::set_command_or_control_autoremap);
	ClassRegistry::bind_method(D_METHOD("is_command_or_control_autoremap"), &InputEventWithModifiers::is_command_or_control_autoremap);

	ClassRegistry::bind_method(D_METHOD("is_command_or_control_pressed"), &InputEventWithModifiers::is_command_or_control_pressed);

	ClassRegistry::bind_method(D_METHOD("set_alt_pressed", "pressed"), &InputEventWithModifiers::set_alt_pressed);
	ClassRegistry::bind_method(D_METHOD("is_alt_pressed"), &InputEventWithModifiers::is_alt_pressed);

	ClassRegistry::bind_method(D_METHOD("set_shift_pressed", "pressed"), &InputEventWithModifiers::set_shift_pressed);
	ClassRegistry::bind_method(D_METHOD("is_shift_pressed"), &InputEventWithModifiers::is_shift_pressed);

	ClassRegistry::bind_method(D_METHOD("set_ctrl_pressed", "pressed"), &InputEventWithModifiers::set_ctrl_pressed);
	ClassRegistry::bind_method(D_METHOD("is_ctrl_pressed"), &InputEventWithModifiers::is_ctrl_pressed);

	ClassRegistry::bind_method(D_METHOD("set_meta_pressed", "pressed"), &InputEventWithModifiers::set_meta_pressed);
	ClassRegistry::bind_method(D_METHOD("is_meta_pressed"), &InputEventWithModifiers::is_meta_pressed);

	ClassRegistry::bind_method(D_METHOD("get_modifiers_mask"), &InputEventWithModifiers::get_modifiers_mask);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "command_or_control_autoremap"), "set_command_or_control_autoremap", "is_command_or_control_autoremap");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "alt_pressed"), "set_alt_pressed", "is_alt_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shift_pressed"), "set_shift_pressed", "is_shift_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ctrl_pressed"), "set_ctrl_pressed", "is_ctrl_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "meta_pressed"), "set_meta_pressed", "is_meta_pressed");
}

void InputEventWithModifiers::_validate_property(PropertyInfo &in_property) const {
	// Autoremap and the two keys it drives are never offered at the same time.
	if (!command_or_control_autoremap) {
		if (in_property.name == "command_or_control_autoremap") {
			in_property.usage ^= PROPERTY_USAGE_STORAGE;
		}
		return;
	}
	if (in_property.name == "meta_pressed" || in_property.name == "ctrl_pressed") {
		in_property.usage ^= PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_EDITOR;
	}
}
