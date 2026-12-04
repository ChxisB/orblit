/**************************************************************************/
/*  android_input_handler.h                                               */

#pragma once

#include "core/input/input_event.h"

// This class encapsulates all the handling of input events that come from the Android UI thread.
// Remarks:
// - It's not thread-safe by itself, so its functions must only be called on a single thread, which is the Android UI thread.
// - Its functions must only call thread-safe methods.
class AndroidInputHandler {
public:
	struct TouchPos {
		int id = 0;
		Point2 pos;
		float pressure = 0;
		Vector2 tilt;
		bool double_tap = false;
		bool long_press = false;
	};

	struct MouseEventInfo {
		bool valid = false;
		Point2 pos;
	};

	enum {
		JOY_EVENT_BUTTON = 0,
		JOY_EVENT_AXIS = 1,
		JOY_EVENT_HAT = 2
	};

	struct JoypadEvent {
		int device = 0;
		int type = 0;
		int index = 0; // Can be either JoyAxis or JoyButton.
		bool pressed = false;
		float value = 0;
		BitField<HatMask> hat = HatMask::CENTER;
	};

private:
	bool alt_mem = false;
	bool shift_mem = false;
	bool control_mem = false;
	bool meta_mem = false;

	BitField<MouseButtonMask> buttons_state = MouseButtonMask::NONE;

	Vector<TouchPos> touch;
	MouseEventInfo mouse_event_info;
	Point2 hover_prev_pos; // needed to calculate the relative position on hover events

	void _set_key_modifier_state(Ref<InputEventWithModifiers> ev, Key in_keycode);

	static MouseButton _button_index_from_mask(BitField<MouseButtonMask> button_mask);
	static BitField<MouseButtonMask> _android_button_mask_to_orblit_button_mask(int android_button_mask);

	void _wheel_button_click(BitField<MouseButtonMask> event_buttons_mask, const Ref<InputEventMouseButton> &ev, MouseButton wheel_button, float factor);

	void _parse_mouse_event_info(BitField<MouseButtonMask> event_buttons_mask, bool in_pressed, bool in_canceled, bool in_double_click, bool in_source_mouse_relative, bool in_emulated);

	void _release_mouse_event_info(bool in_source_mouse_relative = false, bool emulated = false);

	void _cancel_mouse_event_info(bool in_source_mouse_relative = false, bool emulated = false);

	void _parse_all_touch(bool in_pressed, bool in_canceled = false);

	void _release_all_touch();

	void _cancel_all_touch();

public:
	void process_mouse_event(int in_event_action, int in_event_android_buttons_mask, Point2 in_event_pos, Vector2 in_delta_arg, bool in_double_click, bool in_source_mouse_relative, float in_pressure, Vector2 in_tilt, bool in_emulated);
	void process_touch_event(int in_event, int in_pointer, const Vector<TouchPos> &in_points_arg);
	void process_magnify(Point2 in_pos_arg, float in_factor);
	void process_pan(Point2 in_pos_arg, Vector2 in_delta_arg);
	void process_joy_event(JoypadEvent in_event);
	void process_key_event(int in_physical_keycode, int in_unicode, int in_key_label, bool in_pressed, bool in_echo);
};
