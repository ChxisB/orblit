/**************************************************************************/
/*  crouch_math.h                                                         */

#pragma once

#include "control_input.h"

#include "core/math/math_funcs.h"

struct CrouchSettings {
	// Share of the standing height the body keeps while fully crouched.
	float height_scale = 0.6f;
	// Seconds to go from standing to fully crouched, or back. Zero means at once.
	float transition_time = 0.2f;
	// A press flips the crouch and a second press ends it. Off means the crouch lasts while the button is held.
	bool toggle = false;
};

// Pure, so a test runs it with no scene and a tick allocates nothing.
namespace CrouchMath {

[[nodiscard]] inline bool wants_crouch(const CrouchSettings &in_settings, bool in_was_crouching, const ControlInput &in_input) {
	if (!in_settings.toggle) {
		return in_input.is_held(ControlInput::BUTTON_CROUCH);
	}
	return in_input.was_pressed(ControlInput::BUTTON_CROUCH) ? !in_was_crouching : in_was_crouching;
}

// The crouch as a share from zero (standing) to one (fully down), moved toward its goal at a fixed rate.
[[nodiscard]] inline float advance(const CrouchSettings &in_settings, float in_amount, bool in_goes_down, float in_step_time) {
	const float goal = in_goes_down ? 1.0f : 0.0f;
	if (in_settings.transition_time <= 0.0f) {
		return goal;
	}
	return Math::move_toward(in_amount, goal, in_step_time / in_settings.transition_time);
}

[[nodiscard]] inline float height_at(const CrouchSettings &in_settings, float in_standing_height, float in_amount) {
	return Math::lerp(in_standing_height, in_standing_height * in_settings.height_scale, in_amount);
}

} // namespace CrouchMath
