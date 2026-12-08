/**************************************************************************/
/*  eye_motion.h                                                          */

#pragma once

#include "smoothing.h"

#include "core/math/math_funcs.h"
#include "core/math/vector3.h"

// Every amount starts at zero, so a controller that sets none of them leaves the eye where it was.
// The footstep cadence is the one exception, because it only says how often a step is reported.
struct EyeSettings {
	// Meters the eye falls at each foot down at a walk. A sprint swings it up to one and a half times as far.
	float bob_amount = 0.0f;
	// Footsteps a second at walk speed. The rate follows the ground speed.
	float step_rate = 2.0f;
	// Meters the eye drops after a landing at full fall speed.
	float landing_dip = 0.0f;
	// Radians of roll at a full sideways walk.
	float tilt_angle = 0.0f;
	// Radians of roll and meters of sideways shift at a full lean.
	float lean_angle = 0.0f;
	float lean_distance = 0.0f;
	// Degrees added to the field of view at a sprint.
	float sprint_fov = 0.0f;
};

// Each effect is kept as a share, so a change to a setting takes hold at once.
struct EyeState {
	// Footsteps since the last foot down, from zero up to one. The foot comes down at zero.
	float bob_phase = 0.0f;
	// From zero to one at a walk, and up to one and a half at a sprint.
	float bob_level = 0.0f;
	// True for the one step in which a foot came down.
	bool stepped = false;
	float dip = 0.0f;
	float dip_goal = 0.0f;
	// Sideways walk, from minus one (left) to one (right).
	float tilt = 0.0f;
	// From minus one (left) to one (right).
	float lean = 0.0f;
	float sprint = 0.0f;
};

// What the body and the player did this tick.
struct EyeFrame {
	// Ground speed over walk speed. A sprint is above one.
	float speed_ratio = 0.0f;
	// Speed to the right of the view over walk speed. Negative goes left.
	float side_ratio = 0.0f;
	// The lean the player holds, from minus one (left) to one (right).
	float lean = 0.0f;
	bool sprinting = false;
	bool grounded = true;
	float delta = 0.0f;
};

// The move to add to the eye. A positive roll tips the head to the left, like a turn about the view axis.
struct EyePose {
	Vector3 offset;
	float roll = 0.0f;
	float fov = 0.0f;
};

// Pure, so a test runs it with no scene and a tick allocates nothing.
namespace EyeMotion {

// Speeds are per second. Each is how fast the effect closes on its goal.
constexpr float BOB_EASE = 10.0f;
constexpr float TILT_EASE = 8.0f;
constexpr float LEAN_EASE = 10.0f;
constexpr float SPRINT_EASE = 6.0f;
constexpr float DIP_ATTACK = 40.0f;
constexpr float DIP_RECOVERY = 5.0f;
// A drop slower than this is a step down, not a landing.
constexpr float MIN_FALL_SPEED = 2.0f;
constexpr float FULL_FALL_SPEED = 10.0f;
constexpr float MAX_BOB_LEVEL = 1.5f;
// Below this a body is standing, so no footstep is counted.
constexpr float MIN_STEP_SPEED = 0.05f;

[[nodiscard]] inline EyeState step(const EyeSettings &p_settings, EyeState p_state, const EyeFrame &p_frame) {
	const bool walking = p_frame.grounded && p_frame.speed_ratio > MIN_STEP_SPEED;
	const float phase = p_state.bob_phase + (walking ? p_frame.speed_ratio * p_settings.step_rate * p_frame.delta : 0.0f);
	p_state.stepped = phase >= 1.0f;
	p_state.bob_phase = phase - Math::floor(phase);

	const float bob_goal = p_frame.grounded ? CLAMP(p_frame.speed_ratio, 0.0f, MAX_BOB_LEVEL) : 0.0f;
	p_state.bob_level = Math::lerp(p_state.bob_level, bob_goal, smooth_factor(BOB_EASE, p_frame.delta));
	p_state.tilt = Math::lerp(p_state.tilt, CLAMP(p_frame.side_ratio, -1.0f, 1.0f), smooth_factor(TILT_EASE, p_frame.delta));
	p_state.lean = Math::lerp(p_state.lean, CLAMP(p_frame.lean, -1.0f, 1.0f), smooth_factor(LEAN_EASE, p_frame.delta));
	p_state.sprint = Math::lerp(p_state.sprint, p_frame.sprinting ? 1.0f : 0.0f, smooth_factor(SPRINT_EASE, p_frame.delta));

	p_state.dip_goal = Math::lerp(p_state.dip_goal, 0.0f, smooth_factor(DIP_RECOVERY, p_frame.delta));
	p_state.dip = Math::lerp(p_state.dip, p_state.dip_goal, smooth_factor(DIP_ATTACK, p_frame.delta));
	return p_state;
}

// The caller says when the body met the ground and how fast it was falling.
[[nodiscard]] inline EyeState land(EyeState p_state, float p_fall_speed) {
	p_state.dip_goal = MAX(p_state.dip_goal, CLAMP(Math::inverse_lerp(MIN_FALL_SPEED, FULL_FALL_SPEED, p_fall_speed), 0.0f, 1.0f));
	return p_state;
}

[[nodiscard]] inline EyePose pose(const EyeSettings &p_settings, const EyeState &p_state) {
	// The bob is zero at the highest point, so a body at rest keeps the rest height.
	const float bob = -p_settings.bob_amount * p_state.bob_level * 0.5f * (1.0f + Math::cos(float(Math::TAU) * p_state.bob_phase));
	EyePose result;
	result.offset = Vector3(p_settings.lean_distance * p_state.lean, bob - p_settings.landing_dip * p_state.dip, 0.0f);
	result.roll = -p_settings.tilt_angle * p_state.tilt - p_settings.lean_angle * p_state.lean;
	result.fov = p_settings.sprint_fov * p_state.sprint;
	return result;
}

} // namespace EyeMotion
