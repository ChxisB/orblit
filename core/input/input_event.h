/**************************************************************************/
/*  input_event.h                                                         */

#pragma once

#include "core/input/input_enums.h"
#include "core/io/resource.h"
#include "core/os/keyboard.h"
#include "core/typedefs.h"

// What the engine reads from keyboards, mice, joypads, touch screens and MIDI devices.
// The main loop hands each event to the scene and to InputMap.

class Shortcut;
class String;
struct Transform2D;

class InputEvent : public Resource {
	ORBLIT_CLASS(InputEvent, Resource);

	int device = 0;
	ObjectID origin_id;

	// The out parameters mirror InputMap::event_get_action_status, which this forwards to.
	bool _try_read_action(const StringName &in_action_arg, bool in_exact_match, bool *out_pressed, float *out_strength, float *out_raw_strength) const;

protected:
	bool canceled = false;
	bool pressed = false;

	static void register_members();

	static const char *_bool_text(bool in_value) { return in_value ? "true" : "false"; }
	// A button is either fully down or fully up, so both strengths follow the pressed state.
	static void _write_button_match(bool in_pressed, bool *out_pressed, float *out_strength, float *out_raw_strength);

public:
	static constexpr int DEVICE_ID_EMULATION = -1;
	static constexpr int DEVICE_ID_INTERNAL = -2;
	static constexpr int DEVICE_ID_KEYBOARD = 16; // IDs 0-15 are reserved for joypads.
	static constexpr int DEVICE_ID_MOUSE = 32; // IDs 17-31 are reserved for multiple keyboard support in the future.

	void set_device(int in_device_arg) {
		device = in_device_arg;
		emit_changed();
	}
	int get_device() const { return device; }

	// A copy made while the event travels, as in xformed_by, keeps the identity of the event it came from.
	void set_origin_from(const InputEvent *in_event) { origin_id = in_event->get_origin_id(); }
	ObjectID get_origin_id() const { return origin_id.is_valid() ? origin_id : get_instance_id(); }

	bool is_action(const StringName &in_action_arg, bool in_exact_match = false) const;
	bool is_action_pressed(const StringName &in_action_arg, bool in_allow_echo = false, bool in_exact_match = false) const;
	bool is_action_released(const StringName &in_action_arg, bool in_exact_match = false) const;
	bool is_action_just_pressed_or_echo(const StringName &in_action_arg, bool in_exact_match = false) const;
	float get_action_strength(const StringName &in_action_arg, bool in_exact_match = false) const;
	float get_action_raw_strength(const StringName &in_action_arg, bool in_exact_match = false) const;

	bool is_canceled() const { return canceled; }
	bool is_pressed() const { return pressed && !canceled; }
	bool is_released() const { return !pressed && !canceled; }
	virtual bool is_echo() const { return false; }

	virtual String as_text() const = 0;

	// An event without a position travels unchanged.
	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const;

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const;

	virtual bool is_action_type() const { return false; }

	virtual bool accumulate(const Ref<InputEvent> &in_event) { return false; }

	virtual InputEventType get_type() const { return InputEventType::INVALID; }
};

class InputEventFromWindow : public InputEvent {
	ORBLIT_CLASS(InputEventFromWindow, InputEvent);

	int64_t window_id = 0;

protected:
	static void register_members();

	// Starts a transformed copy with the source device and window.
	template <typename T>
	Ref<T> _new_copy() const {
		Ref<T> copy;
		copy.instantiate();
		copy->set_device(get_device());
		copy->set_window_id(get_window_id());
		return copy;
	}

public:
	void set_window_id(int64_t in_id_arg) {
		window_id = in_id_arg;
		emit_changed();
	}
	int64_t get_window_id() const { return window_id; }
};

class InputEventWithModifiers : public InputEventFromWindow {
	ORBLIT_CLASS(InputEventWithModifiers, InputEventFromWindow);

	bool command_or_control_autoremap = false;

