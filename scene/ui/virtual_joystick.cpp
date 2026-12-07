/**************************************************************************/
/*  virtual_joystick.cpp                                                  */

#include "virtual_joystick.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"

// Axis drift stays below this, so a resting gamepad does not hide the stick.
static constexpr float DEVICE_AXIS_THRESHOLD = 0.5f;

static Vector2 snap_direction(const Vector2 &in_direction, VirtualJoystick::SnapMode in_snap) {
	if (in_snap == VirtualJoystick::SNAP_NONE) {
		return in_direction;
	}
	const float step = in_snap == VirtualJoystick::SNAP_FOUR ? Math::PI / 2 : Math::PI / 4;
	return Vector2::from_angle(Math::round(in_direction.angle() / step) * step);
}

static bool is_device_input(const Ref<InputEvent> &in_event) {
	// A touch makes an emulated mouse press. It would hide the stick it just showed.
	if (in_event->get_device() == InputEvent::DEVICE_ID_EMULATION) {
		return false;
	}
	Ref<InputEventJoypadMotion> motion = in_event;
	if (motion.is_valid()) {
		return Math::abs(motion->get_axis_value()) > DEVICE_AXIS_THRESHOLD;
	}
	Ref<InputEventKey> key = in_event;
	Ref<InputEventMouseButton> mouse = in_event;
	Ref<InputEventJoypadButton> pad = in_event;
	return (key.is_valid() || mouse.is_valid() || pad.is_valid()) && in_event->is_pressed();
}

void VirtualJoystick::gui_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		if (touch->is_pressed()) {
			_press(touch->get_position(), touch->get_index());
		} else if (touch->get_index() == touch_index) {
			is_pressed = false;
			emit_signal(CACHED_NAME("released"), input_vector);
			_pulse_action(action_release);

			if (!is_flick_canceled && !has_moved) {
				emit_signal(CACHED_NAME("tapped"));
				_pulse_action(action_tap);
			} else if (has_input && has_moved) {
				emit_signal(CACHED_NAME("flicked"), input_vector);
			}
			_reset();
		}
	}

	Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid() && drag->get_index() == touch_index) {
		has_moved = true;
		_update_joystick(drag->get_position());
	}
}

void VirtualJoystick::input(const Ref<InputEvent> &in_event) {
	if (!hide_on_device_input || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// A touch is shown here, before gui_input sees it, so the same touch presses the stick.
	Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid()) {
		// Only undo a hide this stick made. A game may have hidden it on purpose.
		if (hidden_by_device) {
			hidden_by_device = false;
			set_visible(true);
		}
	} else if (is_device_input(in_event) && is_visible()) {
		hidden_by_device = true;
		set_visible(false);
	}
}

void VirtualJoystick::_press(const Point2 &in_pos_arg, int in_index) {
	if (touch_index != -1 || !has_point(in_pos_arg) || !_in_active_region(in_pos_arg)) {
		return;
	}
	const bool moves_base = joystick_mode != JOYSTICK_FIXED;
	const Rect2 base_rect = Rect2(joystick_pos - Vector2(0.5, 0.5) * joystick_size, Vector2(joystick_size, joystick_size));
	if (!moves_base && !base_rect.has_point(in_pos_arg)) {
		return;
	}
	if (moves_base) {
		joystick_pos = in_pos_arg;
	}

	emit_signal(SCENE_NAME(pressed));
	if (haptic_press_ms > 0) {
		Input::get_singleton()->vibrate_handheld(haptic_press_ms, haptic_press_amplitude);
	}

	is_pressed = true;
	touch_index = in_index;
	_set_action(action_touch, true);
	_update_joystick(in_pos_arg);
}

