/**************************************************************************/
/*  rts_match.h                                                           */

#pragma once

#include "rts_economy.h"
#include "rts_fog_grid.h"
#include "rts_placement.h"
#include "rts_roster.h"
#include "rts_unit_definition.h"
#include "rts_unit_grid.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "scene/stage/entity.h"

class RtsUnit3D;

namespace RtsGroups {
inline StringName matches() {
	return CACHED_NAME("orblit_rts_matches");
}
} // namespace RtsGroups

// One game of strategy. It owns what the teams share: a stock of resources for each team, the fog, the grid that
// structures sit on and the living units, kept in one roster for each team and in a grid of buckets by place. Units join
// it when they enter the stage, so it never scans the tree. A unit leaves the roster and the grid the moment it dies.
// A team is an enemy of every team it is not allied with, and allies share what they see.
// shortcut: finding a drop off, a finished need or a unit by name scans one team's roster, add a grid for each of them when a profile asks.
// shortcut: vision clears the whole map and lights a disc for every unit ten times a second, so a crowd that stands
// still pays as much as one that marches, count the cells each unit lights and update only units that cross a cell when a profile asks.
class RtsMatch final : public Entity {
	ORBLIT_CLASS(RtsMatch, Entity);

	struct Footprint {
		Vector2i cell;
		Vector2i size;
	};

	int team_count = 2;
	Rect2 map_rect = Rect2(-64, -64, 128, 128);
	float cell_size = 2.0f;
	Dictionary starting_resources;
	Dictionary resource_caps;

	LocalVector<RtsEconomy> economies;
	// One flag per team, set once the team has had a unit, so a team is not defeated before it starts.
	LocalVector<uint8_t> has_fielded;
	// One bit mask per team. Bit b of the mask of team a is set when the two are allied.
	LocalVector<uint8_t> allies;
	RtsFogGrid fog;
	RtsPlacement placement;
	// One roster for each team the match can ever have, so a team count that shrinks and grows again keeps its units.
	LocalVector<RtsRoster> rosters;
	RtsUnitGrid unit_grid;
	HashMap<ObjectID, Footprint> footprints;
	bool has_started = false;
	// Starts full, so the first step lights the fog.
	float vision_clock = VISION_INTERVAL;

	// A bucket of the unit grid is this many fog cells wide.
	static constexpr float BUCKET_CELLS = 4.0f;
	// The step notification refreshes the fog this often, in seconds. A game that needs it sooner calls refresh_vision.
	static constexpr float VISION_INTERVAL = 0.1f;

