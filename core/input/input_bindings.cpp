/**************************************************************************/
/*  input_bindings.cpp                                                    */

// What scripts and the editor see of Input.
#include "core/input/input.h"
#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
#include "core/config/project_settings.h"
#endif

void Input::register_members() {
	using namespace InputClassEnums;

	ClassRegistry::bind_method(D_METHOD("is_anything_pressed"), &Input::is_anything_pressed);
	ClassRegistry::bind_method(D_METHOD("is_key_pressed", "keycode"), &Input::is_key_pressed);
	ClassRegistry::bind_method(D_METHOD("is_physical_key_pressed", "keycode"), &Input::is_physical_key_pressed);
	ClassRegistry::bind_method(D_METHOD("is_key_label_pressed", "keycode"), &Input::is_key_label_pressed);
	ClassRegistry::bind_method(D_METHOD("is_mouse_button_pressed", "button"), &Input::is_mouse_button_pressed);
	ClassRegistry::bind_method(D_METHOD("is_joy_button_pressed", "device", "button"), &Input::is_joy_button_pressed);
	ClassRegistry::bind_method(D_METHOD("is_action_pressed", "action", "exact_match"), &Input::is_action_pressed, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_just_pressed", "action", "exact_match"), &Input::is_action_just_pressed, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_just_released", "action", "exact_match"), &Input::is_action_just_released, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_just_pressed_by_event", "action", "event", "exact_match"), &Input::is_action_just_pressed_by_event, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("is_action_just_released_by_event", "action", "event", "exact_match"), &Input::is_action_just_released_by_event, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_action_strength", "action", "exact_match"), &Input::get_action_strength, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_action_raw_strength", "action", "exact_match"), &Input::get_action_raw_strength, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_axis", "negative_action", "positive_action"), &Input::get_axis);
	ClassRegistry::bind_method(D_METHOD("get_vector", "negative_x", "positive_x", "negative_y", "positive_y", "deadzone"), &Input::get_vector, DEFVAL(-1.0f));
	ClassRegistry::bind_method(D_METHOD("add_joy_mapping", "mapping", "update_existing"), &Input::add_joy_mapping, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_joy_mapping", "guid"), &Input::remove_joy_mapping);
	ClassRegistry::bind_method(D_METHOD("is_joy_known", "device"), &Input::is_joy_known);
	ClassRegistry::bind_method(D_METHOD("get_joy_axis", "device", "axis"), &Input::get_joy_axis);
	ClassRegistry::bind_method(D_METHOD("get_joy_name", "device"), &Input::get_joy_name);
	ClassRegistry::bind_method(D_METHOD("get_joy_guid", "device"), &Input::get_joy_guid);
	ClassRegistry::bind_method(D_METHOD("get_joy_info", "device"), &Input::get_joy_info);
	ClassRegistry::bind_method(D_METHOD("should_ignore_device", "vendor_id", "product_id"), &Input::should_ignore_device);
	ClassRegistry::bind_method(D_METHOD("get_connected_joypads"), &Input::get_connected_joypads);
	ClassRegistry::bind_method(D_METHOD("get_joy_vibration_strength", "device"), &Input::get_joy_vibration_strength);
	ClassRegistry::bind_method(D_METHOD("get_joy_vibration_duration", "device"), &Input::get_joy_vibration_duration);
	ClassRegistry::bind_method(D_METHOD("get_joy_vibration_remaining_duration", "device"), &Input::get_joy_vibration_remaining_duration);
	ClassRegistry::bind_method(D_METHOD("is_joy_vibrating", "device"), &Input::is_joy_vibrating);
	ClassRegistry::bind_method(D_METHOD("has_joy_vibration", "device"), &Input::has_joy_vibration);
	ClassRegistry::bind_method(D_METHOD("start_joy_vibration", "device", "weak_magnitude", "strong_magnitude", "duration"), &Input::start_joy_vibration, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("stop_joy_vibration", "device"), &Input::stop_joy_vibration);
	ClassRegistry::bind_method(D_METHOD("vibrate_handheld", "duration_ms", "amplitude"), &Input::vibrate_handheld, DEFVAL(500), DEFVAL(-1.0));
	ClassRegistry::bind_method(D_METHOD("set_ignore_joypad_on_unfocused_application", "enable"), &Input::set_ignore_joypad_on_unfocused_application);
	ClassRegistry::bind_method(D_METHOD("is_ignoring_joypad_on_unfocused_application"), &Input::is_ignoring_joypad_on_unfocused_application);
	ClassRegistry::bind_method(D_METHOD("get_gravity"), &Input::get_gravity);
	ClassRegistry::bind_method(D_METHOD("get_accelerometer"), &Input::get_accelerometer);
	ClassRegistry::bind_method(D_METHOD("get_magnetometer"), &Input::get_magnetometer);
	ClassRegistry::bind_method(D_METHOD("get_gyroscope"), &Input::get_gyroscope);
	ClassRegistry::bind_method(D_METHOD("get_device_orientation"), &Input::get_device_orientation);
	ClassRegistry::bind_method(D_METHOD("get_joy_accelerometer", "device"), &Input::get_joy_accelerometer);
	ClassRegistry::bind_method(D_METHOD("get_joy_gravity", "device"), &Input::get_joy_gravity);
	ClassRegistry::bind_method(D_METHOD("get_joy_gyroscope", "device"), &Input::get_joy_gyroscope);
	ClassRegistry::bind_method(D_METHOD("get_joy_motion_sensors_rate", "device"), &Input::get_joy_motion_sensors_rate);
	ClassRegistry::bind_method(D_METHOD("is_joy_motion_sensors_enabled", "device"), &Input::is_joy_motion_sensors_enabled);
	ClassRegistry::bind_method(D_METHOD("set_joy_motion_sensors_enabled", "device", "enable"), &Input::set_joy_motion_sensors_enabled);
	ClassRegistry::bind_method(D_METHOD("has_joy_motion_sensors", "device"), &Input::has_joy_motion_sensors);
	ClassRegistry::bind_method(D_METHOD("start_joy_motion_sensors_calibration", "device"), &Input::start_joy_motion_sensors_calibration);
	ClassRegistry::bind_method(D_METHOD("stop_joy_motion_sensors_calibration", "device"), &Input::stop_joy_motion_sensors_calibration);
	ClassRegistry::bind_method(D_METHOD("clear_joy_motion_sensors_calibration", "device"), &Input::clear_joy_motion_sensors_calibration);
	ClassRegistry::bind_method(D_METHOD("get_joy_motion_sensors_calibration", "device"), &Input::get_joy_motion_sensors_calibration);
	ClassRegistry::bind_method(D_METHOD("set_joy_motion_sensors_calibration", "device", "calibration_info"), &Input::set_joy_motion_sensors_calibration);
	ClassRegistry::bind_method(D_METHOD("is_joy_motion_sensors_calibrated", "device"), &Input::is_joy_motion_sensors_calibrated);
	ClassRegistry::bind_method(D_METHOD("is_joy_motion_sensors_calibrating", "device"), &Input::is_joy_motion_sensors_calibrating);
	ClassRegistry::bind_method(D_METHOD("set_joy_motion_sensors_auto_calibration_enabled", "device", "enable"), &Input::set_joy_motion_sensors_auto_calibration_enabled);
	ClassRegistry::bind_method(D_METHOD("is_joy_motion_sensors_auto_calibration_enabled", "device"), &Input::is_joy_motion_sensors_auto_calibration_enabled);
	ClassRegistry::bind_method(D_METHOD("get_joy_touchpad_finger_position", "device", "finger", "touchpad"), &Input::get_joy_touchpad_finger_position, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_joy_touchpad_finger_pressure", "device", "finger", "touchpad"), &Input::get_joy_touchpad_finger_pressure, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_joy_touchpad_fingers", "device", "touchpad"), &Input::get_joy_touchpad_fingers, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_joy_num_touchpads", "device"), &Input::get_joy_num_touchpads);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "value"), &Input::set_gravity);
	ClassRegistry::bind_method(D_METHOD("set_accelerometer", "value"), &Input::set_accelerometer);
	ClassRegistry::bind_method(D_METHOD("set_magnetometer", "value"), &Input::set_magnetometer);
	ClassRegistry::bind_method(D_METHOD("set_gyroscope", "value"), &Input::set_gyroscope);
	ClassRegistry::bind_method(D_METHOD("set_device_orientation", "value"), &Input::set_device_orientation);
	ClassRegistry::bind_method(D_METHOD("set_joy_light", "device", "color"), &Input::set_joy_light);
	ClassRegistry::bind_method(D_METHOD("has_joy_light", "device"), &Input::has_joy_light);
	ClassRegistry::bind_method(D_METHOD("get_last_mouse_velocity"), &Input::get_last_mouse_velocity);
	ClassRegistry::bind_method(D_METHOD("get_last_mouse_screen_velocity"), &Input::get_last_mouse_screen_velocity);
	ClassRegistry::bind_method(D_METHOD("get_mouse_button_mask"), &Input::get_mouse_button_mask);
	ClassRegistry::bind_method(D_METHOD("set_mouse_mode", "mode"), &Input::set_mouse_mode);
	ClassRegistry::bind_method(D_METHOD("get_mouse_mode"), &Input::get_mouse_mode);
	ClassRegistry::bind_method(D_METHOD("warp_mouse", "position"), &Input::warp_mouse);
	ClassRegistry::bind_method(D_METHOD("action_press", "action", "strength"), &Input::action_press, DEFVAL(1.f));
	ClassRegistry::bind_method(D_METHOD("action_release", "action"), &Input::action_release);
	ClassRegistry::bind_method(D_METHOD("set_default_cursor_shape", "shape"), &Input::set_default_cursor_shape, DEFVAL(CURSOR_ARROW));
	ClassRegistry::bind_method(D_METHOD("get_current_cursor_shape"), &Input::get_current_cursor_shape);
	ClassRegistry::bind_method(D_METHOD("set_custom_mouse_cursor", "image", "shape", "hotspot"), &Input::set_custom_mouse_cursor, DEFVAL(CURSOR_ARROW), DEFVAL(Vector2()));
	ClassRegistry::bind_method(D_METHOD("parse_input_event", "event"), &Input::parse_input_event);
	ClassRegistry::bind_method(D_METHOD("set_use_accumulated_input", "enable"), &Input::set_use_accumulated_input);
	ClassRegistry::bind_method(D_METHOD("is_using_accumulated_input"), &Input::is_using_accumulated_input);
	ClassRegistry::bind_method(D_METHOD("flush_buffered_events"), &Input::flush_buffered_events);
	ClassRegistry::bind_method(D_METHOD("set_emulate_mouse_from_touch", "enable"), &Input::set_emulate_mouse_from_touch);
	ClassRegistry::bind_method(D_METHOD("is_emulating_mouse_from_touch"), &Input::is_emulating_mouse_from_touch);
	ClassRegistry::bind_method(D_METHOD("set_emulate_touch_from_mouse", "enable"), &Input::set_emulate_touch_from_mouse);
	ClassRegistry::bind_method(D_METHOD("is_emulating_touch_from_mouse"), &Input::is_emulating_touch_from_mouse);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mouse_mode"), "set_mouse_mode", "get_mouse_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_accumulated_input"), "set_use_accumulated_input", "is_using_accumulated_input");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emulate_mouse_from_touch"), "set_emulate_mouse_from_touch", "is_emulating_mouse_from_touch");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emulate_touch_from_mouse"), "set_emulate_touch_from_mouse", "is_emulating_touch_from_mouse");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "ignore_joypad_on_unfocused_application"), "set_ignore_joypad_on_unfocused_application", "is_ignoring_joypad_on_unfocused_application");

	BIND_ENUM_VALUE(MOUSE_MODE_VISIBLE);
	BIND_ENUM_VALUE(MOUSE_MODE_HIDDEN);
	BIND_ENUM_VALUE(MOUSE_MODE_CAPTURED);
	BIND_ENUM_VALUE(MOUSE_MODE_CONFINED);
	BIND_ENUM_VALUE(MOUSE_MODE_CONFINED_HIDDEN);
	BIND_ENUM_VALUE(MOUSE_MODE_MAX);

	BIND_ENUM_VALUE(CURSOR_ARROW);
	BIND_ENUM_VALUE(CURSOR_IBEAM);
	BIND_ENUM_VALUE(CURSOR_POINTING_HAND);
	BIND_ENUM_VALUE(CURSOR_CROSS);
	BIND_ENUM_VALUE(CURSOR_WAIT);
	BIND_ENUM_VALUE(CURSOR_BUSY);
	BIND_ENUM_VALUE(CURSOR_DRAG);
	BIND_ENUM_VALUE(CURSOR_CAN_DROP);
	BIND_ENUM_VALUE(CURSOR_FORBIDDEN);
	BIND_ENUM_VALUE(CURSOR_VSIZE);
	BIND_ENUM_VALUE(CURSOR_HSIZE);
	BIND_ENUM_VALUE(CURSOR_BDIAGSIZE);
	BIND_ENUM_VALUE(CURSOR_FDIAGSIZE);
	BIND_ENUM_VALUE(CURSOR_MOVE);
	BIND_ENUM_VALUE(CURSOR_VSPLIT);
	BIND_ENUM_VALUE(CURSOR_HSPLIT);
	BIND_ENUM_VALUE(CURSOR_HELP);

	ADD_SIGNAL(MethodInfo("joy_connection_changed", PropertyInfo(Variant::INT, "device"), PropertyInfo(Variant::BOOL, "connected")));
}

#ifdef TOOLS_ENABLED
// How many of the leading arguments of an Input method are action names.
static int _action_argument_count(const String &in_method) {
	if (in_method == "get_vector") {
		return 4;
	}
	if (in_method == "get_axis") {
		return 2;
	}
	static const char *taking_one[] = { "is_action_pressed", "action_press", "action_release", "is_action_just_pressed", "is_action_just_released", "get_action_strength", "get_action_raw_strength" };
	for (const char *method : taking_one) {
		if (in_method == method) {
			return 1;
		}
	}
	return 0;
}

void Input::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	if (in_idx_arg < _action_argument_count(in_function)) {
		List<PropertyInfo> settings;
		ProjectSettings::get_singleton()->get_property_list(&settings);
		for (const PropertyInfo &setting : settings) {
			if (setting.name.begins_with("input/")) {
				out_options->push_back(setting.name.substr(setting.name.find_char('/') + 1).quote());
			}
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif
