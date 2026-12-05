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

[[nodiscard]] inline bool wants_crouch(const CrouchSettings &p_settings, bool p_was_crouching, const ControlInput &p_input) {
	if (!p_settings.toggle) {
		return p_input.is_held(ControlInput::BUTTON_CROUCH);
	}
	return p_input.was_pressed(ControlInput::BUTTON_CROUCH) ? !p_was_crouching : p_was_crouching;
}

// The crouch as a share from zero (standing) to one (fully down), moved toward its goal at a fixed rate.
[[nodiscard]] inline float advance(const CrouchSettings &p_settings, float p_amount, bool p_goes_down, float p_step_time) {
	const float goal = p_goes_down ? 1.0f : 0.0f;
	if (p_settings.transition_time <= 0.0f) {
		return goal;
	}
	return Math::move_toward(p_amount, goal, p_step_time / p_settings.transition_time);
}

[[nodiscard]] inline float height_at(const CrouchSettings &p_settings, float p_standing_height, float p_amount) {
	return Math::lerp(p_standing_height, p_standing_height * p_settings.height_scale, p_amount);
}

} // namespace CrouchMath
