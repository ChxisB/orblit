/**************************************************************************/
/*  view_spatial_controller.cpp                                                */

#if defined(DEBUG_ENABLED) && !defined(SPATIAL_DISABLED)

#include "view_spatial_controller.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/shortcut.h"

// The editor owns the mouse outright. A running game may have set its own mode,
// so there it is only overridden.
static void view_set_mouse_mode(Input::MouseMode in_mode) {
	if (Engine::get_singleton()->is_editor_hint()) {
		Input::get_singleton()->set_mouse_mode(in_mode);
	} else {
		Input::get_singleton()->set_mouse_mode_override(in_mode);
	}
}

static String view_type_base_name(View3DController::ViewType in_view, bool in_orthogonal) {
	switch (in_view) {
		case View3DController::VIEW_TYPE_USER:
			return in_orthogonal ? RTR("Orthogonal") : RTR("Perspective");
		case View3DController::VIEW_TYPE_TOP:
			return in_orthogonal ? RTR("Top Orthogonal") : RTR("Top Perspective");
		case View3DController::VIEW_TYPE_BOTTOM:
			return in_orthogonal ? RTR("Bottom Orthogonal") : RTR("Bottom Perspective");
		case View3DController::VIEW_TYPE_LEFT:
			return in_orthogonal ? RTR("Left Orthogonal") : RTR("Left Perspective");
		case View3DController::VIEW_TYPE_RIGHT:
			return in_orthogonal ? RTR("Right Orthogonal") : RTR("Right Perspective");
		case View3DController::VIEW_TYPE_FRONT:
			return in_orthogonal ? RTR("Front Orthogonal") : RTR("Front Perspective");
		case View3DController::VIEW_TYPE_REAR:
			return in_orthogonal ? RTR("Rear Orthogonal") : RTR("Rear Perspective");
	}
	return String();
}

Transform3D View3DController::Cursor::get_focus_transform() const {
	Transform3D transform;
	transform.translate_local(Vector3(pos_x, pos_y, pos_z));
	transform.basis.rotate(Vector3(1, 0, 0), -x_rot);
	transform.basis.rotate(Vector3(0, 1, 0), -y_rot);
	return transform;
}

bool View3DController::Cursor::looks_same_as(const Cursor &in_other) const {
	constexpr real_t tolerance = 0.001;
	// Positions are doubles, so they can be told apart much more finely.
	constexpr double position_tolerance = 0.000001;

	const bool same_angles = Math::is_equal_approx(x_rot, in_other.x_rot, tolerance) && Math::is_equal_approx(y_rot, in_other.y_rot, tolerance);
	const bool same_position = Math::is_equal_approx(pos_x, in_other.pos_x, position_tolerance) && Math::is_equal_approx(pos_y, in_other.pos_y, position_tolerance) && Math::is_equal_approx(pos_z, in_other.pos_z, position_tolerance);
	return same_angles && same_position && Math::is_equal_approx(distance, in_other.distance, tolerance) && Math::is_equal_approx(fov_scale, in_other.fov_scale, tolerance);
}

void View3DController::Cursor::move(const Vector3 &in_motion) {
	pos_x += in_motion.x;
	pos_y += in_motion.y;
	pos_z += in_motion.z;
	eye_pos_x += in_motion.x;
	eye_pos_y += in_motion.y;
	eye_pos_z += in_motion.z;
}

Transform3D View3DController::_to_camera_transform(const Cursor &in_cursor) const {
	Transform3D camera = in_cursor.get_focus_transform();
	// An orthogonal camera has no real distance, so it sits mid depth range.
	const real_t back = orthogonal ? real_t((clip.far_distance - clip.near_distance) / 2.0) : in_cursor.distance;
	camera.translate_local(0, 0, back);
	return camera;
}

void View3DController::set_shortcut(const ShortcutName in_name_arg, const Ref<Shortcut> &in_shortcut) {
	inputs[in_name_arg] = in_shortcut;
}

Key View3DController::emulate_numpad_key(const Key in_code_arg) const {
	const bool number_row = in_code_arg >= Key::KEY_0 && in_code_arg <= Key::KEY_9;
	return (emulate_numpad && number_row) ? in_code_arg - Key::KEY_0 + Key::KP_0 : in_code_arg;
}