	bool shift_pressed = false;
	bool alt_pressed = false;
	bool meta_pressed = false; // "Command" on macOS, "Meta/Win" key on other platforms.
	bool ctrl_pressed = false;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	// A held event has to hold at least the modifiers of this binding.
	bool _accepts_modifiers(const InputEventWithModifiers &in_event, bool in_exact_match) const;

public:
	void set_command_or_control_autoremap(bool in_enabled);
	bool is_command_or_control_autoremap() const { return command_or_control_autoremap; }

	bool is_command_or_control_pressed() const;

	void set_shift_pressed(bool in_enabled) {
		shift_pressed = in_enabled;
		emit_changed();
	}
	bool is_shift_pressed() const { return shift_pressed; }

	void set_alt_pressed(bool in_enabled) {
		alt_pressed = in_enabled;
		emit_changed();
	}
	bool is_alt_pressed() const { return alt_pressed; }

	void set_ctrl_pressed(bool in_enabled);
	bool is_ctrl_pressed() const { return ctrl_pressed; }

	void set_meta_pressed(bool in_enabled);
	bool is_meta_pressed() const { return meta_pressed; }

	void set_modifiers_from_event(const InputEventWithModifiers *in_event);

	BitField<KeyModifierMask> get_modifiers_mask() const;

	virtual String as_text() const override;
	virtual String _to_string() override { return as_text(); }
};

class InputEventKey : public InputEventWithModifiers {
	ORBLIT_CLASS(InputEventKey, InputEventWithModifiers);

	Key keycode = Key::NONE; // Key enum, without modifier masks.
	Key physical_keycode = Key::NONE;
	Key key_label = Key::NONE;
	uint32_t unicode = 0;
	KeyLocation location = KeyLocation::UNSPECIFIED;

	bool echo = false; // True for the repeats of a held key.

	// Compares the first code this binding has: label alone, then keycode, then physical key.
	bool _is_same_key(const InputEventKey &in_key) const;
	String _with_modifiers_text(const String &in_key_text) const;

protected:
	static void register_members();

public:
	void set_pressed(bool in_pressed) {
		pressed = in_pressed;
		emit_changed();
	}

	void set_keycode(Key in_keycode) {
		keycode = in_keycode;
		emit_changed();
	}
	Key get_keycode() const { return keycode; }

	void set_physical_keycode(Key in_keycode) {
		physical_keycode = in_keycode;
		emit_changed();
	}
	Key get_physical_keycode() const { return physical_keycode; }

	void set_key_label(Key in_key_label) {
		key_label = in_key_label;
		emit_changed();
	}
	Key get_key_label() const { return key_label; }

	void set_unicode(char32_t in_unicode) {
		unicode = in_unicode;
		emit_changed();
	}
	char32_t get_unicode() const { return unicode; }

	void set_location(KeyLocation in_key_location) {
		location = in_key_location;
		emit_changed();
	}
	KeyLocation get_location() const { return location; }

	void set_echo(bool in_enable) {
		echo = in_enable;
		emit_changed();
	}
	virtual bool is_echo() const override { return echo; }

	Key get_keycode_with_modifiers() const { return keycode | get_modifiers_mask(); }
	Key get_physical_keycode_with_modifiers() const { return physical_keycode | get_modifiers_mask(); }
	Key get_key_label_with_modifiers() const { return key_label | get_modifiers_mask(); }

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const override;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const override;

	virtual bool is_action_type() const override { return true; }

	virtual String as_text_physical_keycode() const;
	virtual String as_text_keycode() const;
	virtual String as_text_key_label() const;
	virtual String as_text_location() const;
	virtual String as_text() const override;
	virtual String _to_string() override;

	static Ref<InputEventKey> create_reference(Key in_keycode_with_modifier_masks, bool in_physical = false);

	InputEventType get_type() const final override { return InputEventType::KEY; }

	InputEventKey();
};

class InputEventMouse : public InputEventWithModifiers {
	ORBLIT_CLASS(InputEventMouse, InputEventWithModifiers);

	BitField<MouseButtonMask> button_mask = MouseButtonMask::NONE;

	Vector2 pos;
	Vector2 global_pos;

protected:
	static void register_members();

