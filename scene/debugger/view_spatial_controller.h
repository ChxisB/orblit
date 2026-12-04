/**************************************************************************/
/*  view_spatial_controller.h                                                  */

#pragma once

#if defined(DEBUG_ENABLED) && !defined(SPATIAL_DISABLED)

#include "core/input/input_enums.h"
#include "core/object/ref_counted.h"
#include "core/os/keyboard.h"

// Limits shared with the editor viewports that drive the same camera.
namespace View3DControllerConsts {
constexpr float DISTANCE_DEFAULT = 4;

constexpr float ZOOM_FREELOOK_MIN = 0.01; // Closest zoom and slowest flight.
#ifdef REAL_T_IS_DOUBLE
constexpr double ZOOM_FREELOOK_MAX = 1'000'000'000'000;
#else
constexpr float ZOOM_FREELOOK_MAX = 10'000;
#endif
constexpr float ZOOM_FREELOOK_MULTIPLIER = 1.08;

// The field of view keys scale the camera's own angle within these.
constexpr float CAMERA_MIN_FOV_SCALE = 0.1;
constexpr float CAMERA_MAX_FOV_SCALE = 2.5;
} //namespace View3DControllerConsts

class InputEvent;
class InputEventKey;
class InputEventMouseButton;
class InputEventMouseMotion;
class InputEventPanGesture;
class InputEventWithModifiers;
class Shortcut;

// Turns input into camera movement for a 3D view. The editor viewports and the
// running game's override camera both use it.
class View3DController : public RefCounted {
	ORBLIT_CLASS(View3DController, RefCounted);

public:
	enum NavigationScheme {
		NAV_SCHEME_ORBLIT,
		NAV_SCHEME_MAYA, // Holding shift speeds up pan and zoom drags.
		NAV_SCHEME_MODO,
		NAV_SCHEME_CUSTOM,
		NAV_SCHEME_TABLET,
	};

	enum NavigationMouseButton {
		NAV_MOUSE_BUTTON_LEFT,
		NAV_MOUSE_BUTTON_MIDDLE,
		NAV_MOUSE_BUTTON_RIGHT,
		NAV_MOUSE_BUTTON_4,
		NAV_MOUSE_BUTTON_5,
	};

	// What a drag or gesture does to the camera.
	enum NavigationMode {
		NAV_MODE_NONE,
		NAV_MODE_PAN,
		NAV_MODE_ZOOM,
		NAV_MODE_ORBIT,
		NAV_MODE_LOOK,
		NAV_MODE_MOVE,
	};

	// Which way a zoom drag runs.
	enum ZoomStyle {
		ZOOM_VERTICAL,
		ZOOM_HORIZONTAL,
	};

	enum OrthogonalMode {
		ORTHOGONAL_DISABLED,
		ORTHOGONAL_ENABLED,
		ORTHOGONAL_AUTO, // Orthogonal only until the view is turned again.
	};

	// The named side the camera faces. USER is any other angle.
	enum ViewType {
		VIEW_TYPE_USER,
		VIEW_TYPE_TOP,
		VIEW_TYPE_BOTTOM,
		VIEW_TYPE_LEFT,
		VIEW_TYPE_RIGHT,
		VIEW_TYPE_FRONT,
		VIEW_TYPE_REAR,
	};

	// How far the freelook keys follow the camera's pitch.
	enum FreelookScheme {
		FREELOOK_DEFAULT,
		FREELOOK_PARTIALLY_AXIS_LOCKED,
		FREELOOK_FULLY_AXIS_LOCKED,
	};

	enum ShortcutName {
		SHORTCUT_FOV_INCREASE, // Widens the field of view a step.
		SHORTCUT_FOV_DECREASE, // Narrows it a step.
		SHORTCUT_FOV_RESET, // Back to the camera's own field of view.

		// Up to two modifiers ask for each mouse gesture.
		SHORTCUT_PAN_MOD_1,
		SHORTCUT_PAN_MOD_2,

