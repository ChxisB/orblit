/**************************************************************************/
/*  input.cpp                                                             */

#include "input.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/default_controller_mappings.h"
#include "core/input/input_map.h"
#include "core/os/os.h"

// The display system sets these. Input has no window of its own.
void (*Input::set_mouse_mode_func)(Input::MouseMode) = nullptr;
Input::MouseMode (*Input::get_mouse_mode_func)() = nullptr;
void (*Input::set_mouse_mode_override_func)(Input::MouseMode) = nullptr;
Input::MouseMode (*Input::get_mouse_mode_override_func)() = nullptr;
void (*Input::set_mouse_mode_override_enabled_func)(bool) = nullptr;
bool (*Input::is_mouse_mode_override_enabled_func)() = nullptr;
void (*Input::warp_mouse_func)(const Vector2 &in_position) = nullptr;
Input::CursorShape (*Input::get_current_cursor_shape_func)() = nullptr;
void (*Input::set_custom_mouse_cursor_func)(const Ref<Resource> &, Input::CursorShape, const Vector2 &) = nullptr;

Input *Input::get_singleton() {
	return singleton;
}

void Input::set_mouse_mode(MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, MouseMode::MOUSE_MODE_MAX);
	set_mouse_mode_func(in_mode);
}

Input::MouseMode Input::get_mouse_mode() const {
	return get_mouse_mode_func();
}

void Input::set_mouse_mode_override(MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, MouseMode::MOUSE_MODE_MAX);
	set_mouse_mode_override_func(in_mode);
}

Input::MouseMode Input::get_mouse_mode_override() const {
	return get_mouse_mode_override_func();
}

void Input::set_mouse_mode_override_enabled(bool in_override_enabled) {
	set_mouse_mode_override_enabled_func(in_override_enabled);
}

bool Input::is_mouse_mode_override_enabled() {
	return is_mouse_mode_override_enabled_func();
}

bool Input::is_anything_pressed() const {
	_THREAD_SAFE_METHOD_
	if (disable_input) {
		return false;
	}
	if (!keys_pressed.is_empty() || !joy_buttons_pressed.is_empty() || !mouse_button_mask.is_empty()) {
		return true;
	}
	for (const KeyValue<StringName, ActionState> &action : action_states) {
		if (action.value.cache.pressed) {
			return true;
		}
	}
	return false;
}

bool Input::is_any_key_pressed() const {
	_THREAD_SAFE_METHOD_
	return !disable_input && !keys_pressed.is_empty();
}

bool Input::is_key_pressed(Key in_keycode) const {
	_THREAD_SAFE_METHOD_
	return !disable_input && keys_pressed.has(in_keycode);
}

bool Input::is_physical_key_pressed(Key in_keycode) const {
	_THREAD_SAFE_METHOD_
	return !disable_input && physical_keys_pressed.has(in_keycode);
}

bool Input::is_key_label_pressed(Key in_keycode) const {
	_THREAD_SAFE_METHOD_
	return !disable_input && key_label_pressed.has(in_keycode);
}

bool Input::is_mouse_button_pressed(MouseButton in_button) const {
	_THREAD_SAFE_METHOD_
	return !disable_input && mouse_button_mask.has_flag(mouse_button_to_mask(in_button));
}

BitField<MouseButtonMask> Input::get_mouse_button_mask() const {
	// Kept from the events seen, which is more reliable than asking the OS.
	return mouse_button_mask;
}

void Input::set_mouse_position(const Point2 &in_posf) {
	mouse_pos = in_posf;
}

Point2 Input::get_mouse_position() const {
	return mouse_pos;
}

// Asking adds a sample with no movement, so the speed falls once the mouse stops.
Point2 Input::get_last_mouse_velocity() {
	mouse_velocity_track.update(Vector2(), Vector2());
	return mouse_velocity_track.velocity;
}

Point2 Input::get_last_mouse_screen_velocity() {
	mouse_velocity_track.update(Vector2(), Vector2());
	return mouse_velocity_track.screen_velocity;
}