	// Returns nullptr for a button that has no name.
	static const char *_button_description(MouseButton in_button);

public:
	void set_button_mask(BitField<MouseButtonMask> in_mask_arg) {
		button_mask = in_mask_arg;
		emit_changed();
	}
	BitField<MouseButtonMask> get_button_mask() const { return button_mask; }

	void set_position(const Vector2 &in_pos_arg) { pos = in_pos_arg; }
	Vector2 get_position() const { return pos; }

	void set_global_position(const Vector2 &in_global_pos) { global_pos = in_global_pos; }
	Vector2 get_global_position() const { return global_pos; }

	InputEventMouse();
};

class InputEventMouseButton : public InputEventMouse {
	ORBLIT_CLASS(InputEventMouseButton, InputEventMouse);

	float factor = 1;
	MouseButton button_index = MouseButton::NONE;
	bool double_click = false;

protected:
	static void register_members();

public:
	void set_factor(float in_factor) { factor = in_factor; }
	float get_factor() const { return factor; }

	void set_button_index(MouseButton in_index) {
		button_index = in_index;
		emit_changed();
	}
	MouseButton get_button_index() const { return button_index; }

	void set_pressed(bool in_pressed) { pressed = in_pressed; }
	void set_canceled(bool in_canceled) { canceled = in_canceled; }

	void set_double_click(bool in_double_click) { double_click = in_double_click; }
	bool is_double_click() const { return double_click; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const override;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const override;

	virtual bool is_action_type() const override { return true; }
	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::MOUSE_BUTTON; }
};

class InputEventMouseMotion : public InputEventMouse {
	ORBLIT_CLASS(InputEventMouseMotion, InputEventMouse);

	Vector2 tilt;
	float pressure = 0;
	Vector2 relative;
	Vector2 screen_relative;
	Vector2 velocity;
	Vector2 screen_velocity;
	bool pen_inverted = false;

	// Two motions merge only while the window and everything held stay the same.
	bool _can_absorb(const InputEventMouseMotion &in_motion) const;

protected:
	static void register_members();

public:
	void set_tilt(const Vector2 &in_tilt) { tilt = in_tilt; }
	Vector2 get_tilt() const { return tilt; }

	void set_pressure(float in_pressure) { pressure = in_pressure; }
	float get_pressure() const { return pressure; }

	void set_pen_inverted(bool in_inverted) { pen_inverted = in_inverted; }
	bool get_pen_inverted() const { return pen_inverted; }

	void set_relative(const Vector2 &in_relative) { relative = in_relative; }
	Vector2 get_relative() const { return relative; }

	void set_relative_screen_position(const Vector2 &in_relative) { screen_relative = in_relative; }
	Vector2 get_relative_screen_position() const { return screen_relative; }

	void set_velocity(const Vector2 &in_velocity) { velocity = in_velocity; }
	Vector2 get_velocity() const { return velocity; }

	void set_screen_velocity(const Vector2 &in_velocity) { screen_velocity = in_velocity; }
	Vector2 get_screen_velocity() const { return screen_velocity; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;
	virtual String as_text() const override;
	virtual String _to_string() override;

	virtual bool accumulate(const Ref<InputEvent> &in_event) override;

	InputEventType get_type() const final override { return InputEventType::MOUSE_MOTION; }
};

class InputEventJoypadMotion : public InputEvent {
	ORBLIT_CLASS(InputEventJoypadMotion, InputEvent);

	JoyAxis axis = (JoyAxis)0;
	float axis_value = 0; // From -1 to 1.

protected:
	static void register_members();

public:
	void set_axis(JoyAxis in_axis);
	JoyAxis get_axis() const { return axis; }

	void set_axis_value(float in_value);
	float get_axis_value() const { return axis_value; }

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const override;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const override;

	virtual bool is_action_type() const override { return true; }
	virtual String as_text() const override;
	virtual String _to_string() override;

	// The default device ID is `InputMap::ALL_DEVICES`.
	static Ref<InputEventJoypadMotion> create_reference(JoyAxis in_axis, float in_value, int in_device_arg = -1);

