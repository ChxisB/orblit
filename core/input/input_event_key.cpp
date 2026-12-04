/**************************************************************************/
/*  input_event_key.cpp                                                   */

#include "core/input/input_event.h"
#include "core/object/class_registry.h"

bool InputEventKey::_is_same_key(const InputEventKey &in_key) const {
	if (keycode != Key::NONE) {
		return keycode == in_key.keycode;
	}
	if (key_label != Key::NONE && physical_keycode == Key::NONE) {
		return key_label == in_key.key_label;
	}
	if (physical_keycode == Key::NONE) {
		return false;
	}
	const bool same_side = location == KeyLocation::UNSPECIFIED || location == in_key.location;
	return same_side && physical_keycode == in_key.physical_keycode;
}

bool InputEventKey::action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !_is_same_key(**key) || !_accepts_modifiers(**key, in_exact_match)) {
		return false;
	}
	_write_button_match(key->is_pressed(), out_pressed, out_strength, out_raw_strength);
	return true;
}

bool InputEventKey::is_match(const Ref<InputEvent> &in_event, bool in_exact_match) const {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !_is_same_key(**key)) {
		return false;
	}
	return !in_exact_match || get_modifiers_mask() == key->get_modifiers_mask();
}

static String _key_text(Key in_code) {
	return in_code != Key::NONE ? keycode_get_string(in_code) : "(" + RTR("unset") + ")";
}

String InputEventKey::_with_modifiers_text(const String &in_key_text) const {
	if (in_key_text.is_empty()) {
		return in_key_text;
	}
	const String held = InputEventWithModifiers::as_text();
	return held.is_empty() ? in_key_text : held + "+" + in_key_text;
}

String InputEventKey::as_text_physical_keycode() const {
	return _with_modifiers_text(_key_text(physical_keycode));
}

String InputEventKey::as_text_keycode() const {
	return _with_modifiers_text(_key_text(keycode));
}

String InputEventKey::as_text_key_label() const {
	return _with_modifiers_text(_key_text(key_label));
}

String InputEventKey::as_text_location() const {
	switch (location) {
		case KeyLocation::LEFT:
			return "left";
		case KeyLocation::RIGHT:
			return "right";
		default:
			return String();
	}
}

String InputEventKey::as_text() const {
	if (keycode != Key::NONE) {
		return _with_modifiers_text(keycode_get_string(keycode));
	}
	if (physical_keycode != Key::NONE) {
		String text = keycode_get_string(physical_keycode);
		// Special keys sit in the same place on every layout, so the note adds nothing.
		if ((physical_keycode & Key::SPECIAL) != Key::SPECIAL) {
			text += " - " + RTR("Physical");
		}
		return _with_modifiers_text(text);
	}
	if (key_label != Key::NONE) {
		return _with_modifiers_text(keycode_get_string(key_label) + " - Unicode");
	}
	return _with_modifiers_text(_key_text(Key::NONE));
}

String InputEventKey::_to_string() {
	const bool from_physical = keycode == Key::NONE && physical_keycode != Key::NONE;
	const Key code = from_physical ? physical_keycode : keycode;
	String description;
	if (code != Key::NONE) {
		description = itos((int64_t)code) + " (" + keycode_get_string(code) + ")";
	} else if (unicode != 0) {
		description = "U+" + String::num_uint64(unicode, 16) + " (" + String::chr(unicode) + ")";
	} else {
		description = _key_text(Key::NONE);
	}

	const String side = as_text_location();
	const String held = InputEventWithModifiers::as_text();
	return vformat("InputEventKey: keycode=%s, mods=%s, physical=%s, location=%s, pressed=%s, echo=%s",
			description, held.is_empty() ? String("none") : held, _bool_text(from_physical),
			side.is_empty() ? String("unspecified") : side, _bool_text(is_pressed()), _bool_text(is_echo()));
}

