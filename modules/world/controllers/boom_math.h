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

// Pulls in at once so the camera is never held inside a wall. Eases out so it does not pop back.
[[nodiscard]] inline float ease_length(float in_current, float in_goal, float in_ease_speed, float in_delta_arg) {
	return in_goal <= in_current ? in_goal : Math::lerp(in_current, in_goal, smooth_factor(in_ease_speed, in_delta_arg));
}
