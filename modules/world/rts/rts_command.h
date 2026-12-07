/**************************************************************************/
/*  rts_command.h                                                         */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector3.h"
#include "core/object/object_id.h"

enum class RtsCommandKind : uint8_t {
	MOVE,
	ATTACK_MOVE,
	ATTACK,
	HOLD,
	PATROL,
	BUILD,
	GATHER,
};

// One order for a unit. Its values are fixed when it is made. A point that is not a number is the
// origin, so a unit never walks toward NaN.
class RtsCommand {
	RtsCommandKind kind = RtsCommandKind::MOVE;
	Vector3 point;
	// The unit, the resource node or the structure the order is about. Empty for a plain move.
	ObjectID target;
	// For a build order, the index of the structure in the builder's list of what it can build.
	int amount = 0;

public:
	RtsCommand() = default;
	RtsCommand(RtsCommandKind p_kind, const Vector3 &p_point, ObjectID p_target = ObjectID(), int p_amount = 0) :
			kind(p_kind),
			point(p_point.is_finite() ? p_point : Vector3()),
			target(p_target),
			amount(MAX(p_amount, 0)) {}

	RtsCommandKind get_kind() const { return kind; }
	const Vector3 &get_point() const { return point; }
	ObjectID get_target() const { return target; }
	int get_amount() const { return amount; }
};

// The orders a unit has not done yet, oldest first. A plain order replaces the line and a queued
// order joins the back of it.
class RtsCommandQueue {
public:
	static constexpr int MAX_COMMANDS = 32;

private:
	LocalVector<RtsCommand> commands;

public:
	// A queued order is dropped when the line is full. A plain order always lands.
	void issue(const RtsCommand &p_command, bool p_queued) {
		if (!p_queued) {
			commands.clear();
		}
		if (commands.size() < MAX_COMMANDS) {
			commands.push_back(p_command);
		}
	}

	// Null when there is nothing to do.
	const RtsCommand *get_front() const { return commands.is_empty() ? nullptr : &commands[0]; }
	void drop_front() {
		if (!commands.is_empty()) {
			commands.remove_at(0);
		}
	}
	void clear() { commands.clear(); }
	bool is_empty() const { return commands.is_empty(); }
	bool is_full() const { return commands.size() >= MAX_COMMANDS; }
	int size() const { return commands.size(); }
};