void Input::warp_mouse(const Vector2 &in_position) {
	warp_mouse_func(in_position);
}

// Moving the pointer to the other side makes the next movement jump by about
// the size of the area. A jump of more than half of it is taken to be one and
// wrapped back, which needs no memory of when the pointer was moved.
static real_t _without_warp(real_t in_movement, real_t in_size) {
	const real_t margin = (in_movement >= 0.0f ? 1 : -1) * (in_size * 0.5f);
	return Math::fmod(in_movement + margin, in_size) - margin;
}

Point2 Input::warp_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_rect_arg) {
	const Point2 moved = in_motion->get_relative();
	const Point2 local = in_motion->get_global_position() - in_rect_arg.position;
	const Point2 wrapped(Math::fposmod(local.x, in_rect_arg.size.x), Math::fposmod(local.y, in_rect_arg.size.y));
	if (wrapped != local) {
		warp_mouse(wrapped + in_rect_arg.position);
	}
	return Point2(_without_warp(moved.x, in_rect_arg.size.x), _without_warp(moved.y, in_rect_arg.size.y));
}

Vector3 Input::get_gravity() const {
	_THREAD_SAFE_METHOD_
#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!gravity_enabled) {
		PRINT_WARNING_ONCE("`input_devices/sensors/enable_gravity` is not enabled in project settings.");
	}
#endif
	return gravity;
}

Vector3 Input::get_accelerometer() const {
	_THREAD_SAFE_METHOD_
#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!accelerometer_enabled) {
		PRINT_WARNING_ONCE("`input_devices/sensors/enable_accelerometer` is not enabled in project settings.");
	}
#endif
	return accelerometer;
}

Vector3 Input::get_magnetometer() const {
	_THREAD_SAFE_METHOD_
#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!magnetometer_enabled) {
		PRINT_WARNING_ONCE("`input_devices/sensors/enable_magnetometer` is not enabled in project settings.");
	}
#endif
	return magnetometer;
}

Vector3 Input::get_gyroscope() const {
	_THREAD_SAFE_METHOD_
#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!gyroscope_enabled) {
		PRINT_WARNING_ONCE("`input_devices/sensors/enable_gyroscope` is not enabled in project settings.");
	}
#endif
	return gyroscope;
}

Quaternion Input::get_device_orientation() const {
	_THREAD_SAFE_METHOD_
#if defined(DEBUG_ENABLED) && defined(ANDROID_ENABLED)
	if (!device_orientation_enabled) {
		PRINT_WARNING_ONCE("`input_devices/sensors/enable_device_orientation` is not enabled in project settings.");
	}
#endif
	return device_orientation;
}

void Input::set_gravity(const Vector3 &in_gravity) {
	_THREAD_SAFE_METHOD_
	gravity = in_gravity;
}

void Input::set_accelerometer(const Vector3 &in_accel) {
	_THREAD_SAFE_METHOD_
	accelerometer = in_accel;
}

void Input::set_magnetometer(const Vector3 &in_magnetometer) {
	_THREAD_SAFE_METHOD_
	magnetometer = in_magnetometer;
}

void Input::set_gyroscope(const Vector3 &in_gyroscope) {
	_THREAD_SAFE_METHOD_
	gyroscope = in_gyroscope;
}

void Input::set_device_orientation(const Quaternion &in_orientation) {
	_THREAD_SAFE_METHOD_
	device_orientation = in_orientation;
}

void Input::set_emulate_touch_from_mouse(bool in_emulate) {
	emulate_touch_from_mouse = in_emulate;
}

bool Input::is_emulating_touch_from_mouse() const {
	return emulate_touch_from_mouse;
}

void Input::set_emulate_mouse_from_touch(bool in_emulate) {
	emulate_mouse_from_touch = in_emulate;
}

bool Input::is_emulating_mouse_from_touch() const {
	return emulate_mouse_from_touch;
}

Input::CursorShape Input::get_default_cursor_shape() const {
	return default_shape;
}

void Input::set_default_cursor_shape(CursorShape in_shape) {
	if (default_shape == in_shape) {
		return;
	}
	default_shape = in_shape;
	// The viewport picks the shape up on mouse motion, so send one in place to
	// show it at once.
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_position(mouse_pos);
	motion->set_global_position(mouse_pos);
	motion->set_device(InputEvent::DEVICE_ID_INTERNAL);
	parse_input_event(motion);
}

Input::CursorShape Input::get_current_cursor_shape() const {
	return get_current_cursor_shape_func();
}

void Input::set_custom_mouse_cursor(const Ref<Resource> &in_cursor, CursorShape in_shape, const Vector2 &in_hotspot) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_shape, CursorShape::CURSOR_MAX);
	set_custom_mouse_cursor_func(in_cursor, in_shape, in_hotspot);
}

void Input::parse_input_event(RequiredParam<InputEvent> in_event) {
	_THREAD_SAFE_METHOD_
	EXTRACT_PARAM_OR_FAIL(event, in_event);

#ifdef DEBUG_ENABLED
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	if (frame != last_parsed_frame) {
		frame_parsed_events.clear();
		last_parsed_frame = frame;
	}
	// Sending one object twice is safe only in some cases, which depend on the
	// platform and settings. So the rule given to users is: never in one frame.
	if (frame_parsed_events.has(event)) {
		PRINT_WARNING_ONCE(
				"An input event object is being parsed more than once in the same frame, which is unsafe.\n"
				"If you are generating events in a script, you have to instantiate a new event instead of sending the same one more than once, unless the original one was sent on an earlier frame.\n"
				"You can call duplicate() on the event to get a new instance with identical values.");
	} else {
		frame_parsed_events.insert(event);
	}
#endif

	if (use_accumulated_input) {
		if (buffered_events.is_empty() || !buffered_events.back()->get()->accumulate(event)) {
			buffered_events.push_back(event);
		}
	} else if (agile_input_event_flushing) {
		buffered_events.push_back(event);
	} else {
		_parse_input_event_impl(event, false);
	}
}

#ifdef DEBUG_ENABLED
void Input::flush_frame_parsed_events() {
	_THREAD_SAFE_METHOD_
	frame_parsed_events.clear();
}
#endif

void Input::flush_buffered_events() {
	_THREAD_SAFE_METHOD_
	// Delivery lets go of the lock, so another thread may add events meanwhile.
	// Each one is taken off the list while the lock is still held.
	while (buffered_events.front()) {
		const Ref<InputEvent> event = buffered_events.front()->get();
		buffered_events.pop_front();
		_parse_input_event_impl(event, false);
	}
}

bool Input::is_agile_input_event_flushing() {
	return agile_input_event_flushing;
}

void Input::set_agile_input_event_flushing(bool in_enable) {
	agile_input_event_flushing = in_enable;
}

void Input::set_use_accumulated_input(bool in_enable) {
	use_accumulated_input = in_enable;
}

bool Input::is_using_accumulated_input() {
	return use_accumulated_input;
}

void Input::set_event_dispatch_function(EventDispatchFunc in_function) {
	event_dispatch_function = in_function;
}

void Input::set_disable_input(bool in_disable) {
	disable_input = in_disable;
}

bool Input::is_input_disabled() const {
	return disable_input;
}

bool Input::_should_ignore_joypad_events() const {
	return ignore_joypad_on_unfocused_application && !application_focused && !embedder_focused;
}

void Input::set_ignore_joypad_on_unfocused_application(bool in_ignore) {
	ignore_joypad_on_unfocused_application = in_ignore;
	if (_should_ignore_joypad_events()) {
		release_pressed_events();
	}
}

bool Input::is_ignoring_joypad_on_unfocused_application() const {
	return ignore_joypad_on_unfocused_application;
}

void Input::release_pressed_events() {
	// Nothing is let go while the game, or the window it is embedded in, has
	// focus.
	if (application_focused || embedder_focused) {
		return;
	}
	flush_buffered_events(); // So action strengths are current.

	keys_pressed.clear();
	physical_keys_pressed.clear();
	key_label_pressed.clear();
	if (ignore_joypad_on_unfocused_application) {
		_release_all_joypad_input();
	} else {
		_release_actions_not_from_joypads();
	}
}

