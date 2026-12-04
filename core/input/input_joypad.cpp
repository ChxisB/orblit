/**************************************************************************/
/*  input_joypad.cpp                                                      */

// Joypads: what is plugged in, what it reports and how it shakes.
#include "core/input/input.h"
#include "core/os/os.h"

// A stand-in identifier for drivers that give none: the first 16 characters of
// the name, in hex.
static String _guid_from_name(const String &in_name) {
	String guid;
	for (int i = 0; i < MIN(in_name.length(), 16); i++) {
		guid += String::num_uint64(uint8_t(in_name[i]), 16).pad_zeros(2);
	}
	return guid;
}

Input::Joypad Input::_make_joypad(const String &in_name, const String &in_guid, const Dictionary &in_info) {
	Joypad joypad;
	joypad.name = in_name;
	joypad.uid = in_guid.is_empty() ? _guid_from_name(in_name) : in_guid;
	joypad.info = in_info;
	joypad.connected = true;

	int mapping = fallback_mapping;
	// A driver that maps its joypads itself, such as SDL, needs no mapping here.
	if (in_info.get("mapping_handled", false)) {
		joypad.is_known = true;
	} else {
		const int listed = _find_mapping(joypad.uid);
		mapping = listed == -1 ? fallback_mapping : listed;
		joypad.is_known = mapping != fallback_mapping;
	}
	// The flag is only for this function.
	joypad.info.erase("mapping_handled");

	_set_joypad_mapping(joypad, mapping);
	return joypad;
}

// Lets go of everything held through a joypad that went away.
void Input::_forget_joypad_input(int in_device) {
	for (KeyValue<StringName, ActionState> &action : action_states) {
		if (action.value.device_states.erase(in_device)) {
			_update_action_cache(action.key, action.value);
		}
	}
	for (int i = 0; i < (int)JoyButton::MAX; i++) {
		joy_buttons_pressed.erase(_combine_device((JoyButton)i, in_device));
	}
	for (int i = 0; i < (int)JoyAxis::MAX; i++) {
		set_joy_axis(in_device, (JoyAxis)i, 0.0f);
	}
	_drop_motion_sensors(in_device);
	joy_touch.erase(in_device);
}

void Input::joy_connection_changed(int in_idx_arg, bool in_connected, const String &in_name_arg, const String &in_guid, const Dictionary &in_joypad_info) {
	_THREAD_SAFE_METHOD_
	if (!in_connected) {
		_forget_joypad_input(in_idx_arg);
	}
	joy_names[in_idx_arg] = in_connected ? _make_joypad(in_name_arg, in_guid, in_joypad_info) : Joypad();

	// Deferred, because some platforms report this from another thread.
	call_deferred("emit_signal", CACHED_NAME("joy_connection_changed"), in_idx_arg, in_connected);
}

bool Input::is_joy_known(int in_device_arg) {
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	return joypad && joypad->is_known;
}

String Input::get_joy_name(int in_idx_arg) {
	_THREAD_SAFE_METHOD_
	return joy_names[in_idx_arg].name;
}

String Input::get_joy_guid(int in_device_arg) const {
	RETURN_VALUE_IF(!joy_names.has(in_device_arg), "");
	return joy_names[in_device_arg].uid;
}

Dictionary Input::get_joy_info(int in_device_arg) const {
	RETURN_VALUE_IF(!joy_names.has(in_device_arg), Dictionary());
	return joy_names[in_device_arg].info;
}

TypedArray<int> Input::get_connected_joypads() {
	TypedArray<int> connected;
	for (const KeyValue<int, Joypad> &joypad : joy_names) {
		if (joypad.value.connected) {
			connected.push_back(joypad.key);
		}
	}
	return connected;
}

int Input::get_unused_joy_id() {
	for (int i = 0; i < JOYPADS_MAX; i++) {
		const Joypad *joypad = joy_names.getptr(i);
		if (!joypad || !joypad->connected) {
			return i;
		}
	}
	return -1;
}

bool Input::is_joy_button_pressed(int in_device_arg, JoyButton in_button) const {
	_THREAD_SAFE_METHOD_
	return !disable_input && joy_buttons_pressed.has(_combine_device(in_button, in_device_arg));
}

float Input::get_joy_axis(int in_device_arg, JoyAxis in_axis) const {
	_THREAD_SAFE_METHOD_
	if (disable_input) {
		return 0;
	}
	const JoyAxis axis = _combine_device(in_axis, in_device_arg);
	return _joy_axis.has(axis) ? _joy_axis[axis] : 0;
}

void Input::set_joy_axis(int in_device_arg, JoyAxis in_axis, float in_value) {
	_THREAD_SAFE_METHOD_
	_joy_axis[_combine_device(in_axis, in_device_arg)] = in_value;
}

void Input::_button_event(int in_device_arg, JoyButton in_index, bool in_pressed) {
	Ref<InputEventJoypadButton> event;
	event.instantiate();
	event->set_device(in_device_arg);
	event->set_button_index(in_index);
	event->set_pressed(in_pressed);
	parse_input_event(event);
}

