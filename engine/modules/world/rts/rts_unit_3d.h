/**************************************************************************/
/*  rts_unit_3d.h                                                         */

#pragma once

#include "rts_command.h"
#include "rts_unit_definition.h"
#include "rts_weapon.h"

#include "scene/spatial/entity_spatial.h"

class NavigationAgent3D;
class RtsMatch;

// One unit or structure of a match. The definition gives its numbers and the team says whose it is. It joins its
// match when it enters the stage and leaves when it dies.
// Each physics step it works on the first order in its line. With no order it shoots whatever comes into range and
// never moves, and a structure behaves the same way. Hits land the moment the weapon fires.
// shortcut: a unit keeps its height and does not steer around other units, add a sampler and avoidance when maps need them.
class RtsUnit3D final : public Entity3D {
	ORBLIT_CLASS(RtsUnit3D, Entity3D);

	int team = 0;
	Ref<RtsUnitDefinition> definition;
	float health = 100.0f;
	bool alive = true;
	ObjectID match_id;
	RtsCommandQueue orders;
	RtsWeapon weapon;
	// Where a patrol turns back to. A queued patrol walks back to where the unit stood when the order was given.
	Vector3 patrol_home;

	void _die();
	[[nodiscard]] bool _can_move() const;
	[[nodiscard]] NavigationAgent3D *_get_agent() const;
	[[nodiscard]] RtsUnit3D *_get_target(const RtsCommand &p_order) const;
	[[nodiscard]] RtsUnit3D *_find_target() const;
	[[nodiscard]] float _get_reach(const RtsUnit3D *p_target) const;
	[[nodiscard]] bool _is_at(const Vector3 &p_point) const;
	[[nodiscard]] bool _can_engage(const RtsUnit3D *p_target) const;
	void _face(const Vector3 &p_point);
	void _walk_to(const Vector3 &p_point, float p_stop_distance, float p_delta);
	void _shoot(RtsUnit3D *p_target);
	void _shoot_nearest();
	void _engage(RtsUnit3D *p_target, float p_delta);
	void _run_move(const RtsCommand &p_order, float p_delta);
	void _run_attack_move(const RtsCommand &p_order, float p_delta);
	void _run_attack(const RtsCommand &p_order, float p_delta);
	void _run_patrol(const RtsCommand &p_order, float p_delta);

protected:
	void _notification(int p_what);
	static void register_members();

public:
	// The match this unit joined, or null when it has none.
	[[nodiscard]] RtsMatch *get_match() const;
	// The radius of the definition, or half a meter for a unit with none.
	[[nodiscard]] float get_radius() const;
	[[nodiscard]] float get_max_health() const;
	// How far the unit sees, or zero for a unit with no definition.
	[[nodiscard]] float get_sight_range() const;
	float get_health() const { return health; }
	bool is_alive() const { return alive; }
	// Does nothing to a dead unit or for an amount that is not above zero. At zero health the unit dies.
	void take_damage(float p_amount);

	// Gives an order. A plain order replaces the line and a queued one joins the back. A unit that cannot do the
	// order, such as a structure told to move, ignores it.
	void issue(const RtsCommand &p_command, bool p_queued);
	void move_to(const Vector3 &p_point, bool p_queued = false);
	// Walks to the point and fights what it sees on the way.
	void attack_move_to(const Vector3 &p_point, bool p_queued = false);
	// Ignored for a target that is dead or on the same team.
	void attack(RtsUnit3D *p_target, bool p_queued = false);
	// Walks to the point and back again until given another order.
	void patrol_to(const Vector3 &p_point, bool p_queued = false);
	// Stands and shoots what comes into range until given another order.
	void hold_position();
	void stop() { orders.clear(); }
	[[nodiscard]] int get_order_count() const { return orders.size(); }
	// Works on the first order for one physics step. The step notification calls it.
	void step_orders(float p_delta);

	void set_team(int p_team) { team = MAX(p_team, 0); }
	int get_team() const { return team; }
	void set_definition(const Ref<RtsUnitDefinition> &p_definition);
	Ref<RtsUnitDefinition> get_definition() const { return definition; }
};
