/**************************************************************************/
/*  input.h                                                               */

#pragma once

#include "core/containers/rb_map.h"
#include "core/containers/rb_set.h"
#include "core/input/input_event.h"
#include "core/object/object.h"
#include "core/os/keyboard.h"
#include "core/os/thread_safe.h"
#include "core/variant/typed_array.h"

class GamepadMotion;

namespace InputClassEnums {
// Keep synced with DisplaySystemEnums::MouseMode enum.
enum MouseMode : int {
	MOUSE_MODE_VISIBLE,
	MOUSE_MODE_HIDDEN,
	MOUSE_MODE_CAPTURED,
	MOUSE_MODE_CONFINED,
	MOUSE_MODE_CONFINED_HIDDEN,
	MOUSE_MODE_MAX,
};

// Keep synced with DisplaySystemEnums and Control enums.
#undef CursorShape
enum CursorShape : int {
	CURSOR_ARROW,
	CURSOR_IBEAM,
	CURSOR_POINTING_HAND,
	CURSOR_CROSS,
	CURSOR_WAIT,
	CURSOR_BUSY,
	CURSOR_DRAG,
	CURSOR_CAN_DROP,
	CURSOR_FORBIDDEN,
	CURSOR_VSIZE,
	CURSOR_HSIZE,
	CURSOR_BDIAGSIZE,
	CURSOR_FDIAGSIZE,
	CURSOR_MOVE,
	CURSOR_VSPLIT,
	CURSOR_HSPLIT,
	CURSOR_HELP,
	CURSOR_MAX
};
} //namespace InputClassEnums

class Input : public Object {
	ORBLIT_CLASS(Input, Object);
	_THREAD_SAFE_CLASS_

	static inline Input *singleton = nullptr;

	static constexpr uint64_t MAX_EVENT = 32;

public:
	// TODO: When we migrate to C++20, replace these with "using enum" and skip prefixing MouseMode and CursorShape in other files.
	using MouseMode = InputClassEnums::MouseMode;
	using CursorShape = InputClassEnums::CursorShape;

	class JoypadFeatures {
	public:
		virtual ~JoypadFeatures() {}

		virtual bool has_joy_vibration() const { return false; }

		virtual bool has_joy_light() const { return false; }
		virtual void set_joy_light(const Color &in_color) {}

		virtual bool has_joy_motion_sensors() const { return false; }
		virtual void set_joy_motion_sensors_enabled(bool in_enable) {}

		virtual int get_joy_num_touchpads() const { return 0; }
	};

	static constexpr int32_t JOYPADS_MAX = 16;

	typedef void (*EventDispatchFunc)(const Ref<InputEvent> &in_event);

private:
	BitField<MouseButtonMask> mouse_button_mask = MouseButtonMask::NONE;

	RBSet<Key> key_label_pressed;
	RBSet<Key> physical_keys_pressed;
	RBSet<Key> keys_pressed;
	RBSet<JoyButton> joy_buttons_pressed;
	RBMap<JoyAxis, float> _joy_axis;
	//RBMap<StringName,int> custom_action_press;
	bool gravity_enabled = false;
	Vector3 gravity;
	bool accelerometer_enabled = false;
	Vector3 accelerometer;
	bool magnetometer_enabled = false;
	Vector3 magnetometer;
	bool gyroscope_enabled = false;
	Vector3 gyroscope;
	bool device_orientation_enabled = false;
	Quaternion device_orientation;
	Vector2 mouse_pos;
	int64_t mouse_window = 0;
	bool legacy_just_pressed_behavior = false;
	bool disable_input = false;
	bool ignore_joypad_on_unfocused_application = false;
	bool application_focused = true;
	bool embedder_focused = false;

	// When an action last changed one way, and the event that changed it.
	struct ActionEdge {
		uint64_t physics_frame = UINT64_MAX;
		uint64_t process_frame = UINT64_MAX;
		ObjectID event_id;

		void record(ObjectID in_event_id);
		bool is_this_frame() const;
	};

	struct ActionState {
		ActionEdge pressed_edge;
		ActionEdge released_edge;
		bool exact = true;

		struct DeviceState {
			bool pressed[MAX_EVENT] = { false };
			float strength[MAX_EVENT] = { 0.0 };
			float raw_strength[MAX_EVENT] = { 0.0 };
			InputEventType event_type[MAX_EVENT] = { InputEventType::INVALID };
		};
		bool api_pressed = false;
		float api_strength = 0.0;
		HashMap<int, DeviceState> device_states;

