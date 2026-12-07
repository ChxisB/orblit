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
[[nodiscard]] inline StaminaState step(const StaminaSettings &p_settings, StaminaState p_state, bool p_sprinting, float p_delta) {
	p_state.became_exhausted = false;
	p_state.recovered = false;
	if (p_settings.sprint_seconds <= 0.0f) {
		p_state.amount = 1.0f;
		p_state.recovered = p_state.exhausted;
		p_state.exhausted = false;
		return p_state;
	}

	if (p_sprinting && !p_state.exhausted) {
		p_state.amount = MAX(p_state.amount - p_delta / p_settings.sprint_seconds, 0.0f);
		p_state.delay_left = REFILL_DELAY;
		p_state.became_exhausted = p_state.amount <= 0.0f;
		p_state.exhausted = p_state.became_exhausted;
	} else {
		p_state.delay_left = MAX(p_state.delay_left - p_delta, 0.0f);
		if (p_state.delay_left <= 0.0f) {
			const float gain = p_settings.refill_seconds > 0.0f ? p_delta / p_settings.refill_seconds : 1.0f;
			p_state.amount = MIN(p_state.amount + gain, 1.0f);
		}
	}

	if (p_state.exhausted && p_state.amount >= RECOVERY_LEVEL) {
		p_state.exhausted = false;
		p_state.recovered = true;
	}
	return p_state;
}
ORBLIT_MSVC_WARNING_POP

} // namespace StaminaPool