void VirtualJoystick::_set_action(const StringName &in_action_arg, bool in_held) {
	// An empty name leaves the trigger unused. The editor has no project actions.
	if (in_action_arg.is_empty() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (!InputMap::get_singleton()->has_action(in_action_arg)) {
		// shortcut: only the first missing name is reported, upgrade to one warning per name when a project needs it.
		PRINT_WARNING_ONCE(vformat("VirtualJoystick action \"%s\" is not in the input map.", in_action_arg));
		return;
	}
	Input *input = Input::get_singleton();
	if (in_held) {
		input->action_press(in_action_arg);
	} else if (input->is_action_pressed(in_action_arg)) {
		input->action_release(in_action_arg);
	}
}

void VirtualJoystick::_pulse_action(const StringName &in_action_arg) {
	_set_action(in_action_arg, true);
	_set_action(in_action_arg, false);
}

bool VirtualJoystick::_in_active_region(const Point2 &in_pos_arg) const {
	const Size2 size = get_size();
	return Rect2(active_region_ratio.position * size, active_region_ratio.size * size).has_point(in_pos_arg);
}

void VirtualJoystick::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			if (!Engine::get_singleton()->is_editor_hint() && visibility == VISIBILITY_WHEN_TOUCHED && !is_pressed) {
				return;
			}

			Rect2 rect_joystick = Rect2(joystick_pos - Vector2(0.5, 0.5) * joystick_size, Vector2(joystick_size, joystick_size));
			draw_style_box(is_pressed ? theme_cache.pressed_joystick : theme_cache.normal_joystick, rect_joystick);

			Rect2 rect_tip = Rect2(tip_pos - Vector2(0.5, 0.5) * tip_size, Vector2(tip_size, tip_size));
			draw_style_box(is_pressed ? theme_cache.pressed_tip : theme_cache.normal_tip, rect_tip);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			joystick_pos = get_size() * initial_offset_ratio;
			tip_pos = joystick_pos;
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_EXIT_STAGE: {
			// A hidden or removed stick gets no release, so a held touch would stay held.
			if (in_what == NOTIFICATION_VISIBILITY_CHANGED && is_visible_in_stage()) {
				break;
			}
			_reset();
		} break;

		case NOTIFICATION_RESIZED: {
			_reset();
		} break;
	}
}

void VirtualJoystick::_update_joystick(const Vector2 &in_pos_arg) {
	Vector2 offset = in_pos_arg - joystick_pos;
	float length = offset.length();
	Vector2 direction = offset.normalized();

	float clampzone_radius = joystick_size * 0.5f * clampzone_ratio;

	if (joystick_mode == JOYSTICK_FOLLOWING && length > clampzone_radius && has_point(in_pos_arg)) {
		joystick_pos = in_pos_arg - direction * clampzone_radius;
	}

	if (length > clampzone_radius) {
		length = clampzone_radius;
		offset = direction * length;
	}

	tip_pos = joystick_pos + offset;

	bool was_pressed = has_input;
	raw_input_vector = offset / clampzone_radius;
	if (length > deadzone_ratio * clampzone_radius) {
		has_input = true;
		float scaled = Math::inverse_lerp(deadzone_ratio * clampzone_radius, clampzone_radius, length);
		scaled = Math::pow(scaled, response_curve);
		input_vector = snap_direction(direction, snap) * scaled;
	} else {
		has_input = false;
		input_vector = Vector2();
	}

	if (!is_flick_canceled && was_pressed && !has_input) {
		is_flick_canceled = true;
		emit_signal(CACHED_NAME("flick_canceled"));
	} else if (is_flick_canceled && !was_pressed && has_input) {
		is_flick_canceled = false;
	}

	_set_action(action_threshold, is_past_threshold());
	_handle_input_actions();

	queue_redraw();
}

void VirtualJoystick::_handle_input_actions() {
	Input *input = Input::get_singleton();

	if (input_vector.x >= 0.0f && input->is_action_pressed(action_left)) {
		input->action_release(action_left);
	}
	if (input_vector.x <= 0.0f && input->is_action_pressed(action_right)) {
		input->action_release(action_right);
	}
	if (input_vector.y >= 0.0f && input->is_action_pressed(action_up)) {
		input->action_release(action_up);
	}
	if (input_vector.y <= 0.0f && input->is_action_pressed(action_down)) {
		input->action_release(action_down);
	}

	if (input_vector.x < 0.0f) {
		input->action_press(action_left, -input_vector.x);
	} else if (input_vector.x > 0.0f) {
		input->action_press(action_right, input_vector.x);
	}
	if (input_vector.y < 0.0f) {
		input->action_press(action_up, -input_vector.y);
	} else if (input_vector.y > 0.0f) {
		input->action_press(action_down, input_vector.y);
	}
}