	InputEventType get_type() const final override { return InputEventType::JOY_MOTION; }
};

class InputEventJoypadButton : public InputEvent {
	ORBLIT_CLASS(InputEventJoypadButton, InputEvent);

	JoyButton button_index = (JoyButton)0;

protected:
	static void register_members();

public:
	void set_button_index(JoyButton in_index) {
		button_index = in_index;
		emit_changed();
	}
	JoyButton get_button_index() const { return button_index; }

	void set_pressed(bool in_pressed) { pressed = in_pressed; }

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const override;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const override;

	virtual bool is_action_type() const override { return true; }

	virtual String as_text() const override;
	virtual String _to_string() override;

	// The default device ID is `InputMap::ALL_DEVICES`.
	static Ref<InputEventJoypadButton> create_reference(JoyButton in_btn_index, int in_device_arg = -1);

	InputEventType get_type() const final override { return InputEventType::JOY_BUTTON; }
};

class InputEventScreenTouch : public InputEventFromWindow {
	ORBLIT_CLASS(InputEventScreenTouch, InputEventFromWindow);

	int index = 0;
	Vector2 pos;
	bool double_tap = false;
	bool long_press = false;

protected:
	static void register_members();

public:
	void set_index(int in_index) { index = in_index; }
	int get_index() const { return index; }

	void set_position(const Vector2 &in_pos_arg) { pos = in_pos_arg; }
	Vector2 get_position() const { return pos; }

	void set_pressed(bool in_pressed) { pressed = in_pressed; }
	void set_canceled(bool in_canceled) { canceled = in_canceled; }

	void set_double_tap(bool in_double_tap) { double_tap = in_double_tap; }
	bool is_double_tap() const { return double_tap; }

	void set_long_press(bool in_long_press) { long_press = in_long_press; }
	bool is_long_press() const { return long_press; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;
	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::SCREEN_TOUCH; }
};

class InputEventScreenDrag : public InputEventFromWindow {
	ORBLIT_CLASS(InputEventScreenDrag, InputEventFromWindow);

	int index = 0;
	Vector2 pos;
	Vector2 relative;
	Vector2 screen_relative;
	Vector2 velocity;
	Vector2 screen_velocity;
	Vector2 tilt;
	float pressure = 0;
	bool pen_inverted = false;

protected:
	static void register_members();

public:
	void set_index(int in_index) { index = in_index; }
	int get_index() const { return index; }

	void set_tilt(const Vector2 &in_tilt) { tilt = in_tilt; }
	Vector2 get_tilt() const { return tilt; }

	void set_pressure(float in_pressure) { pressure = in_pressure; }
	float get_pressure() const { return pressure; }

	void set_pen_inverted(bool in_inverted) { pen_inverted = in_inverted; }
	bool get_pen_inverted() const { return pen_inverted; }

	void set_position(const Vector2 &in_pos_arg) { pos = in_pos_arg; }
	Vector2 get_position() const { return pos; }

	void set_relative(const Vector2 &in_relative) { relative = in_relative; }
	Vector2 get_relative() const { return relative; }

	void set_relative_screen_position(const Vector2 &in_relative) { screen_relative = in_relative; }
	Vector2 get_relative_screen_position() const { return screen_relative; }

	void set_velocity(const Vector2 &in_velocity) { velocity = in_velocity; }
	Vector2 get_velocity() const { return velocity; }

	void set_screen_velocity(const Vector2 &in_velocity) { screen_velocity = in_velocity; }
	Vector2 get_screen_velocity() const { return screen_velocity; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;
	virtual String as_text() const override;
	virtual String _to_string() override;

	virtual bool accumulate(const Ref<InputEvent> &in_event) override;

	InputEventType get_type() const final override { return InputEventType::SCREEN_DRAG; }
};

class InputEventAction : public InputEvent {
	ORBLIT_CLASS(InputEventAction, InputEvent);