		// Cache.
		struct ActionStateCache {
			bool pressed = false;
			float strength = false;
			float raw_strength = false;
		} cache;
	};

	HashMap<StringName, ActionState> action_states;

	bool emulate_touch_from_mouse = false;
	bool emulate_mouse_from_touch = false;
	bool agile_input_event_flushing = false;
	bool use_accumulated_input = true;

	int mouse_from_touch_index = -1;

	struct VibrationInfo {
		float weak_magnitude;
		float strong_magnitude;
		float duration; // Duration in seconds
		uint64_t timestamp;
	};

	HashMap<int, VibrationInfo> joy_vibration;

	struct MotionInfo {
		bool sensors_enabled : 1;
		bool calibrating : 1;
		bool calibrated : 1;
		bool auto_calibration_enabled : 1;
		float sensor_data_rate = 0.0f;
		uint64_t last_timestamp = 0;
		GamepadMotion *gamepad_motion = nullptr;

		MotionInfo() {
			sensors_enabled = false;
			calibrating = false;
			calibrated = false;
			auto_calibration_enabled = true;
		}
	};

	HashMap<int, MotionInfo> joy_motion;

	struct TouchpadFingerInfo {
		Vector2 position;
		float pressure;
	};

	struct TouchpadInfo {
		int num_touchpads = 0;
		HashMap<uint16_t, TouchpadFingerInfo> finger_info;

		// One key for a finger on a touchpad: the touchpad above the finger.
		static uint16_t finger_key(int in_finger, int in_touchpad) { return in_finger | (in_touchpad << 8); }
	};

	HashMap<int, TouchpadInfo> joy_touch;

	struct VelocityTrack {
		uint64_t last_tick = 0;
		Vector2 velocity;
		Vector2 screen_velocity;
		Vector2 accum;
		Vector2 screen_accum;
		float accum_t = 0.0f;
		float min_ref_frame = 0.1; // Seconds of movement needed to measure a speed.
		float max_ref_frame = 3.0; // A longer pause starts the measure again.

		void update(const Vector2 &in_delta_p, const Vector2 &in_screen_delta_p);
		void reset();
		VelocityTrack();
	};

	struct Joypad {
		StringName name;
		StringName uid;
		bool connected = false;
		bool is_known = false;
		bool last_buttons[(size_t)JoyButton::MAX] = { false };
		float last_axis[(size_t)JoyAxis::MAX] = { 0.0f };
		HatMask last_hat = HatMask::CENTER;
		int mapping = -1;
		int hat_current = 0;
		Dictionary info;
		bool has_light = false;
		bool has_vibration = false;
		Input::JoypadFeatures *features = nullptr;
	};

	VelocityTrack mouse_velocity_track;
	HashMap<int, VelocityTrack> touch_velocity_track;
	HashMap<int, Joypad> joy_names;

	HashSet<uint32_t> ignored_device_ids;

	int fallback_mapping = -1; // Index of the guid in map_db.

	CursorShape default_shape = CursorShape::CURSOR_ARROW;

	enum JoyType {
		TYPE_BUTTON,
		TYPE_AXIS,
		TYPE_HAT,
		TYPE_MAX,
	};

	enum JoyAxisRange {
		NEGATIVE_HALF_AXIS = -1,
		FULL_AXIS = 0,
		POSITIVE_HALF_AXIS = 1
	};

	struct JoyEvent {
		int type = TYPE_MAX;
		int index = -1; // Can be either JoyAxis or JoyButton.
		float value = 0.f;
	};

	struct JoyBinding {
		JoyType inputType;
		union {
			JoyButton button;

			struct {
				JoyAxis axis;
				JoyAxisRange range;
				bool invert;
			} axis;

			struct {
				HatDir hat;
				HatMask hat_mask;
			} hat;

		} input;

		JoyType outputType;
		union {
			JoyButton button;

			struct {
				JoyAxis axis;
				JoyAxisRange range;
			} axis;

		} output;

		// What a button or hat gives an axis. A full axis counts as its
		// positive half.
		float pushed_value() const { return output.axis.range == NEGATIVE_HALF_AXIS ? -1 : 1; }
	};

	struct JoyDeviceMapping {
		String uid;
		String name;
		Vector<JoyBinding> bindings;
	};

	Vector<JoyDeviceMapping> map_db;

