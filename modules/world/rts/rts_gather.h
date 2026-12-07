/**************************************************************************/
/*  rts_gather.h                                                          */

#pragma once

#include "core/math/math_funcs.h"

// The rules of a worker's round trip, with no scene. A worker fills up at a node, walks to a drop off, empties and goes
// back. It reads its surroundings into a view, and the answer says what to do this step.
namespace RtsGather {

enum class Action : uint8_t {
	GO_TO_NODE,
	HARVEST,
	GO_TO_DROP_OFF,
	DEPOSIT,
	// The node is gone and nothing is left to carry.
	FINISH,
	// There is a load to bring back and nowhere to bring it.
	BLOCKED,
};

struct View {
	float carried = 0.0f;
	float capacity = 0.0f;
	bool node_has_stock = false;
	bool node_in_reach = false;
	bool has_drop_off = false;
	bool drop_off_in_reach = false;
};

// A full worker heads home. So does one whose node ran dry with a load in hand.
[[nodiscard]] inline Action decide(const View &in_view) {
	const bool is_full = in_view.carried >= in_view.capacity;
	const bool is_stranded = !in_view.node_has_stock && in_view.carried > 0.0f;
	if (is_full || is_stranded) {
		if (!in_view.has_drop_off) {
			return Action::BLOCKED;
		}
		return in_view.drop_off_in_reach ? Action::DEPOSIT : Action::GO_TO_DROP_OFF;
	}
	if (!in_view.node_has_stock) {
		return Action::FINISH;
	}
	return in_view.node_in_reach ? Action::HARVEST : Action::GO_TO_NODE;
}

// What one step takes: the rate for the step, held to the room left in the hands and the stock left in the node. A
// value that is not a number takes nothing.
[[nodiscard]] inline float get_harvest_amount(float in_rate, float in_delta_arg, float in_room, float in_stock) {
	const float wanted = in_rate * in_delta_arg;
	if (!Math::is_finite(wanted) || !Math::is_finite(in_room) || !Math::is_finite(in_stock)) {
		return 0.0f;
	}
	return MAX(MIN(wanted, MIN(in_room, in_stock)), 0.0f);
}

} // namespace RtsGather