	StringName action;
	float strength = 1.0f;
	int event_index = -1;

protected:
	static void register_members();

public:
	void set_action(const StringName &in_action_arg) { action = in_action_arg; }
	StringName get_action() const { return action; }

	void set_pressed(bool in_pressed) { pressed = in_pressed; }

	void set_strength(float in_strength) { strength = CLAMP(in_strength, 0.0f, 1.0f); }
	float get_strength() const { return strength; }

	void set_event_index(int in_index) { event_index = in_index; }
	int get_event_index() const { return event_index; }

	virtual bool is_action(const StringName &in_action_arg) const { return action == in_action_arg; }

	virtual bool action_match(const Ref<InputEvent> &in_event, bool in_exact_match, float in_deadzone, bool *out_pressed, float *out_strength, float *out_raw_strength) const override;
	virtual bool is_match(const Ref<InputEvent> &in_event, bool in_exact_match = true) const override;

	virtual bool is_action_type() const override { return true; }

	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::ACTION; }
};

class InputEventGesture : public InputEventWithModifiers {
	ORBLIT_CLASS(InputEventGesture, InputEventWithModifiers);

	Vector2 pos;

protected:
	static void register_members();

public:
	void set_position(const Vector2 &in_pos_arg) { pos = in_pos_arg; }
	Vector2 get_position() const { return pos; }
};

class InputEventMagnifyGesture : public InputEventGesture {
	ORBLIT_CLASS(InputEventMagnifyGesture, InputEventGesture);

	real_t factor = 1.0;

protected:
	static void register_members();

public:
	void set_factor(real_t in_factor) { factor = in_factor; }
	real_t get_factor() const { return factor; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;
	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::MAGNIFY_GESTURE; }
};

class InputEventPanGesture : public InputEventGesture {
	ORBLIT_CLASS(InputEventPanGesture, InputEventGesture);

	Vector2 delta;

protected:
	static void register_members();

public:
	void set_delta(const Vector2 &in_delta_arg) { delta = in_delta_arg; }
	Vector2 get_delta() const { return delta; }

	virtual RequiredResult<InputEvent> xformed_by(const Transform2D &in_xform, const Vector2 &in_local_ofs = Vector2()) const override;
	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::PAN_GESTURE; }
};

class InputEventMIDI : public InputEvent {
	ORBLIT_CLASS(InputEventMIDI, InputEvent);

	int channel = 0;
	MIDIMessage message = MIDIMessage::NONE;
	int pitch = 0;
	int velocity = 0;
	int instrument = 0;
	int pressure = 0;
	int controller_number = 0;
	int controller_value = 0;

protected:
	static void register_members();

public:
	void set_channel(const int in_channel) { channel = in_channel; }
	int get_channel() const { return channel; }

	void set_message(const MIDIMessage in_message) { message = in_message; }
	MIDIMessage get_message() const { return message; }

	void set_pitch(const int in_pitch) { pitch = in_pitch; }
	int get_pitch() const { return pitch; }

	void set_velocity(const int in_velocity) { velocity = in_velocity; }
	int get_velocity() const { return velocity; }

	void set_instrument(const int in_instrument) { instrument = in_instrument; }
	int get_instrument() const { return instrument; }

	void set_pressure(const int in_pressure) { pressure = in_pressure; }
	int get_pressure() const { return pressure; }

	void set_controller_number(const int in_controller_number) { controller_number = in_controller_number; }
	int get_controller_number() const { return controller_number; }

	void set_controller_value(const int in_controller_value) { controller_value = in_controller_value; }
	int get_controller_value() const { return controller_value; }

	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::MIDI; }
};

class InputEventShortcut : public InputEvent {
	ORBLIT_CLASS(InputEventShortcut, InputEvent);

	Ref<Shortcut> shortcut;

protected:
	static void register_members();

public:
	void set_shortcut(Ref<Shortcut> in_shortcut);
	Ref<Shortcut> get_shortcut();

	virtual String as_text() const override;
	virtual String _to_string() override;

	InputEventType get_type() const final override { return InputEventType::SHORTCUT; }

	InputEventShortcut();
};