void VirtualJoystick::_reset() {
	is_pressed = false;
	has_input = false;
	has_moved = false;
	raw_input_vector = Vector2();
	input_vector = Vector2();
	is_flick_canceled = false;
	touch_index = -1;
	joystick_pos = get_size() * initial_offset_ratio;
	tip_pos = joystick_pos;

	_set_action(action_touch, false);
	_set_action(action_threshold, false);
	if (!Engine::get_singleton()->is_editor_hint()) {
		// Only release actions when not currently in the editor.
		// Custom input actions are not defined while in the editor,
		// so this would lead to error spam due to unknown input actions.
		Input *input = Input::get_singleton();
		for (const StringName &action : { action_left, action_right, action_down, action_up }) {
			if (input->is_action_pressed(action)) {
				input->action_release(action);
			}
		}
	}

	queue_redraw();
}

void VirtualJoystick::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_joystick_mode", "mode"), &VirtualJoystick::set_joystick_mode);
	ClassRegistry::bind_method(D_METHOD("get_joystick_mode"), &VirtualJoystick::get_joystick_mode);

	ClassRegistry::bind_method(D_METHOD("set_joystick_size", "size"), &VirtualJoystick::set_joystick_size);
	ClassRegistry::bind_method(D_METHOD("get_joystick_size"), &VirtualJoystick::get_joystick_size);

	ClassRegistry::bind_method(D_METHOD("set_tip_size", "size"), &VirtualJoystick::set_tip_size);
	ClassRegistry::bind_method(D_METHOD("get_tip_size"), &VirtualJoystick::get_tip_size);

	ClassRegistry::bind_method(D_METHOD("set_deadzone_ratio", "ratio"), &VirtualJoystick::set_deadzone_ratio);
	ClassRegistry::bind_method(D_METHOD("get_deadzone_ratio"), &VirtualJoystick::get_deadzone_ratio);

	ClassRegistry::bind_method(D_METHOD("set_clampzone_ratio", "ratio"), &VirtualJoystick::set_clampzone_ratio);
	ClassRegistry::bind_method(D_METHOD("get_clampzone_ratio"), &VirtualJoystick::get_clampzone_ratio);

	ClassRegistry::bind_method(D_METHOD("set_initial_offset_ratio", "ratio"), &VirtualJoystick::set_initial_offset_ratio);
	ClassRegistry::bind_method(D_METHOD("get_initial_offset_ratio"), &VirtualJoystick::get_initial_offset_ratio);

	ClassRegistry::bind_method(D_METHOD("set_action_left", "action"), &VirtualJoystick::set_action_left);
	ClassRegistry::bind_method(D_METHOD("get_action_left"), &VirtualJoystick::get_action_left);

	ClassRegistry::bind_method(D_METHOD("set_action_right", "action"), &VirtualJoystick::set_action_right);
	ClassRegistry::bind_method(D_METHOD("get_action_right"), &VirtualJoystick::get_action_right);

	ClassRegistry::bind_method(D_METHOD("set_action_up", "action"), &VirtualJoystick::set_action_up);
	ClassRegistry::bind_method(D_METHOD("get_action_up"), &VirtualJoystick::get_action_up);

	ClassRegistry::bind_method(D_METHOD("set_action_down", "action"), &VirtualJoystick::set_action_down);
	ClassRegistry::bind_method(D_METHOD("get_action_down"), &VirtualJoystick::get_action_down);

	ClassRegistry::bind_method(D_METHOD("set_action_touch", "action"), &VirtualJoystick::set_action_touch);
	ClassRegistry::bind_method(D_METHOD("get_action_touch"), &VirtualJoystick::get_action_touch);

	ClassRegistry::bind_method(D_METHOD("set_action_threshold", "action"), &VirtualJoystick::set_action_threshold);
	ClassRegistry::bind_method(D_METHOD("get_action_threshold"), &VirtualJoystick::get_action_threshold);

	ClassRegistry::bind_method(D_METHOD("set_action_release", "action"), &VirtualJoystick::set_action_release);
	ClassRegistry::bind_method(D_METHOD("get_action_release"), &VirtualJoystick::get_action_release);

	ClassRegistry::bind_method(D_METHOD("set_action_tap", "action"), &VirtualJoystick::set_action_tap);
	ClassRegistry::bind_method(D_METHOD("get_action_tap"), &VirtualJoystick::get_action_tap);

	ClassRegistry::bind_method(D_METHOD("set_threshold_ratio", "ratio"), &VirtualJoystick::set_threshold_ratio);
	ClassRegistry::bind_method(D_METHOD("get_threshold_ratio"), &VirtualJoystick::get_threshold_ratio);
	ClassRegistry::bind_method(D_METHOD("set_response_curve", "curve"), &VirtualJoystick::set_response_curve);
	ClassRegistry::bind_method(D_METHOD("get_response_curve"), &VirtualJoystick::get_response_curve);

	ClassRegistry::bind_method(D_METHOD("set_visibility_mode", "mode"), &VirtualJoystick::set_visibility_mode);
	ClassRegistry::bind_method(D_METHOD("get_visibility_mode"), &VirtualJoystick::get_visibility_mode);

	ClassRegistry::bind_method(D_METHOD("get_value"), &VirtualJoystick::get_value);
	ClassRegistry::bind_method(D_METHOD("is_past_threshold"), &VirtualJoystick::is_past_threshold);
	ClassRegistry::bind_method(D_METHOD("is_active"), &VirtualJoystick::is_active);

	ClassRegistry::bind_method(D_METHOD("set_snap", "snap"), &VirtualJoystick::set_snap);
	ClassRegistry::bind_method(D_METHOD("get_snap"), &VirtualJoystick::get_snap);

	ClassRegistry::bind_method(D_METHOD("set_active_region_ratio", "ratio"), &VirtualJoystick::set_active_region_ratio);
	ClassRegistry::bind_method(D_METHOD("get_active_region_ratio"), &VirtualJoystick::get_active_region_ratio);

	ClassRegistry::bind_method(D_METHOD("set_hide_on_device_input", "hide"), &VirtualJoystick::set_hide_on_device_input);
	ClassRegistry::bind_method(D_METHOD("is_hiding_on_device_input"), &VirtualJoystick::is_hiding_on_device_input);

	ClassRegistry::bind_method(D_METHOD("set_haptic_press_ms", "ms"), &VirtualJoystick::set_haptic_press_ms);
	ClassRegistry::bind_method(D_METHOD("get_haptic_press_ms"), &VirtualJoystick::get_haptic_press_ms);
	ClassRegistry::bind_method(D_METHOD("set_haptic_press_amplitude", "amplitude"), &VirtualJoystick::set_haptic_press_amplitude);
	ClassRegistry::bind_method(D_METHOD("get_haptic_press_amplitude"), &VirtualJoystick::get_haptic_press_amplitude);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "joystick_mode", PROPERTY_HINT_ENUM, "Fixed,Dynamic,Following"), "set_joystick_mode", "get_joystick_mode");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "joystick_size", PROPERTY_HINT_RANGE, "10,500,1"), "set_joystick_size", "get_joystick_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "tip_size", PROPERTY_HINT_RANGE, "5,250,1"), "set_tip_size", "get_tip_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "deadzone_ratio", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_deadzone_ratio", "get_deadzone_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "clampzone_ratio", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_clampzone_ratio", "get_clampzone_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "response_curve", PROPERTY_HINT_RANGE, "0.25,4,0.01"), "set_response_curve", "get_response_curve");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "initial_offset_ratio", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_initial_offset_ratio", "get_initial_offset_ratio");

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_left", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_left", "get_action_left");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_right", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_right", "get_action_right");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_up", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_up", "get_action_up");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_down", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_down", "get_action_down");

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_touch", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_touch", "get_action_touch");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_threshold", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_threshold", "get_action_threshold");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "threshold_ratio", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_threshold_ratio", "get_threshold_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_release", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_release", "get_action_release");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "action_tap", PROPERTY_HINT_INPUT_NAME, "show_builtin,loose_mode"), "set_action_tap", "get_action_tap");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "visibility_mode", PROPERTY_HINT_ENUM, "Always,When Touched"), "set_visibility_mode", "get_visibility_mode");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "snap", PROPERTY_HINT_ENUM, "None,Four Way,Eight Way"), "set_snap", "get_snap");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "active_region_ratio"), "set_active_region_ratio", "get_active_region_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_on_device_input"), "set_hide_on_device_input", "is_hiding_on_device_input");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "haptic_press_ms", PROPERTY_HINT_RANGE, "0,1000,1,suffix:ms"), "set_haptic_press_ms", "get_haptic_press_ms");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "haptic_press_amplitude", PROPERTY_HINT_RANGE, "-1,1,0.01"), "set_haptic_press_amplitude", "get_haptic_press_amplitude");

	ADD_SIGNAL(MethodInfo("pressed"));
	ADD_SIGNAL(MethodInfo("tapped"));
	ADD_SIGNAL(MethodInfo("released", PropertyInfo(Variant::VECTOR2, "input_vector")));
	ADD_SIGNAL(MethodInfo("flicked", PropertyInfo(Variant::VECTOR2, "input_vector")));
	ADD_SIGNAL(MethodInfo("flick_canceled"));

	BIND_ENUM_VALUE(JOYSTICK_FIXED);
	BIND_ENUM_VALUE(JOYSTICK_DYNAMIC);
	BIND_ENUM_VALUE(JOYSTICK_FOLLOWING);
	BIND_ENUM_VALUE(VISIBILITY_ALWAYS);
	BIND_ENUM_VALUE(VISIBILITY_WHEN_TOUCHED);
	BIND_ENUM_VALUE(SNAP_NONE);
	BIND_ENUM_VALUE(SNAP_FOUR);
	BIND_ENUM_VALUE(SNAP_EIGHT);

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, VirtualJoystick, normal_joystick);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, VirtualJoystick, normal_tip);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, VirtualJoystick, pressed_joystick);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, VirtualJoystick, pressed_tip);
}

