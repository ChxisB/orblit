/**************************************************************************/
/*  stamina_pool.h                                                        */

#pragma once

#include "core/math/math_funcs.h"

struct StaminaSettings {
	// Seconds of sprint a full pool lasts. Zero means no limit.
	float sprint_seconds = 0.0f;
	// Seconds to fill an empty pool.
	float refill_seconds = 4.0f;
};

struct StaminaState {
	// From zero (empty) to one (full).
	float amount = 1.0f;
	float delay_left = 0.0f;
	// True from the moment the pool empties until it passes the recovery level.
	bool exhausted = false;
	// True for the one step in which the pool emptied.
	bool became_exhausted = false;
	// True for the one step in which sprint came back.
	bool recovered = false;
};

// Pure, so a test runs it with no scene and a tick allocates nothing.
namespace StaminaPool {

// Seconds after the last sprint before the refill starts.
constexpr float REFILL_DELAY = 1.0f;
// The share a spent pool must hold before sprint comes back, so the player cannot sprint in short bursts at zero.
constexpr float RECOVERY_LEVEL = 0.25f;

// Sprinting is true only while the body is sprinting, not while the button is held at rest.
// MSVC reports a divide by 0 here after inlining settings it cannot see are positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline StaminaState step(const StaminaSettings &in_settings, StaminaState in_state_arg, bool in_sprinting, float in_delta_arg) {
	in_state_arg.became_exhausted = false;
	in_state_arg.recovered = false;
	if (in_settings.sprint_seconds <= 0.0f) {
		in_state_arg.amount = 1.0f;
		in_state_arg.recovered = in_state_arg.exhausted;
		in_state_arg.exhausted = false;
		return in_state_arg;
	}

	if (in_sprinting && !in_state_arg.exhausted) {
		in_state_arg.amount = MAX(in_state_arg.amount - in_delta_arg / in_settings.sprint_seconds, 0.0f);
		in_state_arg.delay_left = REFILL_DELAY;
		in_state_arg.became_exhausted = in_state_arg.amount <= 0.0f;
		in_state_arg.exhausted = in_state_arg.became_exhausted;
	} else {
		in_state_arg.delay_left = MAX(in_state_arg.delay_left - in_delta_arg, 0.0f);
		if (in_state_arg.delay_left <= 0.0f) {
			const float gain = in_settings.refill_seconds > 0.0f ? in_delta_arg / in_settings.refill_seconds : 1.0f;
			in_state_arg.amount = MIN(in_state_arg.amount + gain, 1.0f);
		}
	}

	if (in_state_arg.exhausted && in_state_arg.amount >= RECOVERY_LEVEL) {
		in_state_arg.exhausted = false;
		in_state_arg.recovered = true;
	}
	return in_state_arg;
}
ORBLIT_MSVC_WARNING_POP

} // namespace StaminaPool
