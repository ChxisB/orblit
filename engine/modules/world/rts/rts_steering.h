/**************************************************************************/
/*  rts_steering.h                                                        */

#pragma once

#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// Movement over the ground, on x and z. Pure, so a test runs it with no scene. The height of the mover is never changed.
namespace RtsSteering {

[[nodiscard]] inline float get_flat_distance(const Vector3 &p_from, const Vector3 &p_to) {
	return Vector2(p_to.x - p_from.x, p_to.z - p_from.z).length();
}

// The spot after moving p_travel meters toward a point. The mover stops once it is within the stop distance, and never
// steps past it. A target or a travel that is not finite leaves the mover where it is.
[[nodiscard]] inline Vector3 get_step(const Vector3 &p_from, const Vector3 &p_to, float p_travel, float p_stop_distance) {
	const float distance = get_flat_distance(p_from, p_to);
	const float travel = MIN(p_travel, distance - MAX(p_stop_distance, 0.0f));
	if (!Math::is_finite(distance) || !Math::is_finite(p_travel) || travel <= 0.0f) {
		return p_from;
	}
	const float along = travel / distance;
	return Vector3(p_from.x + (p_to.x - p_from.x) * along, p_from.y, p_from.z + (p_to.z - p_from.z) * along);
}

} // namespace RtsSteering
