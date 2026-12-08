/**************************************************************************/
/*  virtual_joystick.h                                                    */

#pragma once

#include "scene/ui/control.h"

class VirtualJoystick : public Control {
	ORBLIT_CLASS(VirtualJoystick, Control);

public:
	enum JoystickMode {
		JOYSTICK_FIXED,
		JOYSTICK_DYNAMIC,
		JOYSTICK_FOLLOWING,
	};

	enum VisibilityMode {
		VISIBILITY_ALWAYS,
		VISIBILITY_WHEN_TOUCHED,
	};

	enum SnapMode {
		SNAP_NONE,
		SNAP_FOUR,
		SNAP_EIGHT,
	};

private:
	JoystickMode joystick_mode = JOYSTICK_FIXED;
	float joystick_size = 100.0f;
	float tip_size = 50.0f;
	float deadzone_ratio = 0.0f;
	float clampzone_ratio = 1.0f;
	Vector2 initial_offset_ratio = Vector2(0.5, 0.5);
	StringName action_left = "ui_left";
	StringName action_right = "ui_right";
	StringName action_up = "ui_up";
	StringName action_down = "ui_down";
	VisibilityMode visibility = VISIBILITY_ALWAYS;
	SnapMode snap = SNAP_NONE;
	Rect2 active_region_ratio = Rect2(0, 0, 1, 1);
	bool hide_on_device_input = false;
	bool hidden_by_device = false;
	int haptic_press_ms = 0;
	float haptic_press_amplitude = -1.0f;
	StringName action_touch;
	StringName action_threshold;
	StringName action_release;
	StringName action_tap;
	float threshold_ratio = 0.9f;
	float response_curve = 1.0f;

	struct ThemeCache {
		Ref<StyleBox> normal_joystick;
		Ref<StyleBox> normal_tip;
		Ref<StyleBox> pressed_joystick;
		Ref<StyleBox> pressed_tip;
	} theme_cache;

	bool is_pressed = false;
	bool has_input = false;
	bool has_moved = false;
	Vector2 raw_input_vector;
	Vector2 input_vector;
	bool is_flick_canceled = false;
	int touch_index = -1;

	Vector2 joystick_pos;
	Vector2 tip_pos;

	void _update_joystick(const Vector2 &in_pos_arg);
	void _handle_input_actions();
	void _reset();
	bool _in_active_region(const Point2 &in_pos_arg) const;
	void _press(const Point2 &in_pos_arg, int in_index);
	void _set_action(const StringName &in_action_arg, bool in_held);
	void _pulse_action(const StringName &in_action_arg);

protected:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual void input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);
	static void register_members();

public:
	Vector2 get_joystick_position() const;

	void set_joystick_mode(JoystickMode in_mode);
	JoystickMode get_joystick_mode() const;

	void set_joystick_size(float in_size_arg);
	float get_joystick_size() const;

	void set_tip_size(float in_size_arg);
	float get_tip_size() const;

	void set_deadzone_ratio(float in_ratio);
	float get_deadzone_ratio() const;

	void set_clampzone_ratio(float in_ratio);
	float get_clampzone_ratio() const;

	void set_initial_offset_ratio(const Vector2 &in_ratio);
	Vector2 get_initial_offset_ratio() const;

	void set_action_left(const StringName &in_action_arg);
	StringName get_action_left() const;
	void set_action_right(const StringName &in_action_arg);
	StringName get_action_right() const;
	void set_action_up(const StringName &in_action_arg);
	StringName get_action_up() const;
	void set_action_down(const StringName &in_action_arg);
	StringName get_action_down() const;

	void set_visibility_mode(VisibilityMode in_mode);
	VisibilityMode get_visibility_mode() const;

	Vector2 get_value() const;
	bool is_active() const;
	bool is_past_threshold() const;

	void set_snap(SnapMode in_snap);
	SnapMode get_snap() const;

	void set_active_region_ratio(const Rect2 &in_ratio);
	Rect2 get_active_region_ratio() const;

	void set_hide_on_device_input(bool in_hide);
	bool is_hiding_on_device_input() const;

	void set_haptic_press_ms(int in_ms);
	int get_haptic_press_ms() const;
	void set_haptic_press_amplitude(float in_amplitude);
	float get_haptic_press_amplitude() const;

	void set_action_touch(const StringName &in_action_arg);
	StringName get_action_touch() const;
	void set_action_threshold(const StringName &in_action_arg);
	StringName get_action_threshold() const;
	void set_action_release(const StringName &in_action_arg);
	StringName get_action_release() const;
	void set_action_tap(const StringName &in_action_arg);
	StringName get_action_tap() const;
	void set_threshold_ratio(float in_ratio);
	float get_threshold_ratio() const;

	void set_response_curve(float in_curve);
	float get_response_curve() const;
};

DECLARE_VARIANT_ENUM(VirtualJoystick::JoystickMode);
DECLARE_VARIANT_ENUM(VirtualJoystick::VisibilityMode);
DECLARE_VARIANT_ENUM(VirtualJoystick::SnapMode);