		SHORTCUT_ORBIT_MOD_1,
		SHORTCUT_ORBIT_MOD_2,
		SHORTCUT_ORBIT_SNAP_MOD_1, // Held to orbit in 45 degree steps.
		SHORTCUT_ORBIT_SNAP_MOD_2,

		SHORTCUT_ZOOM_MOD_1,
		SHORTCUT_ZOOM_MOD_2,

		// Held to fly. Up and down follow the freelook scheme.
		SHORTCUT_FREELOOK_FORWARD,
		SHORTCUT_FREELOOK_BACKWARDS,
		SHORTCUT_FREELOOK_LEFT, // Strafes without turning.
		SHORTCUT_FREELOOK_RIGHT,
		SHORTCUT_FREELOOK_UP,
		SHORTCUT_FREELOOK_DOWN,
		SHORTCUT_FREELOOK_SPEED_MOD, // Three times as fast.
		SHORTCUT_FREELOOK_SLOW_MOD, // A third as fast.

		SHORTCUT_MAX,
	};

	// Where the camera looks from. Positions are doubles, because Vector3 is 32
	// bit in single precision builds and that is too coarse far from the origin.
	struct Cursor {
		double pos_x = 0.0; // The focus point the camera orbits.
		double pos_y = 0.0;
		double pos_z = 0.0;

		// The starting angles put the camera in +X +Y +Z, facing the origin.
		real_t x_rot = 0.5;
		real_t y_rot = -0.5;
		real_t distance = 4;
		real_t fov_scale = 1.0;
		// The angles before orbit snapping, so a drag can leave a snapped view.
		real_t unsnapped_x_rot = x_rot;
		real_t unsnapped_y_rot = y_rot;

		double eye_pos_x = 0.0; // Freelook turns around the eye instead.
		double eye_pos_y = 0.0;
		double eye_pos_z = 0.0;

		// Box selection state for the spatial editor. The camera never reads it.
		bool region_select = false;
		Point2 region_begin;
		Point2 region_end;

		// The camera's transform at the focus point, before it backs away.
		[[nodiscard]] Transform3D get_focus_transform() const;
		// True when drawing from either cursor would give the same picture.
		[[nodiscard]] bool looks_same_as(const Cursor &in_other) const;
		// Slides the focus point and the eye together.
		void move(const Vector3 &in_motion);
	};

	// The real cursor, which input changes at once. What is drawn may lag behind.
	Cursor cursor;

private:
	// One navigation gesture and the modifier keys that ask for it.
	struct ModifierChoice {
		NavigationMode mode = NAV_MODE_NONE;
		NavigationMouseButton button = NAV_MOUSE_BUTTON_LEFT;
		bool held = false;
		bool bound = false; // At least one of the two modifiers has a key.
		int key_count = 0;

		// More keys first, so a two key chord beats one of its keys alone.
		bool operator<(const ModifierChoice &in_other) const { return key_count > in_other.key_count; }
	};

	Cursor cursor_interp; // Trails the real cursor when smoothing is on.
	Cursor previous_cursor; // Where to return to when a drag is cancelled.
	bool navigating = false;
	bool navigation_cancelled = false;

	HashMap<int, Ref<Shortcut>> inputs;

	struct ClipPlanes {
		float near_distance = 0;
		float far_distance = 0;
	};

	// Everything that only flying the camera needs.
	struct FlightState {
		bool active = false;
		FreelookScheme scheme = FREELOOK_DEFAULT;
		float speed = 0; // What the keys move at now.
		float base_speed = 0; // What the speed is set back to.
		bool speed_follows_zoom = false;
		float sensitivity = 0;
		float inertia = 0;
		bool invert_y_axis = false;
		Point2 return_mouse_position; // Where the pointer goes back to.
	};

	ViewType view_type = VIEW_TYPE_USER;
	OrthogonalMode orthogonal = ORTHOGONAL_DISABLED;
	bool auto_orthogonal_allowed = false;
	bool lock_rotation = false;
	ClipPlanes clip;
	FlightState flight;