	void _set_joypad_mapping(Joypad &in_js, int in_map_index);
	int _find_mapping(const String &in_uid) const;

	// Joypad buttons and axes are held per device in one set.
	static JoyButton _combine_device(JoyButton in_button, int in_device) { return JoyButton((int)in_button | (in_device << 20)); }
	static JoyAxis _combine_device(JoyAxis in_axis, int in_device) { return JoyAxis((int)in_axis | (in_device << 20)); }

	// Mapping text.
	[[nodiscard]] static bool _try_parse_binding(const String &in_entry, const String &in_mapping, JoyBinding &r_binding);
	[[nodiscard]] static bool _try_parse_target(const String &in_target, const String &in_entry, const String &in_mapping, JoyBinding &r_binding);
	[[nodiscard]] static bool _try_parse_source(const String &in_source, const String &in_mapping, JoyBinding &r_binding);

	// What a mapping turns raw joypad input into.
	JoyEvent _get_mapped_button_event(const JoyDeviceMapping &in_mapping, JoyButton in_button);
	JoyEvent _get_mapped_axis_event(const JoyDeviceMapping &in_mapping, JoyAxis in_axis, float in_value, JoyAxisRange &out_range_arg);
	void _get_mapped_hat_events(const JoyDeviceMapping &in_mapping, HatDir in_hat, JoyEvent out_events[(size_t)HatDir::MAX]);

	// Joypads.
	Joypad _make_joypad(const String &in_name, const String &in_guid, const Dictionary &in_info);
	void _forget_joypad_input(int in_device);
	void _button_event(int in_device_arg, JoyButton in_index, bool in_pressed);
	void _axis_event(int in_device_arg, JoyAxis in_axis, float in_value);
	void _press_from_axis(int in_device, JoyButton in_button, bool in_pressed);
	void _set_vibration(int in_device, float in_weak, float in_strong, float in_duration);
	void _update_joypad_features(int in_device_arg);

	// Motion sensors and touchpads.
	void _reset_motion_sensors(int in_device);
	void _drop_motion_sensors(int in_device);
	// Null when there are no sensors or the joypad is being ignored.
	GamepadMotion *_readable_motion(int in_device) const;
	const TouchpadFingerInfo *_find_finger(int in_device, int in_finger, int in_touchpad) const;

	// Actions.
	static int _action_slot_count(const StringName &in_action);
	void _update_action_cache(const StringName &in_action_name, ActionState &out_action_state);
	const ActionState *_reportable_action(const StringName &in_action, bool in_exact) const;
	bool _is_just_pressed(const ActionState &in_state) const;
	bool _is_just_released(const ActionState &in_state) const;
	bool _is_held_without_joypad(const StringName &in_action, const ActionState &in_state) const;
	void _release_all_joypad_input();
	void _release_actions_not_from_joypads();

	// Event delivery.
	void _parse_input_event_impl(const Ref<InputEvent> &in_event, bool in_is_emulated);
	void _track_keys(const InputEventKey &in_key);
	void _handle_mouse_button(const Ref<InputEventMouseButton> &in_button, bool in_is_emulated);
	void _handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, bool in_is_emulated);
	void _handle_screen_touch(const Ref<InputEventScreenTouch> &in_touch);
	void _handle_screen_drag(const Ref<InputEventScreenDrag> &in_drag);
	[[nodiscard]] bool _try_claim_mouse_finger(int in_index, bool in_pressed);
	Ref<InputEventMouseButton> _make_touch_mouse_button(const Point2 &in_position, bool in_pressed) const;
	// Returns false when an action has more events than can be tracked.
	[[nodiscard]] bool _try_apply_to_actions(const Ref<InputEvent> &in_event);
	void _apply_to_action(const Ref<InputEvent> &in_event, const StringName &in_action, int in_slot);
	void _dispatch(const Ref<InputEvent> &in_event);

	// Startup.
	void _load_mappings();
	void _load_ignored_devices();

	List<Ref<InputEvent>> buffered_events;
#ifdef DEBUG_ENABLED
	HashSet<Ref<InputEvent>> frame_parsed_events;
	uint64_t last_parsed_frame = UINT64_MAX;
