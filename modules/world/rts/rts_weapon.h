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

	static float _clean(float in_value) { return Math::is_finite(in_value) ? MAX(in_value, 0.0f) : 0.0f; }

public:
	RtsWeapon() = default;
	RtsWeapon(float in_range_arg, float in_damage, float in_cooldown) :
			range(_clean(in_range_arg)),
			damage(_clean(in_damage)),
			cooldown(_clean(in_cooldown)) {}

	// A weapon with no range or no damage never fires.
	[[nodiscard]] bool is_armed() const { return range > 0.0f && damage > 0.0f; }
	[[nodiscard]] bool is_ready() const { return is_armed() && remaining <= 0.0f; }
	[[nodiscard]] bool can_reach(float in_reach_arg) const { return is_armed() && in_reach_arg <= range; }
	[[nodiscard]] float get_range() const { return range; }
	[[nodiscard]] float get_damage() const { return damage; }

	// Starts the cooldown. Does nothing while the weapon is not ready.
	void fire() {
		if (is_ready()) {
			remaining = cooldown;
		}
	}
	void tick(float in_delta_arg) {
		if (Math::is_finite(in_delta_arg) && in_delta_arg > 0.0f) {
			remaining = MAX(remaining - in_delta_arg, 0.0f);
		}
	}
};
