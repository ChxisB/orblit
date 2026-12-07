/**************************************************************************/
/*  boom_math.h                                                           */

#pragma once

#include "smoothing.h"

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// The point the camera wants. The shoulder offset moves it right and up, then the length runs back along the arm.
[[nodiscard]] inline Vector3 boom_target(const Vector3 &in_pivot, const Basis &in_basis, const Vector2 &in_shoulder, float in_length_arg) {
	return in_pivot + in_basis.xform(Vector3(in_shoulder.x, in_shoulder.y, in_length_arg));
}

// Moves the shoulder side toward the side the player wants. One is the offset as set and minus one is its mirror.
[[nodiscard]] inline float ease_side(float in_current, bool in_swapped, float in_speed, float in_delta_arg) {
	return Math::lerp(in_current, in_swapped ? -1.0f : 1.0f, smooth_factor(in_speed, in_delta_arg));
}

// Where the camera believes the pivot is. A lag of zero or less follows the pivot at once, and a longer lag trails it.
// MSVC reports a divide by 0 here after inlining a lag it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline Vector3 trail_pivot(const Vector3 &in_trailing, const Vector3 &in_pivot, float in_lag, float in_delta_arg) {
	return in_lag <= 0.0f ? in_pivot : in_trailing.lerp(in_pivot, smooth_factor(1.0f / in_lag, in_delta_arg));
}
ORBLIT_MSVC_WARNING_POP

// Pulls in at once so the camera is never held inside a wall. Eases out so it does not pop back.
[[nodiscard]] inline float ease_length(float in_current, float in_goal, float in_ease_speed, float in_delta_arg) {
	return in_goal <= in_current ? in_goal : Math::lerp(in_current, in_goal, smooth_factor(in_ease_speed, in_delta_arg));
}