// A named side goes orthogonal by itself when that is allowed, and turning away
// from it undoes only what was automatic.
View3DController::OrthogonalMode View3DController::_get_orthogonal_mode_for(ViewType in_view) const {
	if (in_view == VIEW_TYPE_USER) {
		return orthogonal == ORTHOGONAL_AUTO ? ORTHOGONAL_DISABLED : orthogonal;
	}
	return (auto_orthogonal_allowed && orthogonal != ORTHOGONAL_ENABLED) ? ORTHOGONAL_AUTO : orthogonal;
}

void View3DController::set_view_type(const ViewType in_view) {
	const OrthogonalMode mode = _get_orthogonal_mode_for(in_view);
	if (view_type == in_view && orthogonal == mode) {
		return;
	}
	view_type = in_view;
	orthogonal = mode;
	emit_signal(CACHED_NAME("view_state_changed"));
}

String View3DController::get_view_type_name() const {
	String name = view_type_base_name(view_type, orthogonal);
	if (orthogonal == ORTHOGONAL_AUTO) {
		// TRANSLATORS: This will be appended to the view name when Auto Orthogonal is enabled.
		name += " " + RTR("[auto]");
	}
	return name;
}

void View3DController::force_auto_orthogonal() {
	if (auto_orthogonal_allowed) {
		orthogonal = ORTHOGONAL_AUTO;
	}
}

void View3DController::set_auto_orthogonal_allowed(const bool in_enabled) {
	auto_orthogonal_allowed = in_enabled;
	// Keep what is on screen, now as a choice that turning will not undo.
	if (!in_enabled && orthogonal == ORTHOGONAL_AUTO) {
		orthogonal = ORTHOGONAL_ENABLED;
	}
}

void View3DController::set_freelook_base_speed(const float in_speed) {
	flight.base_speed = in_speed;
	flight.speed = in_speed;
}

void View3DController::set_freelook_enabled(const bool in_enabled) {
	if (flight.active == in_enabled) {
		return;
	}
	flight.active = in_enabled;

	// The two modes turn around different points, so smoothing across the switch
	// would jump. Start the new mode from what is on screen.
	cursor = cursor_interp;

	if (flight.active) {
		_enter_freelook();
	} else {
		_leave_freelook();
	}
	emit_signal(CACHED_NAME("freelook_changed"));
}

void View3DController::_enter_freelook() {
	const Vector3 forward = to_camera_transform().basis.xform(Vector3(0, 0, -1));
	cursor.eye_pos_x = cursor.pos_x - cursor.distance * forward.x;
	cursor.eye_pos_y = cursor.pos_y - cursor.distance * forward.y;
	cursor.eye_pos_z = cursor.pos_z - cursor.distance * forward.z;
	// The smoothed eye must agree, or inertia would swoop in from the old one.
	cursor_interp.eye_pos_x = cursor.eye_pos_x;
	cursor_interp.eye_pos_y = cursor.eye_pos_y;
	cursor_interp.eye_pos_z = cursor.eye_pos_z;

	if (flight.speed_follows_zoom) {
		flight.speed = flight.base_speed * cursor.distance;
	}

	// Capture hides the mouse and lets it turn without ever reaching an edge.
	flight.return_mouse_position = Input::get_singleton()->get_mouse_position();
	view_set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
}

void View3DController::_leave_freelook() {
	view_set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
	// The system centers the pointer when capture ends, so put it back.
	Input::get_singleton()->warp_mouse(flight.return_mouse_position);
}

Point2 View3DController::get_warped_mouse_motion(const Ref<InputEventMouseMotion> &in_event, const Rect2 &in_surface_rect) const {
	return warped_mouse_panning ? Input::get_singleton()->warp_mouse_motion(in_event, in_surface_rect) : in_event->get_relative();
}

void View3DController::register_members() {
	const char *signals[] = { "view_state_changed", "fov_scaled", "freelook_changed", "freelook_speed_scaled", "cursor_panned", "cursor_interpolated", "cursor_distance_scaled" };
	for (const char *signal_name : signals) {
		ADD_SIGNAL(MethodInfo(signal_name));
	}
}

#endif // DEBUG_ENABLED && !SPATIAL_DISABLED
