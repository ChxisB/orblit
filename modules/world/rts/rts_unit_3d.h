/**************************************************************************/
/*  rts_unit_3d.h                                                         */

#pragma once

#include "rts_command.h"
#include "rts_construction.h"
#include "rts_gather.h"
#include "rts_production_queue.h"
#include "rts_unit_definition.h"
#include "rts_weapon.h"

#include "scene/spatial/entity_spatial.h"

class NavigationAgent3D;
class RtsMatch;
class RtsResourceNode3D;

// One unit or structure of a match. The definition gives its numbers and the team says whose it is. It joins its
// match when it enters the stage and leaves when it dies.
// Each physics step it works on the first order in its line. With no order it shoots whatever comes into range and
// never moves, and a structure behaves the same way. Hits land the moment the weapon fires.
// A structure that a builder is raising does nothing until it is finished. It cannot make units, shoot or take a drop off.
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
	RtsProductionQueue production;
	Vector3 rally_point;
	bool has_rally = false;
	bool selected = false;
	// What a worker holds. A load of one resource is dropped when the worker starts on another.
	RtsAmount carrying;
	// How much of the structure stands, from 0 to 1. A unit and a finished structure are at 1.
	float construction = 1.0f;

	void _die();
	[[nodiscard]] RtsEconomy *_get_economy() const;
	[[nodiscard]] NavigationAgent3D *_get_agent() const;
	[[nodiscard]] RtsUnit3D *_get_target(const RtsCommand &in_order_arg) const;
	[[nodiscard]] bool _is_enemy(const RtsUnit3D *in_other) const;
	[[nodiscard]] RtsUnit3D *_find_target() const;
	[[nodiscard]] float _get_reach(const RtsUnit3D *in_target) const;
	[[nodiscard]] bool _is_at(const Vector3 &in_point) const;
	[[nodiscard]] bool _can_engage(const RtsUnit3D *in_target) const;
	[[nodiscard]] bool _can_do(RtsCommandKind in_kind) const;
	void _face(const Vector3 &in_point);
	void _walk_to(const Vector3 &in_point, float in_stop_distance, float in_delta_arg);
	void _shoot(RtsUnit3D *in_target);
	void _shoot_nearest();
	void _engage(RtsUnit3D *in_target, float in_delta_arg);
	void _run_move(const RtsCommand &in_order_arg, float in_delta_arg);
	void _run_attack_move(const RtsCommand &in_order_arg, float in_delta_arg);
	void _run_attack(const RtsCommand &in_order_arg, float in_delta_arg);
	void _run_patrol(const RtsCommand &in_order_arg, float in_delta_arg);
	[[nodiscard]] bool _is_beside(const Vector3 &in_point, float in_clearance) const;
	[[nodiscard]] RtsGather::View _get_gather_view(const RtsResourceNode3D *in_node_arg, const RtsUnit3D *in_drop_off) const;
	void _walk_beside(const Vector3 &in_point, float in_clearance, float in_delta_arg);
	void _harvest(RtsResourceNode3D *in_node_arg, float in_delta_arg);
	void _deposit();
	void _run_gather(const RtsCommand &in_order_arg, float in_delta_arg);
	[[nodiscard]] RtsConstruction::View _get_build_view(const RtsUnit3D *in_site) const;
	void _run_build(const RtsCommand &in_order_arg, float in_delta_arg);
	void _step_production(float in_delta_arg);
	void _spawn_product(int in_index);
	[[nodiscard]] Vector3 _get_exit_point(float in_radius) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// The match this unit joined, or null when it has none.
	[[nodiscard]] RtsMatch *get_match() const;
	// The radius of the definition, or half a meter for a unit with none.
	[[nodiscard]] float get_radius() const;
	[[nodiscard]] float get_max_health() const;
	// Half the width of the footprint for a structure, else the radius. Picking a unit by a point on the ground and the reach of a weapon use it.
	[[nodiscard]] float get_extent() const;
	// False for a structure and for a unit with no definition.
	[[nodiscard]] bool can_move() const;
	// How far the unit sees, or zero for a unit with no definition.
	[[nodiscard]] float get_sight_range() const;
	float get_health() const { return health; }
	bool is_alive() const { return alive; }
	// The controller sets it. A game can show a ring or a tint when selection_changed says so.
	void set_selected(bool in_selected);
	bool is_selected() const { return selected; }
	// Does nothing to a dead unit or for an amount that is not above zero. At zero health the unit dies.
	void take_damage(float in_amount);

	// Gives an order. A plain order replaces the line and a queued one joins the back. A unit that cannot do the
	// order, such as a structure told to move, ignores it.
	void issue(const RtsCommand &in_command, bool in_queued);
	void move_to(const Vector3 &in_point, bool in_queued = false);
	// Walks to the point and fights what it sees on the way.
	void attack_move_to(const Vector3 &in_point, bool in_queued = false);
	// Ignored for a target that is dead or that is not an enemy.
	void attack(RtsUnit3D *in_target, bool in_queued = false);
	// Walks to the point and back again until given another order.
	void patrol_to(const Vector3 &in_point, bool in_queued = false);
	// Stands and shoots what comes into range until given another order.
	void hold_position();
	// Walks to the node, fills up, carries the load to the nearest drop off and goes back until the node runs dry.
	// Ignored by a unit that cannot gather and for a node that is empty.
	void gather(RtsResourceNode3D *in_node_arg, bool in_queued = false);
	// Walks to a structure of the team and builds it if it is unfinished, or repairs it if it is hurt. The order ends when
	// there is nothing left to do. Ignored by a unit that cannot build and for a structure that needs no work.
	void work_on(RtsUnit3D *in_site, bool in_queued = false);
	void stop() { orders.clear(); }
	[[nodiscard]] int get_order_count() const { return orders.size(); }
	[[nodiscard]] StringName get_carried_resource() const { return carrying.resource; }
	[[nodiscard]] float get_carried_amount() const { return carrying.amount; }
	// True when the first order is to work on the structure.
	[[nodiscard]] bool is_working_on(const RtsUnit3D *in_site) const;
	// Works on the first order for one physics step, and on the first item being made. The step notification calls it.
	void step_orders(float in_delta_arg);

	// True for a unit and for a structure whose construction is done.
	[[nodiscard]] bool is_complete() const { return construction >= 1.0f; }
	[[nodiscard]] float get_construction_progress() const { return construction; }
	// True for a living structure that is unfinished or hurt.
	[[nodiscard]] bool needs_work() const;
	// The match calls this as it places a structure. A definition with no construction time leaves it finished.
	void begin_construction();
	// Adds seconds of building. The structure finishes with the last of them.
	void add_work(float in_seconds);
	// Gives back health, never above the maximum.
	void repair(float in_amount);

	// What this structure can make is the products of its definition, in order, and an index points into that list.
	[[nodiscard]] int get_product_count() const;
	[[nodiscard]] Ref<RtsUnitDefinition> get_product(int in_index) const;
	// True when the product exists, is not a structure, the team has what it needs and the queue has room.
	[[nodiscard]] bool can_queue(int in_index) const;
	// Does nothing unless can_queue says yes. The team pays a little each step while the unit is made.
	void queue_unit(int in_index);
	// Gives back what the item has cost so far. An index that is not in the queue is ignored.
	void cancel_queued(int in_index);
	[[nodiscard]] int get_queue_size() const { return production.size(); }
	// How far along the first item is, from 0 to 1.
	[[nodiscard]] float get_production_progress() const { return production.get_progress(); }
	// True when the last step could not pay and so made no progress.
	[[nodiscard]] bool is_production_stalled() const { return production.is_stalled(); }
	// New units walk to the rally point as they come out.
	void set_rally_point(const Vector3 &in_point);
	void clear_rally_point() { has_rally = false; }
	[[nodiscard]] bool has_rally_point() const { return has_rally; }
	[[nodiscard]] Vector3 get_rally_point() const { return rally_point; }

	// A unit in a match moves to the roster of the new team at once.
	void set_team(int in_team);
	int get_team() const { return team; }
	void set_definition(const Ref<RtsUnitDefinition> &in_definition);
	Ref<RtsUnitDefinition> get_definition() const { return definition; }
};
