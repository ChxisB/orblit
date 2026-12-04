/**************************************************************************/
/*  boom_math.h                                                           */

#pragma once

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// The point the camera wants. The shoulder offset moves it right and up, then the length runs back along the arm.
[[nodiscard]] inline Vector3 boom_target(const Vector3 &p_pivot, const Basis &p_basis, const Vector2 &p_shoulder, float p_length) {
	return p_pivot + p_basis.xform(Vector3(p_shoulder.x, p_shoulder.y, p_length));
}

// Pulls in at once so the camera is never held inside a wall. Eases out so it does not pop back.
[[nodiscard]] inline float ease_length(float p_current, float p_goal, float p_ease_speed, float p_delta) {
	if (p_goal <= p_current || p_ease_speed <= 0.0f) {
		return p_goal;
	}
	return Math::lerp(p_current, p_goal, 1.0f - Math::exp(-p_ease_speed * p_delta));
}
