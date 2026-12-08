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

// The spot after moving in_travel meters toward a point. The mover stops once it is within the stop distance, and never
// steps past it. A target or a travel that is not finite leaves the mover where it is.
[[nodiscard]] inline Vector3 get_step(const Vector3 &in_from, const Vector3 &in_to, float in_travel, float in_stop_distance) {
	const float distance = get_flat_distance(in_from, in_to);
	const float travel = MIN(in_travel, distance - MAX(in_stop_distance, 0.0f));
	if (!Math::is_finite(distance) || !Math::is_finite(in_travel) || travel <= 0.0f) {
		return in_from;
	}
	const float along = travel / distance;
	return Vector3(in_from.x + (in_to.x - in_from.x) * along, in_from.y, in_from.z + (in_to.z - in_from.z) * along);
}

} // namespace RtsSteering