	void _rebuild_grids();
	void _rebuild_unit_grid();
	void _start();
	void _fund(int in_first_team);
	void _apply_caps();
	void _occupy_footprints();
	[[nodiscard]] Vector2i _get_cell(const Vector3 &in_point) const;
	[[nodiscard]] bool _is_team(int in_team) const { return in_team >= 0 && in_team < team_count; }
	[[nodiscard]] bool _has_roster(int in_team) const { return in_team >= 0 && in_team < RtsFogGrid::MAX_TEAMS; }
	[[nodiscard]] uint32_t _get_enemy_mask(int in_team) const;
	[[nodiscard]] RtsUnit3D *_get_unit(const ObjectID &in_id_arg) const;
	[[nodiscard]] bool _has_finished(int in_team, const StringName &in_unit_name) const;
	void _reveal(const RtsUnit3D *in_unit);
	void _release_footprint(const ObjectID &in_id_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	RtsMatch();

	// The match a unit or controller belongs to: the nearest one above it, else the first in the stage.
	[[nodiscard]] static RtsMatch *find_for(const Entity *in_from);

	// Makes a unit under the match and puts it at the position. Null for a team that does not exist.
	RtsUnit3D *spawn_unit(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_position);
	// Pays for a structure and puts it on the grid, centered on the cells nearest the point. A definition with a
	// construction time makes an unfinished structure that builders raise. Null when it does not fit, the team cannot
	// pay, or the definition is not a structure.
	RtsUnit3D *place_structure(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_point);
	[[nodiscard]] bool can_place(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_point) const;
	// Where the structure would stand for a point, snapped to the grid.
	[[nodiscard]] Vector3 get_structure_center(const Ref<RtsUnitDefinition> &in_definition, const Vector3 &in_point) const;

	// Units call these as they enter the stage, leave it and die. A dying unit leaves first and is announced after.
	void register_unit(RtsUnit3D *in_unit);
	void unregister_unit(RtsUnit3D *in_unit);
	void report_death(RtsUnit3D *in_unit);
	// A unit that changes team or definition takes itself out of the roster and grid, and puts itself back after the
	// change. A unit that is not in the match, or whose team does not exist, is not put back.
	void index_unit(const RtsUnit3D *in_unit);
	void unindex_unit(const RtsUnit3D *in_unit);
	// A unit calls this after it walks, so the grid knows where it stands. A unit that something else moves shows in
	// the grid at the next transform flush, which is the end of the frame.
	void move_unit(const RtsUnit3D *in_unit);

	[[nodiscard]] Array get_units(int in_team) const;
	// Counts the living units of a team. An empty name counts them all.
	[[nodiscard]] int get_unit_count(int in_team, const StringName &in_unit_name = StringName()) const;
	// Allies never fight each other and see through each other's eyes. A team is allied with itself. Teams that do not
	// exist are allied with no one.
	void set_allied(int in_team, int in_other, bool in_allied);
	[[nodiscard]] bool are_allied(int in_team, int in_other) const;
	[[nodiscard]] bool is_enemy(int in_team, int in_other) const;
	// The closest living enemy that the team can see within the range, or null.
	[[nodiscard]] RtsUnit3D *get_nearest_enemy(int in_team, const Vector3 &in_from, float in_range_arg) const;
	// The closest living structure of the team that takes the resource as a drop off, or null.
	[[nodiscard]] RtsUnit3D *get_nearest_drop_off(int in_team, const StringName &in_resource, const Vector3 &in_from) const;
	[[nodiscard]] bool is_team_defeated(int in_team) const;
	// True when the team has a finished, living unit of every name in the needs of the definition.
	[[nodiscard]] bool has_requirements(int in_team, const Ref<RtsUnitDefinition> &in_definition) const;

	// Null for a team that does not exist.
	[[nodiscard]] RtsEconomy *get_economy(int in_team);
	[[nodiscard]] float get_amount(int in_team, const StringName &in_resource) const;
	void deposit(int in_team, const StringName &in_resource, float in_amount);
	[[nodiscard]] bool can_afford(int in_team, const Dictionary &in_cost) const;
	// Takes all of the cost or none of it.
	void spend(int in_team, const Dictionary &in_cost);

	// Adds the seconds of one physics step and refreshes the vision when VISION_INTERVAL has gone by. The step notification calls it.
	void step_vision(float in_delta_arg);
	// Clears what is visible, then lets every living unit reveal the disc it sees.
	void refresh_vision();
	[[nodiscard]] bool is_visible(int in_team, const Vector3 &in_point) const;
	[[nodiscard]] bool is_explored(int in_team, const Vector3 &in_point) const;
	// Red is what the team sees now and green is what it has seen, one pixel for each cell of the map.
	[[nodiscard]] Ref<Image> get_fog_image(int in_team) const { return fog.get_image(in_team); }

	void set_team_count(int in_count);
	int get_team_count() const { return team_count; }
	void set_map_rect(const Rect2 &in_rect_arg);
	Rect2 get_map_rect() const { return map_rect; }
	void set_cell_size(float in_size_arg);
	float get_cell_size() const { return cell_size; }
	void set_starting_resources(const Dictionary &in_resources) { starting_resources = in_resources; }
	Dictionary get_starting_resources() const { return starting_resources; }
	// Pairs of allied teams, each a Vector2i. Setting them clears every alliance first.
	void set_alliances(const Array &in_pairs);
	Array get_alliances() const;
	void set_resource_caps(const Dictionary &in_caps);
	Dictionary get_resource_caps() const { return resource_caps; }
};