Vector2 VirtualJoystick::get_joystick_position() const {
	return joystick_pos;
}

void VirtualJoystick::set_joystick_size(float in_size_arg) {
	if (joystick_size == in_size_arg) {
		return;
	}
	joystick_size = in_size_arg;
	_reset();
}

float VirtualJoystick::get_joystick_size() const {
	return joystick_size;
}

void VirtualJoystick::set_tip_size(float in_size_arg) {
	if (tip_size == in_size_arg) {
		return;
	}
	tip_size = in_size_arg;
	_reset();
}

float VirtualJoystick::get_tip_size() const {
	return tip_size;
}

void VirtualJoystick::set_deadzone_ratio(float in_ratio) {
	deadzone_ratio = in_ratio;
	if (Engine::get_singleton()->is_editor_hint()) {
		queue_redraw();
	}
}

float VirtualJoystick::get_deadzone_ratio() const {
	return deadzone_ratio;
}

void VirtualJoystick::set_clampzone_ratio(float in_ratio) {
	clampzone_ratio = in_ratio;
	if (Engine::get_singleton()->is_editor_hint()) {
		queue_redraw();
	}
}

float VirtualJoystick::get_clampzone_ratio() const {
	return clampzone_ratio;
}

void VirtualJoystick::set_initial_offset_ratio(const Vector2 &in_ratio) {
	if (initial_offset_ratio == in_ratio) {
		return;
	}
	initial_offset_ratio = in_ratio;
	_reset();
}

