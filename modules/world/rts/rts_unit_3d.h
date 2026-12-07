/**************************************************************************/
/*  rts_unit_3d.h                                                         */

#pragma once

#include "rts_unit_definition.h"

#include "scene/spatial/entity_spatial.h"

class RtsMatch;

// One unit or structure of a match. The definition gives its numbers and the team says whose it is. It joins its
// match when it enters the stage and leaves when it dies.
class RtsUnit3D final : public Entity3D {
	ORBLIT_CLASS(RtsUnit3D, Entity3D);

	int team = 0;
	Ref<RtsUnitDefinition> definition;
	float health = 100.0f;
	bool alive = true;
	ObjectID match_id;

	void _die();

protected:
	void _notification(int in_what);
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
	void take_damage(float in_amount);

	void set_team(int in_team) { team = MAX(in_team, 0); }
	int get_team() const { return team; }
	void set_definition(const Ref<RtsUnitDefinition> &in_definition);
	Ref<RtsUnitDefinition> get_definition() const { return definition; }
};
