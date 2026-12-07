/**************************************************************************/
/*  rts_weapon.h                                                          */

#pragma once

#include "core/math/math_funcs.h"

// What a unit shoots with. Pure, so a test runs it with no scene. Reach is the distance to the edge of the target.
// The numbers are fixed when it is made, and a value that is not a number or is below zero becomes zero.
class RtsWeapon final {
	float range = 0.0f;
	float damage = 0.0f;
	float cooldown = 0.0f;
	float remaining = 0.0f;

	static float _clean(float p_value) { return Math::is_finite(p_value) ? MAX(p_value, 0.0f) : 0.0f; }

public:
	RtsWeapon() = default;
	RtsWeapon(float p_range, float p_damage, float p_cooldown) :
			range(_clean(p_range)),
			damage(_clean(p_damage)),
			cooldown(_clean(p_cooldown)) {}

	// A weapon with no range or no damage never fires.
	[[nodiscard]] bool is_armed() const { return range > 0.0f && damage > 0.0f; }
	[[nodiscard]] bool is_ready() const { return is_armed() && remaining <= 0.0f; }
	[[nodiscard]] bool can_reach(float p_reach) const { return is_armed() && p_reach <= range; }
	[[nodiscard]] float get_range() const { return range; }
	[[nodiscard]] float get_damage() const { return damage; }

	// Starts the cooldown. Does nothing while the weapon is not ready.
	void fire() {
		if (is_ready()) {
			remaining = cooldown;
		}
	}
	void tick(float p_delta) {
		if (Math::is_finite(p_delta) && p_delta > 0.0f) {
			remaining = MAX(remaining - p_delta, 0.0f);
		}
	}
};