Vector2 VirtualJoystick::get_initial_offset_ratio() const {
	return initial_offset_ratio;
}

void VirtualJoystick::set_joystick_mode(JoystickMode in_mode) {
	joystick_mode = in_mode;
}

VirtualJoystick::JoystickMode VirtualJoystick::get_joystick_mode() const {
	return joystick_mode;
}

void VirtualJoystick::set_action_left(const StringName &in_action_arg) {
	action_left = in_action_arg;
}

StringName VirtualJoystick::get_action_left() const {
	return action_left;
}

void VirtualJoystick::set_action_right(const StringName &in_action_arg) {
	action_right = in_action_arg;
}

StringName VirtualJoystick::get_action_right() const {
	return action_right;
}

void VirtualJoystick::set_action_up(const StringName &in_action_arg) {
	action_up = in_action_arg;
}

StringName VirtualJoystick::get_action_up() const {
	return action_up;
}

void VirtualJoystick::set_action_down(const StringName &in_action_arg) {
	action_down = in_action_arg;
}

StringName VirtualJoystick::get_action_down() const {
	return action_down;
}

void VirtualJoystick::set_visibility_mode(VisibilityMode in_mode) {
	visibility = in_mode;
}

VirtualJoystick::VisibilityMode VirtualJoystick::get_visibility_mode() const {
	return visibility;
}

