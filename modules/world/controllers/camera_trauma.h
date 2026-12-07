/**************************************************************************/
/*  camera_trauma.h                                                       */

#pragma once

#include "core/math/math_funcs.h"
#include "core/math/vector3.h"

struct TraumaState {
	// From zero (calm) to one (the hardest shake).
	float trauma = 0.0f;
	// Seconds the current shake has run. It stops at calm, so a shake starts the same way each time.
	float time = 0.0f;
};

// The shake is the angle times the square of the trauma times smooth noise, so a small scare is a tremor
// and a big one is violent. Pure, so a test runs it with no scene and a tick allocates nothing.
namespace CameraTrauma {

// Trauma lost each second.
constexpr float DECAY = 1.0f;

[[nodiscard]] inline TraumaState add(TraumaState in_state_arg, float in_amount) {
	in_state_arg.trauma = CLAMP(in_state_arg.trauma + MAX(in_amount, 0.0f), 0.0f, 1.0f);
	return in_state_arg;
}

[[nodiscard]] inline TraumaState step(TraumaState in_state_arg, float in_delta_arg) {
	in_state_arg.trauma = MAX(in_state_arg.trauma - DECAY * in_delta_arg, 0.0f);
	in_state_arg.time = in_state_arg.trauma > 0.0f ? in_state_arg.time + in_delta_arg : 0.0f;
	return in_state_arg;
}

// Pitch, yaw and roll in radians. Two sines an axis, at rates that share no factor, so the shake does not repeat
// in a way the eye can see. The pair is summed and halved, so the noise stays between minus one and one.
[[nodiscard]] inline Vector3 shake(float in_max_angle, const TraumaState &in_state_arg) {
	constexpr float RATES[3][2] = { { 11.0f, 17.3f }, { 13.7f, 19.1f }, { 9.3f, 15.7f } };
	constexpr float PHASES[3][2] = { { 0.0f, 1.3f }, { 2.1f, 0.7f }, { 3.4f, 2.6f } };
	float noise[3];
	for (int axis = 0; axis < 3; axis++) {
		noise[axis] = 0.5f * (Math::sin(RATES[axis][0] * in_state_arg.time + PHASES[axis][0]) + Math::sin(RATES[axis][1] * in_state_arg.time + PHASES[axis][1]));
	}
	return Vector3(noise[0], noise[1], noise[2]) * (in_max_angle * in_state_arg.trauma * in_state_arg.trauma);
}

} // namespace CameraTrauma
