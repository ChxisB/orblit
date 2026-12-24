/**************************************************************************/
/*  view_spatial_controller_motion.cpp                                    */

#if defined(DEBUG_ENABLED) && !defined(SPATIAL_DISABLED)

#include "core/input/shortcut.h"
#include "scene/debugger/debugger_helpers.h"
#include "scene/debugger/view_spatial_controller.h"

using namespace View3DControllerConsts;

namespace {

// How near and far the camera and its freelook speed may go.
struct ViewDepthLimits {
	float low = 0;
	float high = 0;

	ViewDepthLimits(float in_znear, float in_zfar) :
			low(MAX(in_znear * 4, ZOOM_FREELOOK_MIN)), high(MIN(in_zfar / 4, ZOOM_FREELOOK_MAX)) {}

	template <typename T>
	[[nodiscard]] T hold(T in_value) const {
		if (unlikely(low > high)) {
			return (low + high) / 2; // The clip planes leave no room at all.
		}
		return CLAMP(in_value, low, high);
	}
};

// The angle part way to its target. It arrives once close, rather than creeping.
real_t view_ease_angle(real_t in_from, real_t in_to, real_t in_weight) {
	const real_t eased = Math::lerp(in_from, in_to, in_weight);
	return Math::abs(eased - in_to) < 0.1 ? in_to : eased;
}

// Rounds both angles to eighths of a turn. False when the drag is not near one.
bool view_find_snapped_angles(const Vector2 &in_angles, float in_threshold, float &out_x, float &out_y) {
	const float step = Math::deg_to_rad(45.0);
	out_x = Math::snapped(in_angles.x, step);
	out_y = Math::snapped(in_angles.y, step);
	const float x_distance = Math::abs(in_angles.x - out_x);
	const float y_distance = Math::abs(in_angles.y - out_y);
	return x_distance < in_threshold && y_distance < in_threshold;
}

// Only views square to the axes get a name, and with it orthogonal drawing.
View3DController::ViewType view_type_for_angles(float in_x, float in_y, float in_threshold) {
	const View3DController::ViewType sides[4] = { View3DController::VIEW_TYPE_FRONT, View3DController::VIEW_TYPE_REAR, View3DController::VIEW_TYPE_LEFT, View3DController::VIEW_TYPE_RIGHT };
	const double off_side[4] = { Math::abs(in_y), Math::abs(Math::abs(in_y) - Math::PI), Math::abs(in_y - Math::PI / 2.0), Math::abs(in_y + Math::PI / 2.0) };
	int side = 0;
	while (side < 4 && !(off_side[side] < in_threshold)) {
		side++;
	}
	if (side == 4) {
		return View3DController::VIEW_TYPE_USER;
	}

	if (Math::abs(in_x) < in_threshold) {
		return sides[side];
	}
	if (Math::abs(Math::abs(in_x) - Math::PI / 2.0) < in_threshold) {
		return in_x > 0 ? View3DController::VIEW_TYPE_TOP : View3DController::VIEW_TYPE_BOTTOM;
	}
	return View3DController::VIEW_TYPE_USER;
}

} // namespace

bool View3DController::_is_fast_drag(const Ref<InputEventWithModifiers> &in_event) const {
	return in_event.is_valid() && navigation_scheme == NAV_SCHEME_MAYA && in_event->is_shift_pressed();
}

void View3DController::cursor_pan(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative) {
	float speed = translation_sensitivity / 150.0;
	if (_is_fast_drag(in_event)) {
		speed *= 10;
	}

	Transform3D focus = cursor.get_focus_transform();
	Vector3 motion(
			(invert_x_axis ? -1 : 1) * -in_relative.x * speed,
			(invert_y_axis ? -1 : 1) * in_relative.y * speed,
			0);
	// Further out, each pixel covers more of the world.
	motion *= cursor.distance / DISTANCE_DEFAULT;
	focus.translate_local(motion);
	cursor.pos_x = focus.origin.x;
	cursor.pos_y = focus.origin.y;
	cursor.pos_z = focus.origin.z;

	emit_signal(CACHED_NAME("cursor_panned"));
}

bool View3DController::_is_orbit_snap_held() const {
	// Unlike other modifiers, snapping needs at least one key set to count.
	const bool bound = !DebuggerHelpers::is_shortcut_empty(SHORTCUT_ORBIT_SNAP_MOD_1, inputs) || !DebuggerHelpers::is_shortcut_empty(SHORTCUT_ORBIT_SNAP_MOD_2, inputs);
	return bound && DebuggerHelpers::is_shortcut_pressed(SHORTCUT_ORBIT_SNAP_MOD_1, inputs, true) && DebuggerHelpers::is_shortcut_pressed(SHORTCUT_ORBIT_SNAP_MOD_2, inputs, true);
}