Vector2 VirtualJoystick::get_value() const {
	return input_vector;
}

bool VirtualJoystick::is_active() const {
	return is_pressed;
}

bool VirtualJoystick::is_past_threshold() const {
	return has_input && input_vector.length() >= threshold_ratio;
}

void VirtualJoystick::set_snap(SnapMode in_snap) {
	snap = in_snap;
}

VirtualJoystick::SnapMode VirtualJoystick::get_snap() const {
	return snap;
}

void VirtualJoystick::set_active_region_ratio(const Rect2 &in_ratio) {
	active_region_ratio = in_ratio;
}

Rect2 VirtualJoystick::get_active_region_ratio() const {
	return active_region_ratio;
}

void VirtualJoystick::set_hide_on_device_input(bool in_hide) {
	hide_on_device_input = in_hide;
	set_input_enabled(in_hide);
}

bool VirtualJoystick::is_hiding_on_device_input() const {
	return hide_on_device_input;
}

void VirtualJoystick::set_haptic_press_ms(int in_ms) {
	haptic_press_ms = in_ms;
}

int VirtualJoystick::get_haptic_press_ms() const {
	return haptic_press_ms;
}

void VirtualJoystick::set_haptic_press_amplitude(float in_amplitude) {
	haptic_press_amplitude = in_amplitude;
}

float VirtualJoystick::get_haptic_press_amplitude() const {
	return haptic_press_amplitude;
}

void VirtualJoystick::set_action_touch(const StringName &in_action_arg) {
	action_touch = in_action_arg;
}

StringName VirtualJoystick::get_action_touch() const {
	return action_touch;
}

void VirtualJoystick::set_action_threshold(const StringName &in_action_arg) {
	action_threshold = in_action_arg;
}

StringName VirtualJoystick::get_action_threshold() const {
	return action_threshold;
}

void VirtualJoystick::set_action_release(const StringName &in_action_arg) {
	action_release = in_action_arg;
}

StringName VirtualJoystick::get_action_release() const {
	return action_release;
}

void VirtualJoystick::set_action_tap(const StringName &in_action_arg) {
	action_tap = in_action_arg;
}

StringName VirtualJoystick::get_action_tap() const {
	return action_tap;
}

void VirtualJoystick::set_threshold_ratio(float in_ratio) {
	threshold_ratio = in_ratio;
}

float VirtualJoystick::get_threshold_ratio() const {
	return threshold_ratio;
}

void VirtualJoystick::set_response_curve(float in_curve) {
	response_curve = CLAMP(in_curve, 0.25f, 4.0f);
}

float VirtualJoystick::get_response_curve() const {
	return response_curve;
}