void Input::_axis_event(int in_device_arg, JoyAxis in_axis, float in_value) {
	Ref<InputEventJoypadMotion> event;
	event.instantiate();
	event->set_device(in_device_arg);
	event->set_axis(in_axis);
	event->set_axis_value(in_value);
	parse_input_event(event);
}

void Input::joy_button(int in_device_arg, JoyButton in_button, bool in_pressed) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	Joypad &joypad = joy_names[in_device_arg];
	RETURN_IF_BAD_INDEX((int)in_button, (int)JoyButton::MAX);
	if (joypad.last_buttons[(size_t)in_button] == in_pressed) {
		return;
	}
	joypad.last_buttons[(size_t)in_button] = in_pressed;
	if (joypad.mapping == -1) {
		_button_event(in_device_arg, in_button, in_pressed);
		return;
	}

	const JoyEvent mapped = _get_mapped_button_event(map_db[joypad.mapping], in_button);
	if (mapped.type == TYPE_BUTTON) {
		_button_event(in_device_arg, (JoyButton)mapped.index, in_pressed);
	} else if (mapped.type == TYPE_AXIS) {
		_axis_event(in_device_arg, (JoyAxis)mapped.index, in_pressed ? mapped.value : 0.0);
	}
}

static JoyButton _opposite_dpad_button(JoyButton in_button) {
	switch (in_button) {
		case JoyButton::DPAD_UP:
			return JoyButton::DPAD_DOWN;
		case JoyButton::DPAD_DOWN:
			return JoyButton::DPAD_UP;
		case JoyButton::DPAD_LEFT:
			return JoyButton::DPAD_RIGHT;
		case JoyButton::DPAD_RIGHT:
			return JoyButton::DPAD_LEFT;
		default:
			return JoyButton::INVALID;
	}
}

// For an axis mapped to a button. A D-pad direction also lets go of the
// opposite one, because the axis cannot be on both sides.
void Input::_press_from_axis(int in_device, JoyButton in_button, bool in_pressed) {
	if (in_pressed != joy_buttons_pressed.has(_combine_device(in_button, in_device))) {
		_button_event(in_device, in_button, in_pressed);
	}
	const JoyButton opposite = _opposite_dpad_button(in_button);
	if (opposite != JoyButton::INVALID && joy_buttons_pressed.has(_combine_device(opposite, in_device))) {
		_button_event(in_device, opposite, false);
	}
}

void Input::joy_axis(int in_device_arg, JoyAxis in_axis, float in_value) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	RETURN_IF_BAD_INDEX((int)in_axis, (int)JoyAxis::MAX);
	Joypad &joypad = joy_names[in_device_arg];
	if (joypad.last_axis[(size_t)in_axis] == in_value) {
		return;
	}
	joypad.last_axis[(size_t)in_axis] = in_value;
	if (joypad.mapping == -1) {
		_axis_event(in_device_arg, in_axis, in_value);
		return;
	}

	JoyAxisRange range = FULL_AXIS;
	const JoyEvent mapped = _get_mapped_axis_event(map_db[joypad.mapping], in_axis, in_value, range);
	if (mapped.type == TYPE_BUTTON) {
		_press_from_axis(in_device_arg, (JoyButton)mapped.index, mapped.value > 0.5);
	} else if (mapped.type == TYPE_AXIS) {
		const JoyAxis axis = JoyAxis(mapped.index);
		float value = mapped.value;
#ifndef ANDROID_ENABLED // Android triggers already run from 0 to 1.
		const bool is_trigger = axis == JoyAxis::TRIGGER_LEFT || axis == JoyAxis::TRIGGER_RIGHT;
		if (range == FULL_AXIS && is_trigger) {
			value = 0.5f + value / 2.0f;
		}
#endif
		_axis_event(in_device_arg, axis, value);
	}
}

void Input::joy_hat(int in_device_arg, BitField<HatMask> in_val) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	const Joypad &joypad = joy_names[in_device_arg];

	// The D-pad in HatDir order, unless a mapping says otherwise.
	static const JoyButton DPAD[(size_t)HatDir::MAX] = { JoyButton::DPAD_UP, JoyButton::DPAD_RIGHT, JoyButton::DPAD_DOWN, JoyButton::DPAD_LEFT };
	JoyEvent map[(size_t)HatDir::MAX];
	for (int i = 0; i < (int)HatDir::MAX; i++) {
		map[i] = { TYPE_BUTTON, (int)DPAD[i], 0 };
	}
	if (joypad.mapping != -1) {
		_get_mapped_hat_events(map_db[joypad.mapping], (HatDir)0, map);
	}

	const int previous = joypad.hat_current;
	for (int direction = 0; direction < (int)HatDir::MAX; direction++) {
		const int bit = 1 << direction;
		const bool held = (int)in_val & bit;
		if (held == bool(previous & bit)) {
			continue;
		}
		if (map[direction].type == TYPE_BUTTON) {
			_button_event(in_device_arg, (JoyButton)map[direction].index, held);
		}
		if (map[direction].type == TYPE_AXIS) {
			_axis_event(in_device_arg, (JoyAxis)map[direction].index, held ? map[direction].value : 0.0);
		}
	}
	// Looked up again: the events above can run game code that moves the entry.
	joy_names[in_device_arg].hat_current = (int)in_val;
}

