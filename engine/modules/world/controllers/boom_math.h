/**************************************************************************/
/*  boom_math.h                                                           */

#pragma once

#include "smoothing.h"

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// The point the camera wants. The shoulder offset moves it right and up, then the length runs back along the arm.
[[nodiscard]] inline Vector3 boom_target(const Vector3 &p_pivot, const Basis &p_basis, const Vector2 &p_shoulder, float p_length) {
	return p_pivot + p_basis.xform(Vector3(p_shoulder.x, p_shoulder.y, p_length));
}

// Moves the shoulder side toward the side the player wants. One is the offset as set and minus one is its mirror.
[[nodiscard]] inline float ease_side(float p_current, bool p_swapped, float p_speed, float p_delta) {
	return Math::lerp(p_current, p_swapped ? -1.0f : 1.0f, smooth_factor(p_speed, p_delta));
}

// Where the camera believes the pivot is. A lag of zero or less follows the pivot at once, and a longer lag trails it.
// MSVC reports a divide by 0 here after inlining a lag it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline Vector3 trail_pivot(const Vector3 &p_trailing, const Vector3 &p_pivot, float p_lag, float p_delta) {
	return p_lag <= 0.0f ? p_pivot : p_trailing.lerp(p_pivot, smooth_factor(1.0f / p_lag, p_delta));
}
ORBLIT_MSVC_WARNING_POP

// Pulls in at once so the camera is never held inside a wall. Eases out so it does not pop back.
[[nodiscard]] inline float ease_length(float p_current, float p_goal, float p_ease_speed, float p_delta) {
	return p_goal <= p_current ? p_goal : Math::lerp(p_current, p_goal, smooth_factor(p_ease_speed, p_delta));
}
