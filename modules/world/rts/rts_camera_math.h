/**************************************************************************/
/*  rts_camera_math.h                                                     */

#pragma once

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/rect2.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

struct RtsCameraSettings {
	// Share of the screen, from each edge, where the mouse starts to scroll the view.
	float edge_margin = 0.03f;
	// Heights the focus moves each second at full intent, so a far camera crosses more ground.
	float pan_rate = 1.0f;
	float min_height = 8.0f;
	float max_height = 50.0f;
	// The angle below the horizon the camera looks at, in radians, at the nearest and the farthest zoom.
	float near_pitch = 0.61f;
	float far_pitch = 1.22f;
	// The share of the zoom range that one wheel step covers.
	float zoom_step = 0.1f;
	// How fast the camera catches up with its goal, per second. Zero or less means at once.
	float smooth_speed = 10.0f;
	// The ground rectangle the focus stays inside, on x and z. A rectangle with no area means no limit.
	Rect2 bounds;
};

// Where the camera wants to be. The focus is the ground point it looks at. Zoom runs from zero at the nearest to one at the farthest.
struct RtsCameraPose {
	Vector3 focus;
	float yaw = 0.0f;
	float zoom = 0.5f;
};

// Pure, so a test runs it with no scene and a frame allocates nothing.
namespace RtsCameraMath {

// A steep pitch makes the camera height over its distance tiny at the ends, so the pitch stays off both.
constexpr float MIN_PITCH = 0.1f;
constexpr float MAX_PITCH = 1.5f;

// MSVC reports a divide by 0 here after inlining a margin it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline float get_edge_axis(float in_ratio, float in_margin) {
	if (in_margin <= 0.0f) {
		return 0.0f;
	}
	if (in_ratio < in_margin) {
		return -MIN((in_margin - in_ratio) / in_margin, 1.0f);
	}
	if (in_ratio > 1.0f - in_margin) {
		return MIN((in_ratio - (1.0f - in_margin)) / in_margin, 1.0f);
	}
	return 0.0f;
}
ORBLIT_MSVC_WARNING_POP

// The pan intent from the mouse spot, as a share of the screen from zero to one on each axis. x runs right and y runs
// forward, so the top edge is forward. Zero inside the margin, full at the edge, and full past it.
[[nodiscard]] inline Vector2 get_edge_scroll(const Vector2 &in_mouse, float in_margin) {
	if (!in_mouse.is_finite()) {
		return Vector2();
	}
	return Vector2(get_edge_axis(in_mouse.x, in_margin), -get_edge_axis(in_mouse.y, in_margin));
}

[[nodiscard]] inline float get_height(const RtsCameraSettings &in_settings, float in_zoom) {
	return Math::lerp(in_settings.min_height, in_settings.max_height, CLAMP(in_zoom, 0.0f, 1.0f));
}

// Height and pitch both come from the same zoom share, so one wheel turn changes both together.
[[nodiscard]] inline float get_pitch(const RtsCameraSettings &in_settings, float in_zoom) {
	return CLAMP(Math::lerp(in_settings.near_pitch, in_settings.far_pitch, CLAMP(in_zoom, 0.0f, 1.0f)), MIN_PITCH, MAX_PITCH);
}

[[nodiscard]] inline float get_zoom_after(const RtsCameraSettings &in_settings, float in_zoom, float in_steps) {
	return CLAMP(in_zoom - in_steps * in_settings.zoom_step, 0.0f, 1.0f);
}

// How far the focus moves on the ground. Intent is turned by the yaw, so forward is always up the screen. A diagonal
// is no faster than a straight line.
[[nodiscard]] inline Vector3 get_pan_motion(const RtsCameraSettings &in_settings, const RtsCameraPose &in_pose, const Vector2 &in_intent, float in_delta_arg) {
	const Vector2 intent = in_intent.length_squared() > 1.0f ? in_intent.normalized() : in_intent;
	const float sin_yaw = Math::sin(in_pose.yaw);
	const float cos_yaw = Math::cos(in_pose.yaw);
	const Vector3 forward(-sin_yaw, 0, -cos_yaw);
	const Vector3 right(cos_yaw, 0, -sin_yaw);
	return (right * intent.x + forward * intent.y) * (in_settings.pan_rate * get_height(in_settings, in_pose.zoom) * in_delta_arg);
}

// Only x and z are held inside. The height of the focus is left as it is.
[[nodiscard]] inline Vector3 clamp_focus(const Rect2 &in_bounds_arg, const Vector3 &in_focus) {
	if (!in_bounds_arg.has_area()) {
		return in_focus;
	}
	return Vector3(CLAMP(in_focus.x, in_bounds_arg.position.x, in_bounds_arg.position.x + in_bounds_arg.size.x), in_focus.y,
			CLAMP(in_focus.z, in_bounds_arg.position.y, in_bounds_arg.position.y + in_bounds_arg.size.y));
}

// The share of the remaining distance to cover this frame. A frame that lasts twice as long covers the same ground as
// two short ones, so the frame rate does not change where the camera ends up.
[[nodiscard]] inline float get_smooth_factor(float in_speed, float in_delta_arg) {
	return in_speed <= 0.0f ? 1.0f : 1.0f - Math::exp(-in_speed * in_delta_arg);
}

[[nodiscard]] inline RtsCameraPose get_smoothed(const RtsCameraPose &in_current, const RtsCameraPose &in_goal, float in_speed, float in_delta_arg) {
	const float weight = get_smooth_factor(in_speed, in_delta_arg);
	RtsCameraPose pose;
	pose.focus = in_current.focus.lerp(in_goal.focus, weight);
	pose.yaw = Math::lerp(in_current.yaw, in_goal.yaw, weight);
	pose.zoom = Math::lerp(in_current.zoom, in_goal.zoom, weight);
	return pose;
}

// The camera sits above and behind the focus and looks straight at it.
[[nodiscard]] inline Transform3D get_transform(const RtsCameraSettings &in_settings, const RtsCameraPose &in_pose) {
	const float pitch = get_pitch(in_settings, in_pose.zoom);
	const Basis basis = Basis(Vector3(0, 1, 0), in_pose.yaw) * Basis(Vector3(1, 0, 0), -pitch);
	const float distance = get_height(in_settings, in_pose.zoom) / Math::sin(pitch);
	return Transform3D(basis, in_pose.focus + basis.get_column(2) * distance);
}

// Where a ray meets the flat ground at in_height_arg. False when the ray runs level or points away from the ground.
// MSVC reports a divide by 0 here after inlining a direction it cannot see is not level.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline bool get_ground_hit(const Vector3 &in_origin, const Vector3 &in_direction, float in_height_arg, Vector3 &out_point) {
	if (!in_origin.is_finite() || !in_direction.is_finite() || Math::abs(in_direction.y) < CMP_EPSILON) {
		return false;
	}
	const float along = (in_height_arg - in_origin.y) / in_direction.y;
	if (along < 0.0f) {
		return false;
	}
	out_point = in_origin + in_direction * along;
	return true;
}
ORBLIT_MSVC_WARNING_POP

} // namespace RtsCameraMath