Ref<InputEventKey> InputEventKey::create_reference(Key in_keycode, bool in_physical) {
	const Key code = in_keycode & KeyModifierMask::CODE_MASK;
	Ref<InputEventKey> reference;
	reference.instantiate();
	if (in_physical) {
		reference->set_physical_keycode(code);
	} else {
		reference->set_keycode(code);
	}

	const char32_t character = char32_t(code);
	const bool is_scalar_value = character < 0xd800 || (character > 0xdfff && character <= 0x10ffff);
	if (is_scalar_value) {
		reference->set_unicode(character);
	}

	auto asks_for = [in_keycode](KeyModifierMask in_mask) { return (in_keycode & in_mask) != Key::NONE; };
	reference->set_shift_pressed(asks_for(KeyModifierMask::SHIFT));
	reference->set_alt_pressed(asks_for(KeyModifierMask::ALT));
	const bool wants_ctrl = asks_for(KeyModifierMask::CTRL);
	const bool wants_meta = asks_for(KeyModifierMask::META);
	if (!asks_for(KeyModifierMask::CMD_OR_CTRL)) {
		reference->set_ctrl_pressed(wants_ctrl);
		reference->set_meta_pressed(wants_meta);
		return reference;
	}
	reference->set_command_or_control_autoremap(true);
	if (wants_ctrl || wants_meta) {
		PRINT_WARNING("Invalid Key Modifiers: Command or Control autoremapping is enabled, Meta and Control values are ignored!");
	}
	return reference;
}

void InputEventKey::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_pressed", "pressed"), &InputEventKey::set_pressed);

	ClassRegistry::bind_method(D_METHOD("set_keycode", "keycode"), &InputEventKey::set_keycode);
	ClassRegistry::bind_method(D_METHOD("get_keycode"), &InputEventKey::get_keycode);

	ClassRegistry::bind_method(D_METHOD("set_physical_keycode", "physical_keycode"), &InputEventKey::set_physical_keycode);
	ClassRegistry::bind_method(D_METHOD("get_physical_keycode"), &InputEventKey::get_physical_keycode);

	ClassRegistry::bind_method(D_METHOD("set_key_label", "key_label"), &InputEventKey::set_key_label);
	ClassRegistry::bind_method(D_METHOD("get_key_label"), &InputEventKey::get_key_label);

	ClassRegistry::bind_method(D_METHOD("set_unicode", "unicode"), &InputEventKey::set_unicode);
	ClassRegistry::bind_method(D_METHOD("get_unicode"), &InputEventKey::get_unicode);

	ClassRegistry::bind_method(D_METHOD("set_location", "location"), &InputEventKey::set_location);
	ClassRegistry::bind_method(D_METHOD("get_location"), &InputEventKey::get_location);

	ClassRegistry::bind_method(D_METHOD("set_echo", "echo"), &InputEventKey::set_echo);

	ClassRegistry::bind_method(D_METHOD("get_keycode_with_modifiers"), &InputEventKey::get_keycode_with_modifiers);
	ClassRegistry::bind_method(D_METHOD("get_physical_keycode_with_modifiers"), &InputEventKey::get_physical_keycode_with_modifiers);
	ClassRegistry::bind_method(D_METHOD("get_key_label_with_modifiers"), &InputEventKey::get_key_label_with_modifiers);

	ClassRegistry::bind_method(D_METHOD("as_text_keycode"), &InputEventKey::as_text_keycode);
	ClassRegistry::bind_method(D_METHOD("as_text_physical_keycode"), &InputEventKey::as_text_physical_keycode);
	ClassRegistry::bind_method(D_METHOD("as_text_key_label"), &InputEventKey::as_text_key_label);
	ClassRegistry::bind_method(D_METHOD("as_text_location"), &InputEventKey::as_text_location);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pressed"), "set_pressed", "is_pressed");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "keycode"), "set_keycode", "get_keycode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "physical_keycode"), "set_physical_keycode", "get_physical_keycode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "key_label"), "set_key_label", "get_key_label");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "unicode"), "set_unicode", "get_unicode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "location", PROPERTY_HINT_ENUM, "Unspecified,Left,Right"), "set_location", "get_location");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "echo"), "set_echo", "is_echo");
}

InputEventKey::InputEventKey() {
	set_device(DEVICE_ID_KEYBOARD);
}
