/**************************************************************************/
/*  noise_model.h                                                         */

#pragma once

#include "core/math/math_funcs.h"

// How far a guard can hear the body. A pure function of how the body moves, with no physics query, so a game
// compares it to the distance to a listener.
namespace NoiseModel {

// Footfalls get loud faster than speed alone says, so a sprint carries further and a crouch carries less.
constexpr float SPRINT_SCALE = 1.5f;
constexpr float CROUCH_SCALE = 0.5f;

// The walk radius is the distance at a walk. It scales with the speed over walk speed, so a still body is silent.
[[nodiscard]] inline float radius(float in_walk_radius, float in_speed_ratio, bool in_sprinting, bool in_crouching) {
	const float scale = (in_sprinting ? SPRINT_SCALE : 1.0f) * (in_crouching ? CROUCH_SCALE : 1.0f);
	return MAX(in_walk_radius, 0.0f) * MAX(in_speed_ratio, 0.0f) * scale;
}

} // namespace NoiseModel