	NavigationScheme navigation_scheme = NAV_SCHEME_ORBLIT;
	NavigationMouseButton orbit_mouse_button = NAV_MOUSE_BUTTON_MIDDLE;
	NavigationMouseButton pan_mouse_button = NAV_MOUSE_BUTTON_MIDDLE;
	NavigationMouseButton zoom_mouse_button = NAV_MOUSE_BUTTON_MIDDLE;
	ZoomStyle zoom_style = ZOOM_VERTICAL;
	bool emulate_3_button_mouse = false;
	bool emulate_numpad = true;
	bool warped_mouse_panning = false;
	bool invert_x_axis = false;
	bool invert_y_axis = false;

	float orbit_sensitivity = 0;
	float translation_sensitivity = 0;
	float orbit_inertia = 0;
	float translation_inertia = 0;
	float zoom_inertia = 0;
	float angle_snap_threshold = 0;
	int zoom_failed_attempts_count = 0;

	[[nodiscard]] Transform3D _to_camera_transform(const Cursor &in_cursor) const;
	[[nodiscard]] OrthogonalMode _get_orthogonal_mode_for(ViewType in_view) const;
	void _enter_freelook();
	void _leave_freelook();

	// Events.
	[[nodiscard]] ModifierChoice _read_modifier_choice(NavigationMode in_mode, NavigationMouseButton in_button, ShortcutName in_first, ShortcutName in_second);
	[[nodiscard]] Vector<ModifierChoice> _read_modifier_choices();
	[[nodiscard]] static NavigationMode _find_button_mode(const Vector<ModifierChoice> &in_choices, NavigationMouseButton in_button);
	[[nodiscard]] NavigationMode _get_drag_mode(BitField<MouseButtonMask> in_buttons, const Vector<ModifierChoice> &in_choices) const;
	[[nodiscard]] NavigationMode _get_look_drag_mode(bool in_right_held, const Vector<ModifierChoice> &in_choices) const;
	bool _handle_mouse_button(const Ref<InputEventMouseButton> &in_button);
	bool _handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_surface_rect, const Vector<ModifierChoice> &in_choices);
	bool _handle_pan_gesture(const Ref<InputEventPanGesture> &in_gesture, const Vector<ModifierChoice> &in_choices);
	bool _handle_fov_shortcuts();
	void _zoom_step(real_t in_speed_scale, real_t in_distance_scale);
	void cancel_navigation();

	// Movement.
	[[nodiscard]] bool _is_fast_drag(const Ref<InputEventWithModifiers> &in_event) const;
	[[nodiscard]] bool _is_orbit_snap_held() const;
	[[nodiscard]] Vector3 _get_freelook_direction() const;
	[[nodiscard]] real_t _get_boosted_freelook_speed() const;
	void _smooth_eye(const Cursor &in_from, real_t in_delta_arg);
	void _smooth_rotation(const Cursor &in_from, real_t in_delta_arg);
	void _smooth_focus(const Cursor &in_from, real_t in_delta_arg);
	void _place_focus_ahead_of_eye();

protected:
	static void register_members();

