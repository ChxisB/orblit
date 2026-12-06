/**************************************************************************/
/*  test_binding_codec.h                                                  */

#pragma once

#include "../binding_codec.h"

#include "core/input/input_map.h"
#include "core/math/math_defs.h"
#include "core/os/keyboard.h"
#include "tests/test_macros.h"

namespace TestBindingCodec {

Ref<InputEventKey> _key(Key in_physical, Key in_code_arg, bool in_pressed = true) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_physical_keycode(in_physical);
	key->set_keycode(in_code_arg);
	key->set_pressed(in_pressed);
	return key;
}

Ref<InputEventMouseButton> _mouse(MouseButton in_button, bool in_pressed = true) {
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_button_index(in_button);
	button->set_pressed(in_pressed);
	return button;
}

Ref<InputEventJoypadButton> _pad_button(JoyButton in_button, bool in_pressed = true) {
	Ref<InputEventJoypadButton> button;
	button.instantiate();
	button->set_button_index(in_button);
	button->set_pressed(in_pressed);
	return button;
}

Ref<InputEventJoypadMotion> _pad_axis(JoyAxis in_axis, float in_value) {
	Ref<InputEventJoypadMotion> motion;
	motion.instantiate();
	motion->set_axis(in_axis);
	motion->set_axis_value(in_value);
	return motion;
}

Dictionary _entry(const String &in_type_arg, const StringName &in_field, const Variant &in_value) {
	Dictionary data;
	data["type"] = in_type_arg;
	data[in_field] = in_value;
	return data;
}

TEST_CASE("[BindingCodec] Keys, mouse buttons, pad buttons and pad axes are bindable") {
	CHECK(is_bindable(_key(Key::A, Key::A)));
	CHECK(is_bindable(_mouse(MouseButton::LEFT)));
	CHECK(is_bindable(_pad_button(JoyButton::A)));
	CHECK(is_bindable(_pad_axis(JoyAxis::LEFT_X, 1.0f)));
}

TEST_CASE("[BindingCodec] Motion, touch and a null event are not bindable") {
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	Ref<InputEventScreenTouch> touch;
	touch.instantiate();
	CHECK_FALSE(is_bindable(motion));
	CHECK_FALSE(is_bindable(touch));
	CHECK_FALSE(is_bindable(Ref<InputEvent>()));
}

TEST_CASE("[BindingCodec] A key binding keeps the physical code and drops modifiers and device") {
	Ref<InputEventKey> raw = _key(Key::A, Key::Z);
	raw->set_shift_pressed(true);
	raw->set_device(3);

	const Ref<InputEventKey> binding = make_binding(raw, 0.5f);
	REQUIRE(binding.is_valid());
	CHECK(binding->get_physical_keycode() == Key::A);
	CHECK(binding->get_keycode() == Key::NONE);
	CHECK_FALSE(binding->is_shift_pressed());
	CHECK(binding->get_device() == InputMap::ALL_DEVICES);
}

TEST_CASE("[BindingCodec] A key with no physical code keeps its label code") {
	const Ref<InputEventKey> binding = make_binding(_key(Key::NONE, Key::Q), 0.5f);
	REQUIRE(binding.is_valid());
	CHECK(binding->get_keycode() == Key::Q);
	CHECK(binding->get_physical_keycode() == Key::NONE);
}

TEST_CASE("[BindingCodec] A key release, an echo and a key with no code make no binding") {
	CHECK(make_binding(_key(Key::A, Key::A, false), 0.5f).is_null());
	Ref<InputEventKey> echo = _key(Key::A, Key::A);
	echo->set_echo(true);
	CHECK(make_binding(echo, 0.5f).is_null());
	CHECK(make_binding(_key(Key::NONE, Key::NONE), 0.5f).is_null());
}

TEST_CASE("[BindingCodec] Mouse and pad buttons bind on press only") {
	const Ref<InputEventMouseButton> mouse = make_binding(_mouse(MouseButton::RIGHT), 0.5f);
	REQUIRE(mouse.is_valid());
	CHECK(mouse->get_button_index() == MouseButton::RIGHT);
	CHECK(mouse->get_device() == InputMap::ALL_DEVICES);
	CHECK(make_binding(_mouse(MouseButton::RIGHT, false), 0.5f).is_null());

	const Ref<InputEventJoypadButton> pad = make_binding(_pad_button(JoyButton::X), 0.5f);
	REQUIRE(pad.is_valid());
	CHECK(pad->get_button_index() == JoyButton::X);
	CHECK(pad->get_device() == InputMap::ALL_DEVICES);
	CHECK(make_binding(_pad_button(JoyButton::X, false), 0.5f).is_null());
}

TEST_CASE("[BindingCodec] An axis binds past the threshold and keeps only its direction") {
	CHECK(make_binding(_pad_axis(JoyAxis::LEFT_X, 0.4f), 0.5f).is_null());
	CHECK(make_binding(_pad_axis(JoyAxis::LEFT_X, -0.49f), 0.5f).is_null());

	const Ref<InputEventJoypadMotion> right = make_binding(_pad_axis(JoyAxis::LEFT_X, 0.7f), 0.5f);
	REQUIRE(right.is_valid());
	CHECK(right->get_axis() == JoyAxis::LEFT_X);
	CHECK(right->get_axis_value() == doctest::Approx(1.0f));

	const Ref<InputEventJoypadMotion> up = make_binding(_pad_axis(JoyAxis::LEFT_Y, -0.5f), 0.5f);
	REQUIRE(up.is_valid());
	CHECK(up->get_axis() == JoyAxis::LEFT_Y);
	CHECK(up->get_axis_value() == doctest::Approx(-1.0f));
}