void Input::_release_all_joypad_input() {
	joy_buttons_pressed.clear();
	_joy_axis.clear();
	for (KeyValue<StringName, ActionState> &action : action_states) {
		if (action.value.cache.pressed) {
			action_release(action.key);
		}
	}
	for (int device : get_connected_joypads()) {
		stop_joy_vibration(device);
		joy_touch[device].finger_info.clear();
	}
}

// Joypads keep working without focus, so an action held only on one stays held.
void Input::_release_actions_not_from_joypads() {
	for (KeyValue<StringName, ActionState> &action : action_states) {
		if (action.value.cache.pressed && _is_held_without_joypad(action.key, action.value)) {
			action_release(action.key);
		}
	}
}

bool Input::_is_held_without_joypad(const StringName &in_action, const ActionState &in_state) const {
	const int slots = _action_slot_count(in_action);
	for (const KeyValue<int, ActionState::DeviceState> &device : in_state.device_states) {
		for (int i = 0; i < slots; i++) {
			const InputEventType type = device.value.event_type[i];
			if (type != InputEventType::JOY_MOTION && type != InputEventType::JOY_BUTTON && device.value.strength[i] > 0.0f) {
				return true;
			}
		}
	}
	return false;
}

// The built-in controller mappings, then any in SDL_GAMECONTROLLERCONFIG. Later
// ones win.
void Input::_load_mappings() {
	for (int i = 0; DefaultControllerMappings::mappings[i]; i++) {
		parse_mapping(DefaultControllerMappings::mappings[i]);
	}
	const String extra = OS::get_singleton()->get_environment("SDL_GAMECONTROLLERCONFIG");
	for (const String &mapping : extra.split("\n", false)) {
		parse_mapping(mapping);
	}
}

// SDL_GAMECONTROLLER_IGNORE_DEVICES lists vendor/product pairs. The bytes of
// each number are swapped to match what drivers report.
void Input::_load_ignored_devices() {
	const String list = OS::get_singleton()->get_environment("SDL_GAMECONTROLLER_IGNORE_DEVICES");
	for (const String &pair : list.split(",")) {
		const Vector<String> ids = pair.split("/");
		if (ids.size() < 2) {
			continue;
		}
		print_verbose(vformat("Device Ignored -- Vendor: %s Product: %s", ids[0], ids[1]));
		const uint16_t vendor = BSWAP16(uint16_t(ids[0].hex_to_int()));
		const uint16_t product = BSWAP16(uint16_t(ids[1].hex_to_int()));
		ignored_device_ids.insert((uint32_t(vendor) << 16) | product);
	}
}

bool Input::should_ignore_device(int in_vendor_id, int in_product_id) const {
	return ignored_device_ids.has((uint32_t(in_vendor_id) << 16) | uint16_t(in_product_id));
}

Input::Input() {
	singleton = this;
	_load_mappings();
	_load_ignored_devices();

	legacy_just_pressed_behavior = DEFINE_PROJECT_SETTING("input_devices/compatibility/legacy_just_pressed_behavior", false);
	// The editor always uses the standard behavior.
	if (Engine::get_singleton()->is_editor_hint()) {
		legacy_just_pressed_behavior = false;
	}

	accelerometer_enabled = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/sensors/enable_accelerometer", false);
	gravity_enabled = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/sensors/enable_gravity", false);
	gyroscope_enabled = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/sensors/enable_gyroscope", false);
	magnetometer_enabled = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/sensors/enable_magnetometer", false);
	device_orientation_enabled = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/sensors/enable_device_orientation", false);
	ignore_joypad_on_unfocused_application = DEFINE_PROJECT_SETTING_RESTART_BASIC("input_devices/joypads/ignore_joypad_on_unfocused_application", false);
}

Input::~Input() {
	while (!joy_motion.is_empty()) {
		_drop_motion_sensors(joy_motion.begin()->key);
	}
	singleton = nullptr;
}