void View3DController::cursor_orbit(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative) {
	if (lock_rotation) {
		cursor_pan(in_event, in_relative);
		return;
	}

	const float radians_per_pixel = Math::deg_to_rad(orbit_sensitivity);
	cursor.unsnapped_x_rot += in_relative.y * radians_per_pixel * (invert_y_axis ? -1 : 1);
	cursor.unsnapped_x_rot = CLAMP(cursor.unsnapped_x_rot, -1.57, 1.57);
	cursor.unsnapped_y_rot += in_relative.x * radians_per_pixel * (invert_x_axis ? -1 : 1);
	cursor.x_rot = cursor.unsnapped_x_rot;
	cursor.y_rot = cursor.unsnapped_y_rot;

	ViewType new_view = VIEW_TYPE_USER;
	if (_is_orbit_snap_held()) {
		const float threshold = Math::deg_to_rad(angle_snap_threshold);
		float x = 0;
		float y = 0;
		if (view_find_snapped_angles(Vector2(cursor.unsnapped_x_rot, cursor.unsnapped_y_rot), threshold, x, y)) {
			cursor.x_rot = x;
			cursor.y_rot = y;
			new_view = view_type_for_angles(x, Math::wrapf(y, (float)-Math::PI, (float)Math::PI), threshold);
		}
	}
	set_view_type(new_view);
}

void View3DController::cursor_look(const Ref<InputEventWithModifiers> &in_event, const Vector2 &in_relative) {
	if (orthogonal) {
		cursor_pan(in_event, in_relative);
		return;
	}

	// A narrowed field of view turns more slowly, to keep aiming easy.
	const float degrees_per_pixel = flight.sensitivity * MIN(1.0, cursor.fov_scale);
	const float radians_per_pixel = Math::deg_to_rad(degrees_per_pixel);

	// Taken from the cursor, because the camera on screen may still be catching up.
	const Transform3D before = to_camera_transform();

	if (flight.invert_y_axis) {
		cursor.x_rot -= in_relative.y * radians_per_pixel;
	} else {
		cursor.x_rot += in_relative.y * radians_per_pixel;
	}
	// Stop just short of straight up and down, so the view never flips over.
	cursor.x_rot = CLAMP(cursor.x_rot, -1.57, 1.57);
	cursor.unsnapped_x_rot = cursor.x_rot;
	cursor.y_rot += in_relative.x * radians_per_pixel;
	cursor.unsnapped_y_rot = cursor.y_rot;

	// Turning moved the camera around the focus. Move the focus to undo that.
	const Vector3 drift = before.xform(Vector3()) - to_camera_transform().xform(Vector3());
	cursor.pos_x += drift.x;
	cursor.pos_y += drift.y;
	cursor.pos_z += drift.z;

	set_view_type(VIEW_TYPE_USER);
}

void View3DController::cursor_zoom(const Ref<InputEventWithModifiers> in_event, const Vector2 &in_relative) {
	float speed = 1 / 80.0;
	if (_is_fast_drag(in_event)) {
		speed *= 10;
	}

	const bool horizontal = zoom_style == ZOOM_HORIZONTAL;
	const real_t along = horizontal ? in_relative.x : in_relative.y;
	// Dragging right zooms in, while dragging down zooms out.
	const real_t growth = horizontal ? -along : along;
	// The negative direction takes the reciprocal, so the scale stays positive.
	if (along > 0) {
		scale_cursor_distance(1 + growth * speed);
	} else if (along < 0) {
		scale_cursor_distance(1.0 / (1 - growth * speed));
	}
}

void View3DController::scale_cursor_distance(const float in_scale) {
	const ViewDepthLimits limits(clip.near_distance, clip.far_distance);
	cursor.distance = limits.hold(cursor.distance * in_scale);

	// Lets the editor hint when zooming keeps hitting a limit.
	if (cursor.distance == limits.high || cursor.distance == limits.low) {
		zoom_failed_attempts_count++;
	} else {
		zoom_failed_attempts_count = 0;
	}
	emit_signal(CACHED_NAME("cursor_distance_scaled"));
}

void View3DController::scale_freelook_speed(const float in_scale) {
	flight.speed = ViewDepthLimits(clip.near_distance, clip.far_distance).hold(flight.speed * in_scale);
	emit_signal(CACHED_NAME("freelook_speed_scaled"));
}

void View3DController::_smooth_eye(const Cursor &in_from, real_t in_delta_arg) {
	// No inertia gives a huge factor, which the clamp turns into an instant move.
	const double factor = (1.0 / flight.inertia) * in_delta_arg;
	cursor_interp.eye_pos_x = Math::lerp(in_from.eye_pos_x, cursor.eye_pos_x, CLAMP(factor, 0, 1));
	cursor_interp.eye_pos_y = Math::lerp(in_from.eye_pos_y, cursor.eye_pos_y, CLAMP(factor, 0, 1));
	cursor_interp.eye_pos_z = Math::lerp(in_from.eye_pos_z, cursor.eye_pos_z, CLAMP(factor, 0, 1));
}

