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
[[nodiscard]] inline float get_edge_axis(float p_ratio, float p_margin) {
	if (p_margin <= 0.0f) {
		return 0.0f;
	}
	if (p_ratio < p_margin) {
		return -MIN((p_margin - p_ratio) / p_margin, 1.0f);
	}
	if (p_ratio > 1.0f - p_margin) {
		return MIN((p_ratio - (1.0f - p_margin)) / p_margin, 1.0f);
	}
	return 0.0f;
}
ORBLIT_MSVC_WARNING_POP

// The pan intent from the mouse spot, as a share of the screen from zero to one on each axis. x runs right and y runs
// forward, so the top edge is forward. Zero inside the margin, full at the edge, and full past it.
[[nodiscard]] inline Vector2 get_edge_scroll(const Vector2 &p_mouse, float p_margin) {
	if (!p_mouse.is_finite()) {
		return Vector2();
	}
	return Vector2(get_edge_axis(p_mouse.x, p_margin), -get_edge_axis(p_mouse.y, p_margin));
}

[[nodiscard]] inline float get_height(const RtsCameraSettings &p_settings, float p_zoom) {
	return Math::lerp(p_settings.min_height, p_settings.max_height, CLAMP(p_zoom, 0.0f, 1.0f));
}

// Height and pitch both come from the same zoom share, so one wheel turn changes both together.
[[nodiscard]] inline float get_pitch(const RtsCameraSettings &p_settings, float p_zoom) {
	return CLAMP(Math::lerp(p_settings.near_pitch, p_settings.far_pitch, CLAMP(p_zoom, 0.0f, 1.0f)), MIN_PITCH, MAX_PITCH);
}

[[nodiscard]] inline float get_zoom_after(const RtsCameraSettings &p_settings, float p_zoom, float p_steps) {
	return CLAMP(p_zoom - p_steps * p_settings.zoom_step, 0.0f, 1.0f);
}

// How far the focus moves on the ground. Intent is turned by the yaw, so forward is always up the screen. A diagonal
// is no faster than a straight line.
[[nodiscard]] inline Vector3 get_pan_motion(const RtsCameraSettings &p_settings, const RtsCameraPose &p_pose, const Vector2 &p_intent, float p_delta) {
	const Vector2 intent = p_intent.length_squared() > 1.0f ? p_intent.normalized() : p_intent;
	const float sin_yaw = Math::sin(p_pose.yaw);
	const float cos_yaw = Math::cos(p_pose.yaw);
	const Vector3 forward(-sin_yaw, 0, -cos_yaw);
	const Vector3 right(cos_yaw, 0, -sin_yaw);
	return (right * intent.x + forward * intent.y) * (p_settings.pan_rate * get_height(p_settings, p_pose.zoom) * p_delta);
}

// Only x and z are held inside. The height of the focus is left as it is.
[[nodiscard]] inline Vector3 clamp_focus(const Rect2 &p_bounds, const Vector3 &p_focus) {
	if (!p_bounds.has_area()) {
		return p_focus;
	}
	return Vector3(CLAMP(p_focus.x, p_bounds.position.x, p_bounds.position.x + p_bounds.size.x), p_focus.y,
			CLAMP(p_focus.z, p_bounds.position.y, p_bounds.position.y + p_bounds.size.y));
}

// The share of the remaining distance to cover this frame. A frame that lasts twice as long covers the same ground as
// two short ones, so the frame rate does not change where the camera ends up.
[[nodiscard]] inline float get_smooth_factor(float p_speed, float p_delta) {
	return p_speed <= 0.0f ? 1.0f : 1.0f - Math::exp(-p_speed * p_delta);
}

[[nodiscard]] inline RtsCameraPose get_smoothed(const RtsCameraPose &p_current, const RtsCameraPose &p_goal, float p_speed, float p_delta) {
	const float weight = get_smooth_factor(p_speed, p_delta);
	RtsCameraPose pose;
	pose.focus = p_current.focus.lerp(p_goal.focus, weight);
	pose.yaw = Math::lerp(p_current.yaw, p_goal.yaw, weight);
	pose.zoom = Math::lerp(p_current.zoom, p_goal.zoom, weight);
	return pose;
}

// The camera sits above and behind the focus and looks straight at it.
[[nodiscard]] inline Transform3D get_transform(const RtsCameraSettings &p_settings, const RtsCameraPose &p_pose) {
	const float pitch = get_pitch(p_settings, p_pose.zoom);
	const Basis basis = Basis(Vector3(0, 1, 0), p_pose.yaw) * Basis(Vector3(1, 0, 0), -pitch);
	const float distance = get_height(p_settings, p_pose.zoom) / Math::sin(pitch);
	return Transform3D(basis, p_pose.focus + basis.get_column(2) * distance);
}

// Where a ray meets the flat ground at p_height. False when the ray runs level or points away from the ground.
// MSVC reports a divide by 0 here after inlining a direction it cannot see is not level.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline bool get_ground_hit(const Vector3 &p_origin, const Vector3 &p_direction, float p_height, Vector3 &r_point) {
	if (!p_origin.is_finite() || !p_direction.is_finite() || Math::abs(p_direction.y) < CMP_EPSILON) {
		return false;
	}
	const float along = (p_height - p_origin.y) / p_direction.y;
	if (along < 0.0f) {
		return false;
	}
	r_point = p_origin + p_direction * along;
	return true;
}
ORBLIT_MSVC_WARNING_POP

} // namespace RtsCameraMath