#endif

	friend class DisplaySystem;
	friend class Stage;
	friend class SceneDebugger;

	static void (*set_mouse_mode_func)(MouseMode);
	static MouseMode (*get_mouse_mode_func)();
	static void (*set_mouse_mode_override_func)(MouseMode);
	static MouseMode (*get_mouse_mode_override_func)();
	static void (*set_mouse_mode_override_enabled_func)(bool);
	static bool (*is_mouse_mode_override_enabled_func)();
	static void (*warp_mouse_func)(const Vector2 &in_position);

	static CursorShape (*get_current_cursor_shape_func)();
	static void (*set_custom_mouse_cursor_func)(const Ref<Resource> &, CursorShape, const Vector2 &);

	EventDispatchFunc event_dispatch_function = nullptr;

	bool _should_ignore_joypad_events() const;

protected:
	static void register_members();

public:
	void set_mouse_mode(MouseMode in_mode);
	MouseMode get_mouse_mode() const;
	void set_mouse_mode_override(MouseMode in_mode);
	MouseMode get_mouse_mode_override() const;
	void set_mouse_mode_override_enabled(bool in_override_enabled);
	bool is_mouse_mode_override_enabled();

#ifdef TOOLS_ENABLED
	void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	static Input *get_singleton();

	bool is_anything_pressed() const;
	bool is_any_key_pressed() const;
	bool is_key_pressed(Key in_keycode) const;
	bool is_physical_key_pressed(Key in_keycode) const;
	bool is_key_label_pressed(Key in_keycode) const;
	bool is_mouse_button_pressed(MouseButton in_button) const;
	bool is_joy_button_pressed(int in_device_arg, JoyButton in_button) const;
	bool is_action_pressed(const StringName &in_action_arg, bool in_exact = false) const;
	bool is_action_just_pressed(const StringName &in_action_arg, bool in_exact = false) const;
	bool is_action_just_released(const StringName &in_action_arg, bool in_exact = false) const;
	bool is_action_just_pressed_by_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event, bool in_exact = false) const;
	bool is_action_just_released_by_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event, bool in_exact = false) const;
	float get_action_strength(const StringName &in_action_arg, bool in_exact = false) const;
	float get_action_raw_strength(const StringName &in_action_arg, bool in_exact = false) const;

	float get_axis(const StringName &in_negative_action, const StringName &in_positive_action) const;
	Vector2 get_vector(const StringName &in_negative_x, const StringName &in_positive_x, const StringName &in_negative_y, const StringName &in_positive_y, float in_deadzone = -1.0f) const;

	float get_joy_axis(int in_device_arg, JoyAxis in_axis) const;
	String get_joy_name(int in_idx_arg);
	TypedArray<int> get_connected_joypads();
	Vector2 get_joy_vibration_strength(int in_device_arg);
	float get_joy_vibration_duration(int in_device_arg);
	float get_joy_vibration_remaining_duration(int in_device_arg);
	uint64_t get_joy_vibration_timestamp(int in_device_arg);
	bool is_joy_vibrating(int in_device_arg);
	bool has_joy_vibration(int in_device_arg) const;
	void joy_connection_changed(int in_idx_arg, bool in_connected, const String &in_name_arg, const String &in_guid = "", const Dictionary &in_joypad_info = Dictionary());

	Vector3 get_gravity() const;
	Vector3 get_accelerometer() const;
	Vector3 get_magnetometer() const;
	Vector3 get_gyroscope() const;
	Quaternion get_device_orientation() const;

	int get_joy_num_touchpads(int in_device_arg) const;

	Point2 get_mouse_position() const;
	Vector2 get_last_mouse_velocity();
	Vector2 get_last_mouse_screen_velocity();
	BitField<MouseButtonMask> get_mouse_button_mask() const;

	void warp_mouse(const Vector2 &in_position);
	Point2 warp_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_rect_arg);

	void parse_input_event(RequiredParam<InputEvent> in_event);

	void set_gravity(const Vector3 &in_gravity);
	void set_accelerometer(const Vector3 &in_accel);
	void set_magnetometer(const Vector3 &in_magnetometer);
	void set_gyroscope(const Vector3 &in_gyroscope);
	void set_device_orientation(const Quaternion &in_orientation);
	void set_joy_axis(int in_device_arg, JoyAxis in_axis, float in_value);

	void set_joy_features(int in_device_arg, JoypadFeatures *in_features);

	void set_joy_light(int in_device_arg, const Color &in_color);
	bool has_joy_light(int in_device_arg) const;

	Vector3 get_joy_accelerometer(int in_device_arg) const;
	Vector3 get_joy_gravity(int in_device_arg) const;
	Vector3 get_joy_gyroscope(int in_device_arg) const;

	void set_joy_motion_sensors_enabled(int in_device_arg, bool in_enable);
	bool is_joy_motion_sensors_enabled(int in_device_arg) const;

	bool has_joy_motion_sensors(int in_device_arg) const;
	float get_joy_motion_sensors_rate(int in_device_arg) const;

	void start_joy_motion_sensors_calibration(int in_device_arg);
	void stop_joy_motion_sensors_calibration(int in_device_arg);
	void clear_joy_motion_sensors_calibration(int in_device_arg);

	Dictionary get_joy_motion_sensors_calibration(int in_device_arg) const;
	void set_joy_motion_sensors_calibration(int in_device_arg, const Dictionary &in_calibration_info);

	bool is_joy_motion_sensors_calibrating(int in_device_arg) const;
	bool is_joy_motion_sensors_calibrated(int in_device_arg) const;

	void set_joy_motion_sensors_auto_calibration_enabled(int in_device_arg, bool in_enable);
	bool is_joy_motion_sensors_auto_calibration_enabled(int in_device_arg) const;

	void set_joy_motion_sensors_rate(int in_device_arg, float in_rate);

	Vector2 get_joy_touchpad_finger_position(int in_device_arg, int in_finger, int in_touchpad = 0) const;
	float get_joy_touchpad_finger_pressure(int in_device_arg, int in_finger, int in_touchpad = 0) const;
	PackedInt32Array get_joy_touchpad_fingers(int in_device_arg, int in_touchpad = 0) const;

	void start_joy_vibration(int in_device_arg, float in_weak_magnitude, float in_strong_magnitude, float in_duration = 0);
	void stop_joy_vibration(int in_device_arg);
	void vibrate_handheld(int in_duration_ms = 500, float in_amplitude = -1.0);

	void set_ignore_joypad_on_unfocused_application(bool in_ignore);
	bool is_ignoring_joypad_on_unfocused_application() const;

	void set_mouse_position(const Point2 &in_posf);

	void action_press(const StringName &in_action_arg, float in_strength = 1.f);
	void action_release(const StringName &in_action_arg);

	void set_emulate_touch_from_mouse(bool in_emulate);
	bool is_emulating_touch_from_mouse() const;
	void ensure_touch_mouse_raised();

	void set_emulate_mouse_from_touch(bool in_emulate);
	bool is_emulating_mouse_from_touch() const;

	CursorShape get_default_cursor_shape() const;
	void set_default_cursor_shape(CursorShape in_shape);
	CursorShape get_current_cursor_shape() const;
	void set_custom_mouse_cursor(const Ref<Resource> &in_cursor, CursorShape in_shape = Input::CursorShape::CURSOR_ARROW, const Vector2 &in_hotspot = Vector2());

	void parse_mapping(const String &in_mapping);
	void joy_button(int in_device_arg, JoyButton in_button, bool in_pressed);
	void joy_axis(int in_device_arg, JoyAxis in_axis, float in_value);
	void joy_hat(int in_device_arg, BitField<HatMask> in_val);
	void joy_motion_sensors(int in_device_arg, const Vector3 &in_accelerometer, const Vector3 &in_gyroscope);
	void joy_touchpad(int in_device_arg, int in_touchpad, int in_finger, const Vector2 &in_position, float in_pressure, bool in_pressed);

	void add_joy_mapping(const String &in_mapping, bool in_update_existing = false);
	void remove_joy_mapping(const String &in_guid);

	int get_unused_joy_id();

	bool is_joy_known(int in_device_arg);
	String get_joy_guid(int in_device_arg) const;
	bool should_ignore_device(int in_vendor_id, int in_product_id) const;
	Dictionary get_joy_info(int in_device_arg) const;
	void set_fallback_mapping(const String &in_guid);

#ifdef DEBUG_ENABLED
	void flush_frame_parsed_events();
#endif
	void flush_buffered_events();
	bool is_agile_input_event_flushing();
	void set_agile_input_event_flushing(bool in_enable);
	void set_use_accumulated_input(bool in_enable);
	bool is_using_accumulated_input();

	void release_pressed_events();

	void set_event_dispatch_function(EventDispatchFunc in_function);

	void set_disable_input(bool in_disable);
	bool is_input_disabled() const;

	Input();
	~Input();
};

DECLARE_VARIANT_ENUM(Input::MouseMode);
DECLARE_VARIANT_ENUM(Input::CursorShape);