TEST_CASE("[BindingCodec] Mouse motion makes no binding") {
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	CHECK(make_binding(motion, 0.5f).is_null());
}

TEST_CASE("[BindingCodec] Each kind of binding survives encode and decode") {
	const Ref<InputEvent> bindings[] = {
		make_binding(_key(Key::W, Key::W), 0.5f),
		make_binding(_key(Key::NONE, Key::Q), 0.5f),
		make_binding(_mouse(MouseButton::MB_XBUTTON2), 0.5f),
		make_binding(_pad_button(JoyButton::RIGHT_SHOULDER), 0.5f),
		make_binding(_pad_axis(JoyAxis::RIGHT_X, -0.9f), 0.5f),
		make_binding(_pad_axis(JoyAxis::TRIGGER_LEFT, 0.9f), 0.5f),
	};
	for (const Ref<InputEvent> &binding : bindings) {
		REQUIRE(binding.is_valid());
		const Ref<InputEvent> back = decode_binding(encode_binding(binding));
		REQUIRE(back.is_valid());
		CHECK(back->get_class() == binding->get_class());
		CHECK(back->is_match(binding, true));
		CHECK(binding->is_match(back, true));
		CHECK(back->get_device() == InputMap::ALL_DEVICES);
	}
}

TEST_CASE("[BindingCodec] A key is written with its type and physical code") {
	const Dictionary data = encode_binding(make_binding(_key(Key::W, Key::W), 0.5f));
	CHECK(data["type"] == "key");
	CHECK(int(data["physical_keycode"]) == int(Key::W));
	CHECK_FALSE(data.has("keycode"));
}

TEST_CASE("[BindingCodec] A direction is written as plus or minus one") {
	const Dictionary data = encode_binding(make_binding(_pad_axis(JoyAxis::LEFT_X, -0.8f), 0.5f));
	CHECK(data["type"] == "joypad_axis");
	CHECK(int(data["axis"]) == int(JoyAxis::LEFT_X));
	CHECK(int(data["direction"]) == -1);
}

TEST_CASE("[BindingCodec] An event the codec does not know encodes to an empty dictionary") {
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	CHECK(encode_binding(motion).is_empty());
	CHECK(encode_binding(Ref<InputEvent>()).is_empty());
}

TEST_CASE("[BindingCodec] A number written as a float is read, as JSON has one number type") {
	const Ref<InputEventKey> key = decode_binding(_entry("key", "physical_keycode", double(int(Key::A))));
	REQUIRE(key.is_valid());
	CHECK(key->get_physical_keycode() == Key::A);
}

TEST_CASE("[BindingCodec] A key saved with a label code only is read as a label code") {
	const Ref<InputEventKey> key = decode_binding(_entry("key", "keycode", int(Key::Q)));
	REQUIRE(key.is_valid());
	CHECK(key->get_keycode() == Key::Q);
	CHECK(key->get_physical_keycode() == Key::NONE);
}

TEST_CASE("[BindingCodec] A dictionary that is not a binding gives a null event") {
	Dictionary wrong_type;
	wrong_type["type"] = 5;
	wrong_type["physical_keycode"] = int(Key::A);

	const Dictionary bad[] = {
		Dictionary(),
		wrong_type,
		_entry("touch", "button", 1),
		_entry("key", "button", 1),
		_entry("key", "physical_keycode", 0),
		_entry("key", "physical_keycode", -5),
		_entry("key", "physical_keycode", int(KeyModifierMask::CODE_MASK) + 1),
		_entry("key", "physical_keycode", 4.5),
		_entry("key", "physical_keycode", Math::NaN),
		_entry("key", "physical_keycode", Math::INF),
		_entry("key", "physical_keycode", 1e12),
		_entry("key", "physical_keycode", "65"),
		_entry("mouse_button", "button", 0),
		_entry("mouse_button", "button", int(MouseButton::MB_XBUTTON2) + 1),
		_entry("mouse_button", "button", Variant()),
		_entry("joypad_button", "button", -1),
		_entry("joypad_button", "button", int(JoyButton::MAX)),
		_entry("joypad_axis", "axis", 0),
		_entry("joypad_axis", "direction", 1),
	};
	for (const Dictionary &entry : bad) {
		CHECK(decode_binding(entry).is_null());
	}
}

TEST_CASE("[BindingCodec] An axis needs a known axis and a direction of one") {
	for (const int axis : { -1, int(JoyAxis::MAX) }) {
		Dictionary data = _entry("joypad_axis", "axis", axis);
		data["direction"] = 1;
		CHECK(decode_binding(data).is_null());
	}
	for (const int direction : { 0, 2, -2 }) {
		Dictionary data = _entry("joypad_axis", "axis", int(JoyAxis::LEFT_X));
		data["direction"] = direction;
		CHECK(decode_binding(data).is_null());
	}
}

} // namespace TestBindingCodec