void View3DController::_smooth_rotation(const Cursor &in_from, real_t in_delta_arg) {
	const real_t weight = MIN(1.f, in_delta_arg * (1 / orbit_inertia));
	cursor_interp.x_rot = view_ease_angle(in_from.x_rot, cursor.x_rot, weight);
	cursor_interp.y_rot = view_ease_angle(in_from.y_rot, cursor.y_rot, weight);
}

void View3DController::_smooth_focus(const Cursor &in_from, real_t in_delta_arg) {
	if (translation_inertia > 0) {
		const double weight = MIN(1.0, in_delta_arg * (1 / translation_inertia));
		cursor_interp.pos_x = Math::lerp(in_from.pos_x, cursor.pos_x, weight);
		cursor_interp.pos_y = Math::lerp(in_from.pos_y, cursor.pos_y, weight);
		cursor_interp.pos_z = Math::lerp(in_from.pos_z, cursor.pos_z, weight);
	}
	if (zoom_inertia > 0) {
		cursor_interp.distance = Math::lerp(in_from.distance, cursor.distance, MIN((float)1.0, in_delta_arg * (1 / zoom_inertia)));
	}
}

// In freelook the focus hangs in front of the eye, not the other way around.
void View3DController::_place_focus_ahead_of_eye() {
	const Vector3 forward = _to_camera_transform(cursor_interp).basis.xform(Vector3(0, 0, -1));
	cursor_interp.pos_x = cursor_interp.eye_pos_x + forward.x * cursor_interp.distance;
	cursor_interp.pos_y = cursor_interp.eye_pos_y + forward.y * cursor_interp.distance;
	cursor_interp.pos_z = cursor_interp.eye_pos_z + forward.z * cursor_interp.distance;
}

void View3DController::update_camera(const real_t in_delta_arg) {
	const Cursor previous = cursor_interp;
	cursor_interp = cursor;
	bool unchanged = true;

	if (in_delta_arg > 0) {
		if (flight.active) {
			_smooth_eye(previous, in_delta_arg);
		}
		if (orbit_inertia > 0) {
			_smooth_rotation(previous, in_delta_arg);
		}
		if (flight.active) {
			_place_focus_ahead_of_eye();
		} else {
			_smooth_focus(previous, in_delta_arg);
		}
		unchanged = previous.looks_same_as(cursor_interp);
	}

	if (in_delta_arg == 0 || !unchanged) {
		emit_signal(CACHED_NAME("cursor_interpolated"));
	}
}

Vector3 View3DController::_get_freelook_direction() const {
	const Transform3D camera = to_camera_transform();

	// Fully locked keeps forward level. Either lock keeps up pointing straight up.
	Vector3 forward = camera.basis.xform(Vector3(0, 0, -1));
	if (flight.scheme == FREELOOK_FULLY_AXIS_LOCKED) {
		forward = Vector3(0, 0, -1).rotated(Vector3(0, 1, 0), camera.get_basis().get_euler().y);
	}
	const Vector3 right = camera.basis.xform(Vector3(1, 0, 0));
	Vector3 up = Vector3(0, 1, 0);
	if (flight.scheme != FREELOOK_PARTIALLY_AXIS_LOCKED && flight.scheme != FREELOOK_FULLY_AXIS_LOCKED) {
		up = camera.basis.xform(Vector3(0, 1, 0));
	}

	const ShortcutName keys[6] = { SHORTCUT_FREELOOK_LEFT, SHORTCUT_FREELOOK_RIGHT, SHORTCUT_FREELOOK_FORWARD, SHORTCUT_FREELOOK_BACKWARDS, SHORTCUT_FREELOOK_UP, SHORTCUT_FREELOOK_DOWN };
	const Vector3 ways[6] = { -right, right, forward, -forward, up, -up };
	Vector3 direction;
	for (int i = 0; i < 6; i++) {
		if (DebuggerHelpers::is_shortcut_pressed(keys[i], inputs)) {
			direction += ways[i];
		}
	}
	return direction;
}

real_t View3DController::_get_boosted_freelook_speed() const {
	real_t speed = flight.speed;
	if (DebuggerHelpers::is_shortcut_pressed(SHORTCUT_FREELOOK_SPEED_MOD, inputs)) {
		speed *= 3.0;
	}
	if (DebuggerHelpers::is_shortcut_pressed(SHORTCUT_FREELOOK_SLOW_MOD, inputs)) {
		speed *= 0.333333;
	}
	return speed;
}

void View3DController::update_freelook(const float in_delta_arg) {
	if (!flight.active) {
		return;
	}
	// Two statements, so that shortcuts are read in a fixed order.
	const Vector3 direction = _get_freelook_direction();
	const real_t speed = _get_boosted_freelook_speed();
	cursor.move(direction * speed * in_delta_arg);
}

#endif // DEBUG_ENABLED && !SPATIAL_DISABLED