public:
	// Returns true when the event moved the camera and should go no further.
	bool gui_input(const Ref<InputEvent> &in_event, const Rect2 &in_surface_rect);
	[[nodiscard]] bool is_navigating() const { return navigating; }

	void cursor_orbit(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative);
	void cursor_pan(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative);
	void cursor_zoom(const Ref<InputEventWithModifiers> in_event, const Vector2 &in_relative);
	void cursor_look(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative);

	// Call once a frame. A zero delta copies the cursor with no smoothing.
	void update_camera(const real_t in_delta_arg = 0);
	void update_freelook(const float in_delta_arg);
	void scale_cursor_distance(const float in_scale);
	void scale_freelook_speed(const float in_scale);

	[[nodiscard]] Transform3D to_camera_transform() const { return _to_camera_transform(cursor); }
	[[nodiscard]] Transform3D interp_to_camera_transform() const { return _to_camera_transform(cursor_interp); }

	// Maps the number row to the numpad when that is turned on.
	[[nodiscard]] Key emulate_numpad_key(const Key in_code_arg) const;
	void set_shortcut(const ShortcutName in_name_arg, const Ref<Shortcut> &in_shortcut);

	// The view.
	void set_view_type(const ViewType in_view);
	[[nodiscard]] ViewType get_view_type() const { return view_type; }
	[[nodiscard]] String get_view_type_name() const;
	void set_orthogonal(const bool in_enabled) { orthogonal = in_enabled ? ORTHOGONAL_ENABLED : ORTHOGONAL_DISABLED; }
	[[nodiscard]] bool is_orthogonal() const { return orthogonal != ORTHOGONAL_DISABLED; }
	[[nodiscard]] OrthogonalMode get_orthogonal_mode() const { return orthogonal; }
	void set_auto_orthogonal_allowed(const bool in_enabled);
	void force_auto_orthogonal();
	void set_z_near(const float in_near) { clip.near_distance = in_near; }
	void set_z_far(const float in_far) { clip.far_distance = in_far; }
	void set_lock_rotation(const bool in_locked) { lock_rotation = in_locked; }
	[[nodiscard]] bool is_locking_rotation() const { return lock_rotation; }

	// Mouse and keyboard preferences.
	void set_navigation_scheme(const NavigationScheme in_scheme) { navigation_scheme = in_scheme; }
	void set_orbit_mouse_button(const NavigationMouseButton in_button) { orbit_mouse_button = in_button; }
	void set_pan_mouse_button(const NavigationMouseButton in_button) { pan_mouse_button = in_button; }
	void set_zoom_mouse_button(const NavigationMouseButton in_button) { zoom_mouse_button = in_button; }
	void set_zoom_style(ZoomStyle in_style) { zoom_style = in_style; }
	void set_emulate_numpad(const bool in_enabled) { emulate_numpad = in_enabled; }
	void set_emulate_3_button_mouse(const bool in_enabled) { emulate_3_button_mouse = in_enabled; }
	void set_warped_mouse_panning(const bool in_enabled) { warped_mouse_panning = in_enabled; }
	[[nodiscard]] Point2 get_warped_mouse_motion(const Ref<InputEventMouseMotion> &in_event, const Rect2 &in_surface_rect) const;
	void set_invert_x_axis(const bool in_invert) { invert_x_axis = in_invert; }
	void set_invert_y_axis(const bool in_invert) { invert_y_axis = in_invert; }

	// Feel.
	void set_orbit_sensitivity(const float in_sensitivity) { orbit_sensitivity = in_sensitivity; }
	void set_translation_sensitivity(const float in_sensitivity) { translation_sensitivity = in_sensitivity; }
	void set_orbit_inertia(const float in_inertia) { orbit_inertia = in_inertia; }
	void set_translation_inertia(const float in_inertia) { translation_inertia = in_inertia; }
	void set_zoom_inertia(const float in_inertia) { zoom_inertia = in_inertia; }
	void set_angle_snap_threshold(const float in_threshold) { angle_snap_threshold = in_threshold; }
	[[nodiscard]] int get_zoom_failed_attempts_count() const { return zoom_failed_attempts_count; }

	// Freelook.
	void set_freelook_enabled(const bool in_enabled);
	[[nodiscard]] bool is_freelook_enabled() const { return flight.active; }
	void set_freelook_scheme(FreelookScheme in_scheme) { flight.scheme = in_scheme; }
	[[nodiscard]] FreelookScheme get_freelook_scheme() const { return flight.scheme; }
	void set_freelook_base_speed(const float in_speed);
	[[nodiscard]] float get_freelook_speed() const { return flight.speed; }
	void set_freelook_speed_zoom_link(const bool in_enabled) { flight.speed_follows_zoom = in_enabled; }
	void set_freelook_sensitivity(const float in_sensitivity) { flight.sensitivity = in_sensitivity; }
	void set_freelook_inertia(const float in_inertia) { flight.inertia = in_inertia; }
	void set_freelook_invert_y_axis(const bool in_enabled) { flight.invert_y_axis = in_enabled; }
};

#endif // DEBUG_ENABLED && !SPATIAL_DISABLED
