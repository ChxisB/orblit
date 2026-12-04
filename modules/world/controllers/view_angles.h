/**************************************************************************/
/*  view_angles.h                                                         */

#pragma once

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// A value, not an Object, so a tick builds one on the stack and allocates nothing.
// Yaw turns left when it grows. Pitch looks up when it grows.
class ViewAngles final {
	float yaw = 0.0f;
	float pitch = 0.0f;

public:
	// Just under a quarter turn, so the camera cannot flip over the pole.
	static constexpr float PITCH_LIMIT = float(Math::PI) * 0.5f - 0.01f;

	ViewAngles() = default;
	ViewAngles(float in_yaw, float in_pitch) :
			yaw(Math::wrapf(in_yaw, -float(Math::PI), float(Math::PI))),
			pitch(CLAMP(in_pitch, -PITCH_LIMIT, PITCH_LIMIT)) {}

	// The delta is radians, already scaled by the caller. The limit can only tighten the pitch.
	[[nodiscard]] ViewAngles rotated(const Vector2 &in_delta_arg, float in_pitch_limit) const {
		const float limit = CLAMP(in_pitch_limit, 0.0f, PITCH_LIMIT);
		return ViewAngles(yaw + in_delta_arg.x, CLAMP(pitch + in_delta_arg.y, -limit, limit));
	}

	[[nodiscard]] float get_yaw() const { return yaw; }
	[[nodiscard]] float get_pitch() const { return pitch; }
	[[nodiscard]] Basis get_basis() const { return Basis::from_euler(Vector3(pitch, yaw, 0.0f)); }

	// A move of (0, -1) is forward, as `Input::get_vector` gives it.
	[[nodiscard]] Vector3 get_flat_direction(const Vector2 &in_move) const {
		const float sine = Math::sin(yaw);
		const float cosine = Math::cos(yaw);
		return Vector3(in_move.x * cosine + in_move.y * sine, 0.0f, in_move.y * cosine - in_move.x * sine);
	}
};