void Input::set_joy_features(int in_device_arg, JoypadFeatures *in_features) {
	Joypad *joypad = joy_names.getptr(in_device_arg);
	if (!joypad) {
		return;
	}
	joypad->features = in_features;
	_update_joypad_features(in_device_arg);
}

void Input::_update_joypad_features(int in_device_arg) {
	Joypad *joypad = joy_names.getptr(in_device_arg);
	if (!joypad || joypad->features == nullptr) {
		return;
	}
	if (joypad->features->has_joy_vibration()) {
		joypad->has_vibration = true;
	}
	if (joypad->features->has_joy_light()) {
		joypad->has_light = true;
	}
	if (joypad->features->has_joy_motion_sensors()) {
		_reset_motion_sensors(in_device_arg);
	}
	if (joypad->features->get_joy_num_touchpads() > 0) {
		joy_touch[in_device_arg].num_touchpads = joypad->features->get_joy_num_touchpads();
	}
}

void Input::set_joy_light(int in_device_arg, const Color &in_color) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	if (!joypad || !joypad->has_light || joypad->features == nullptr) {
		return;
	}
	joypad->features->set_joy_light(in_color.srgb_to_linear());
}

bool Input::has_joy_light(int in_device_arg) const {
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	return joypad && joypad->has_light;
}

void Input::_set_vibration(int in_device, float in_weak, float in_strong, float in_duration) {
	VibrationInfo vibration;
	vibration.weak_magnitude = in_weak;
	vibration.strong_magnitude = in_strong;
	vibration.duration = in_duration;
	vibration.timestamp = OS::get_singleton()->get_ticks_usec();
	joy_vibration[in_device] = vibration;
}

void Input::start_joy_vibration(int in_device_arg, float in_weak_magnitude, float in_strong_magnitude, float in_duration) {
	_THREAD_SAFE_METHOD_
	if (_should_ignore_joypad_events()) {
		return;
	}
	if (in_weak_magnitude < 0.f || in_weak_magnitude > 1.f || in_strong_magnitude < 0.f || in_strong_magnitude > 1.f) {
		return;
	}
	_set_vibration(in_device_arg, in_weak_magnitude, in_strong_magnitude, in_duration);
}

void Input::stop_joy_vibration(int in_device_arg) {
	_THREAD_SAFE_METHOD_
	_set_vibration(in_device_arg, 0, 0, 0);
}

Vector2 Input::get_joy_vibration_strength(int in_device_arg) {
	const VibrationInfo *vibration = joy_vibration.getptr(in_device_arg);
	return vibration ? Vector2(vibration->weak_magnitude, vibration->strong_magnitude) : Vector2();
}

uint64_t Input::get_joy_vibration_timestamp(int in_device_arg) {
	const VibrationInfo *vibration = joy_vibration.getptr(in_device_arg);
	return vibration ? vibration->timestamp : 0;
}

float Input::get_joy_vibration_duration(int in_device_arg) {
	const VibrationInfo *vibration = joy_vibration.getptr(in_device_arg);
	return vibration ? vibration->duration : 0.f;
}

float Input::get_joy_vibration_remaining_duration(int in_device_arg) {
	_THREAD_SAFE_METHOD_
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	const VibrationInfo *vibration = joy_vibration.getptr(in_device_arg);
	if (!joypad || !joypad->has_vibration || !vibration || vibration->duration < 0.f) {
		return 0.f;
	}
	if (vibration->weak_magnitude == 0.f && vibration->strong_magnitude == 0.f) {
		return 0.f;
	}
	// A duration of 0 means as long as SDL lets a rumble run.
	const float longest = 0xFFFF / 1000.f;
	const float duration = vibration->duration == 0.f || vibration->duration > longest ? longest : vibration->duration;
	return MAX(duration - (OS::get_singleton()->get_ticks_usec() - vibration->timestamp) / 1e6, 0.f);
}

bool Input::is_joy_vibrating(int in_device_arg) {
	return get_joy_vibration_remaining_duration(in_device_arg) > 0.0f;
}

bool Input::has_joy_vibration(int in_device_arg) const {
	_THREAD_SAFE_METHOD_
	const Joypad *joypad = joy_names.getptr(in_device_arg);
	return joypad != nullptr && joypad->has_vibration;
}

void Input::vibrate_handheld(int in_duration_ms, float in_amplitude) {
	OS::get_singleton()->vibrate_handheld(in_duration_ms, in_amplitude);
}
