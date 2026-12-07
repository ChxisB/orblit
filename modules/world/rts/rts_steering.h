/**************************************************************************/
/*  rts_steering.h                                                        */

#pragma once

#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// Movement over the ground, on x and z. Pure, so a test runs it with no scene. The height of the mover is never changed.
namespace RtsSteering {

[[nodiscard]] inline float get_flat_distance(const Vector3 &in_from, const Vector3 &in_to) {
	return Vector2(in_to.x - in_from.x, in_to.z - in_from.z).length();
}

// The spot after one step toward a point. The mover stops once it is within the stop distance, and never steps past it.
// A target or a speed that is not finite leaves the mover where it is.
[[nodiscard]] inline Vector3 get_step(const Vector3 &in_from, const Vector3 &in_to, float in_speed, float in_delta_arg, float in_stop_distance) {
	const float distance = get_flat_distance(in_from, in_to);
	const float stop = MAX(in_stop_distance, 0.0f);
	const float step = in_speed * in_delta_arg;
	const float travel = MIN(step, distance - stop);
	if (!Math::is_finite(distance) || !Math::is_finite(step) || travel <= 0.0f) {
		return in_from;
	}
	const float along = travel / distance;
	return Vector3(in_from.x + (in_to.x - in_from.x) * along, in_from.y, in_from.z + (in_to.z - in_from.z) * along);
}

} // namespace RtsSteering
