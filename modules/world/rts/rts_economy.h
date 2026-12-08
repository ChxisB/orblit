/**************************************************************************/
/*  rts_economy.h                                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/span.h"
#include "core/math/math_funcs.h"
#include "core/string/string_name.h"

struct RtsAmount {
	StringName resource;
	float amount = 0.0f;
};

using RtsCost = LocalVector<RtsAmount>;

// What one team holds of each resource, keyed by name. An unknown resource is zero. A cap stops income from filling past
// a limit, such as a store that is full.
class RtsEconomy final {
	HashMap<StringName, float> stock;
	HashMap<StringName, float> caps;

	static bool is_positive(float p_amount) { return Math::is_finite(p_amount) && p_amount > 0.0f; }

public:
	// A cap below zero or not a number removes the cap. A stock above a new cap drops to it.
	void set_cap(const StringName &p_resource, float p_cap) {
		if (!Math::is_finite(p_cap) || p_cap < 0.0f) {
			caps.erase(p_resource);
			return;
		}
		caps[p_resource] = p_cap;
		if (get_amount(p_resource) > p_cap) {
			stock[p_resource] = p_cap;
		}
	}

	// Income and refunds come in here. An amount that is not above zero is ignored.
	void deposit(const StringName &p_resource, float p_amount) {
		if (!is_positive(p_amount)) {
			return;
		}
		const float total = get_amount(p_resource) + p_amount;
		const float *cap = caps.getptr(p_resource);
		stock[p_resource] = cap ? MIN(total, *cap) : total;
	}

	// The stock never goes below zero.
	void withdraw(const StringName &p_resource, float p_amount) {
		if (is_positive(p_amount)) {
			stock[p_resource] = MAX(get_amount(p_resource) - p_amount, 0.0f);
		}
	}

	float get_amount(const StringName &p_resource) const {
		const float *amount = stock.getptr(p_resource);
		return amount ? *amount : 0.0f;
	}

	bool can_afford(Span<RtsAmount> p_cost) const {
		for (const RtsAmount &entry : p_cost) {
			if (get_amount(entry.resource) < entry.amount) {
				return false;
			}
		}
		return true;
	}

	// All of the cost or none of it. A cost the team cannot meet changes nothing.
	void spend(Span<RtsAmount> p_cost) {
		if (!can_afford(p_cost)) {
			return;
		}
		for (const RtsAmount &entry : p_cost) {
			withdraw(entry.resource, entry.amount);
		}
	}
};
