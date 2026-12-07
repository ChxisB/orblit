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

	static bool is_positive(float in_amount) { return Math::is_finite(in_amount) && in_amount > 0.0f; }

public:
	// A cap below zero or not a number removes the cap. A stock above a new cap drops to it.
	void set_cap(const StringName &in_resource, float in_cap) {
		if (!Math::is_finite(in_cap) || in_cap < 0.0f) {
			caps.erase(in_resource);
			return;
		}
		caps[in_resource] = in_cap;
		if (get_amount(in_resource) > in_cap) {
			stock[in_resource] = in_cap;
		}
	}

	// Income and refunds come in here. An amount that is not above zero is ignored.
	void deposit(const StringName &in_resource, float in_amount) {
		if (!is_positive(in_amount)) {
			return;
		}
		const float total = get_amount(in_resource) + in_amount;
		const float *cap = caps.getptr(in_resource);
		stock[in_resource] = cap ? MIN(total, *cap) : total;
	}

	// The stock never goes below zero.
	void withdraw(const StringName &in_resource, float in_amount) {
		if (is_positive(in_amount)) {
			stock[in_resource] = MAX(get_amount(in_resource) - in_amount, 0.0f);
		}
	}

	float get_amount(const StringName &in_resource) const {
		const float *amount = stock.getptr(in_resource);
		return amount ? *amount : 0.0f;
	}

	bool can_afford(Span<RtsAmount> in_cost) const {
		for (const RtsAmount &entry : in_cost) {
			if (get_amount(entry.resource) < entry.amount) {
				return false;
			}
		}
		return true;
	}

	// All of the cost or none of it. A cost the team cannot meet changes nothing.
	void spend(Span<RtsAmount> in_cost) {
		if (!can_afford(in_cost)) {
			return;
		}
		for (const RtsAmount &entry : in_cost) {
			withdraw(entry.resource, entry.amount);
		}
	}
};
