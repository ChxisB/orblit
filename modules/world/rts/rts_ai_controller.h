/**************************************************************************/
/*  rts_ai_controller.h                                                   */

#pragma once

#include "rts_unit_definition.h"

#include "core/containers/local_vector.h"
#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"

class RtsMatch;
class RtsUnit3D;

// An opponent that plays one team of a match. Every think it sends idle workers to the nearest resource, raises the
// next structure of its build order beside its base, makes workers up to a target and soldiers after that, and sends
// the idle soldiers to attack once there are enough of them.
// It gives orders the way a player does and never reads the units of another team, so it does not see through the fog.
// It does not know where the enemy is, so waves attack-move to the attack point that the game sets.
// shortcut: it builds one structure at a time and does not save for one, so a poor economy may starve the build order.
// shortcut: it does not repair, retreat, scout or choose a target, add each as a rule when a game needs it.
class RtsAiController final : public Entity {
	ORBLIT_CLASS(RtsAiController, Entity);

	// Far enough that the nearest resource node is always within reach.
	static constexpr float UNBOUNDED_RANGE = 1.0e6f;
	// Eight spots to a ring, so this tries twelve rings.
	static constexpr int SITE_TRIES = 96;

	struct Roster {
		LocalVector<RtsUnit3D *> structures;
		LocalVector<RtsUnit3D *> workers;
		LocalVector<RtsUnit3D *> soldiers;
	};

	int team = 1;
	TypedArray<RtsUnitDefinition> build_order;
	int worker_target = 5;
	int wave_size = 6;
	Vector3 attack_point;
	float think_interval = 1.0f;
	float elapsed = 0.0f;

	[[nodiscard]] Roster _read_roster(const RtsMatch *in_match) const;
	[[nodiscard]] RtsUnit3D *_find_builder(const Roster &in_roster) const;
	[[nodiscard]] bool _is_staffed(const Roster &in_roster, const RtsUnit3D *in_site) const;
	[[nodiscard]] RtsUnit3D *_get_anchor(const Roster &in_roster) const;
	[[nodiscard]] Ref<RtsUnitDefinition> _get_next_structure(const RtsMatch *in_match) const;
	[[nodiscard]] int _find_product(const RtsMatch *in_match, const RtsUnit3D *in_structure, bool (*in_wants)(const RtsUnitDefinition &)) const;
	void _assign_builders(const Roster &in_roster);
	void _start_next_structure(RtsMatch *in_match, const Roster &in_roster);
	void _queue_units(RtsMatch *in_match, const Roster &in_roster);
	void _send_workers(const Roster &in_roster);
	void _send_wave(const Roster &in_roster);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Plays one round now. The step notification calls it every think interval.
	void think();

	void set_team(int in_team) { team = MAX(in_team, 0); }
	int get_team() const { return team; }
	void set_build_order(const TypedArray<RtsUnitDefinition> &in_order_arg) { build_order = in_order_arg; }
	TypedArray<RtsUnitDefinition> get_build_order() const { return build_order; }
	void set_worker_target(int in_target) { worker_target = MAX(in_target, 0); }
	int get_worker_target() const { return worker_target; }
	void set_wave_size(int in_size_arg) { wave_size = MAX(in_size_arg, 1); }
	int get_wave_size() const { return wave_size; }
	void set_attack_point(const Vector3 &in_point) { attack_point = in_point; }
	Vector3 get_attack_point() const { return attack_point; }
	void set_think_interval(float in_interval) { think_interval = Math::is_finite(in_interval) ? MAX(in_interval, 0.1f) : 1.0f; }
	float get_think_interval() const { return think_interval; }
};
