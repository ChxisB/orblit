/**************************************************************************/
/*  test_rts_match.h                                                      */

#pragma once

#include "../rts_match.h"
#include "../rts_unit_3d.h"

#include "core/object/callable_mp.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_tools.h"

namespace TestRtsMatch {

static Ref<RtsUnitDefinition> make_definition(const StringName &in_name_arg, float in_sight = 10.0f, float in_health = 50.0f) {
	Ref<RtsUnitDefinition> definition;
	definition.instantiate();
	definition->set_unit_name(in_name_arg);
	definition->set_sight_range(in_sight);
	definition->set_max_health(in_health);
	return definition;
}

static Ref<RtsUnitDefinition> make_structure(const StringName &in_name_arg, int in_side, float in_wood) {
	Ref<RtsUnitDefinition> definition = make_definition(in_name_arg);
	definition->set_footprint(Vector2i(in_side, in_side));
	Dictionary cost;
	cost["wood"] = in_wood;
	definition->set_cost(cost);
	return definition;
}

// A small map of cells two meters wide, so the numbers in the tests stay short.
struct Rig {
	RtsMatch *match = heap_new(RtsMatch);

	explicit Rig(const Dictionary &in_start = Dictionary()) {
		match->set_map_rect(Rect2(-20, -20, 40, 40));
		match->set_cell_size(2.0f);
		match->set_starting_resources(in_start);
		Stage::get_singleton()->get_root()->add_child(match);
	}

	~Rig() { heap_delete(match); }
};

static Array one_emit(const Variant &in_argument) {
	Array arguments;
	arguments.push_back(in_argument);
	Array emits;
	emits.push_back(arguments);
	return emits;
}

TEST_CASE("[Stage][RtsMatch] A spawned unit joins its team and the match says so") {
	Rig rig;
	SIGNAL_WATCH(rig.match, "unit_spawned");
	RtsUnit3D *unit = rig.match->spawn_unit(make_definition("grunt"), 1, Vector3(4, 0, 4));
	REQUIRE(unit != nullptr);
	CHECK(unit->get_team() == 1);
	CHECK(unit->get_match() == rig.match);
	CHECK(unit->get_global_position() == Vector3(4, 0, 4));
	CHECK(rig.match->get_unit_count(1) == 1);
	CHECK(rig.match->get_unit_count(0) == 0);
	CHECK(rig.match->get_unit_count(1, "grunt") == 1);
	CHECK(rig.match->get_unit_count(1, "archer") == 0);
	CHECK(rig.match->get_units(1).size() == 1);
	SIGNAL_CHECK("unit_spawned", one_emit(unit));
	SIGNAL_UNWATCH(rig.match, "unit_spawned");
}

TEST_CASE("[Stage][RtsMatch] A missing definition or a team that does not exist spawns nothing") {
	Rig rig;
	ErrorDetector errors;
	CHECK(rig.match->spawn_unit(Ref<RtsUnitDefinition>(), 0, Vector3()) == nullptr);
	CHECK(errors.has_error);
	errors.clear();
	CHECK(rig.match->spawn_unit(make_definition("grunt"), 2, Vector3()) == nullptr);
	CHECK(errors.has_error);
	errors.clear();
	CHECK(rig.match->spawn_unit(make_definition("grunt"), -1, Vector3()) == nullptr);
	CHECK(errors.has_error);
	CHECK(rig.match->get_unit_count(0) == 0);
	CHECK(rig.match->get_unit_count(1) == 0);
}

TEST_CASE("[Stage][RtsMatch] Damage kills a unit once and the last death defeats the team") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f, 30.0f);
	RtsUnit3D *first = rig.match->spawn_unit(definition, 0, Vector3());
	RtsUnit3D *second = rig.match->spawn_unit(definition, 0, Vector3());
	rig.match->spawn_unit(definition, 1, Vector3(8, 0, 0));
	SIGNAL_WATCH(rig.match, "unit_died");
	SIGNAL_WATCH(rig.match, "team_defeated");

	first->take_damage(20.0f);
	CHECK(first->get_health() == 10.0f);
	CHECK(first->is_alive());
	first->take_damage(20.0f);
	CHECK_FALSE(first->is_alive());
	CHECK(first->get_health() == 0.0f);
	first->take_damage(20.0f);
	SIGNAL_CHECK("unit_died", one_emit(first));
	SIGNAL_CHECK_FALSE("team_defeated");
	CHECK(rig.match->get_unit_count(0) == 1);
	CHECK_FALSE(rig.match->is_team_defeated(0));

	second->take_damage(30.0f);
	SIGNAL_CHECK("team_defeated", one_emit(0));
	CHECK(rig.match->is_team_defeated(0));
	CHECK_FALSE(rig.match->is_team_defeated(1));
	SIGNAL_UNWATCH(rig.match, "unit_died");
	SIGNAL_UNWATCH(rig.match, "team_defeated");
}

TEST_CASE("[Stage][RtsMatch] A team that never fielded a unit is not defeated") {
	Rig rig;
	CHECK_FALSE(rig.match->is_team_defeated(0));
	CHECK_FALSE(rig.match->is_team_defeated(1));
	CHECK_FALSE(rig.match->is_team_defeated(9));
}

TEST_CASE("[Stage][RtsMatch] Damage that is not a positive number does nothing") {
	Rig rig;
	RtsUnit3D *unit = rig.match->spawn_unit(make_definition("grunt"), 0, Vector3());
	unit->take_damage(-5.0f);
	unit->take_damage(0.0f);
	unit->take_damage(NAN);
	CHECK(unit->get_health() == 50.0f);
}

TEST_CASE("[Stage][RtsMatch] Starting resources are paid once to every team and caps clip them") {
	Dictionary start;
	start["wood"] = 300;
	start["gold"] = 80.0f;
	Rig rig(start);
	CHECK(rig.match->get_amount(0, "wood") == 300.0f);
	CHECK(rig.match->get_amount(1, "wood") == 300.0f);
	CHECK(rig.match->get_amount(1, "gold") == 80.0f);
	CHECK(rig.match->get_amount(0, "stone") == 0.0f);
	CHECK(rig.match->get_amount(7, "wood") == 0.0f);

	Dictionary caps;
	caps["wood"] = 350;
	rig.match->set_resource_caps(caps);
	rig.match->deposit(0, "wood", 100.0f);
	CHECK(rig.match->get_amount(0, "wood") == 350.0f);
}

TEST_CASE("[Stage][RtsMatch] Caps are in force before the starting resources arrive") {
	RtsMatch *match = heap_new(RtsMatch);
	Dictionary start;
	start["wood"] = 500;
	Dictionary caps;
	caps["wood"] = 200;
	match->set_starting_resources(start);
	match->set_resource_caps(caps);
	Stage::get_singleton()->get_root()->add_child(match);
	CHECK(match->get_amount(0, "wood") == 200.0f);
	heap_delete(match);
}

TEST_CASE("[Stage][RtsMatch] Spending takes all of a cost or none of it") {
	Dictionary start;
	start["wood"] = 100;
	start["gold"] = 10;
	Rig rig(start);
	Dictionary cost;
	cost["wood"] = 60;
	cost["gold"] = 20;
	CHECK_FALSE(rig.match->can_afford(0, cost));
	rig.match->spend(0, cost);
	CHECK(rig.match->get_amount(0, "wood") == 100.0f);
	cost["gold"] = 5;
	CHECK(rig.match->can_afford(0, cost));
	rig.match->spend(0, cost);
	CHECK(rig.match->get_amount(0, "wood") == 40.0f);
	CHECK(rig.match->get_amount(0, "gold") == 5.0f);
	CHECK(rig.match->get_amount(1, "wood") == 100.0f);
	CHECK_FALSE(rig.match->can_afford(5, Dictionary()));
}

TEST_CASE("[Stage][RtsMatch] A structure is paid for, fills the grid and gives the cells back when it dies") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	const Ref<RtsUnitDefinition> hut = make_structure("hut", 2, 60.0f);

	CHECK(rig.match->can_place(hut, 0, Vector3(0, 0, 0)));
	RtsUnit3D *built = rig.match->place_structure(hut, 0, Vector3(0.5f, 3.0f, 0.5f));
	REQUIRE(built != nullptr);
	CHECK(rig.match->get_amount(0, "wood") == 40.0f);
	CHECK(built->get_global_position().y == 3.0f);
	CHECK(built->get_global_position().distance_to(rig.match->get_structure_center(hut, Vector3(0.5f, 3.0f, 0.5f))) < 0.001f);
	CHECK(rig.match->get_unit_count(0, "hut") == 1);

	// The cells are taken, and the team can no longer pay.
	rig.match->deposit(0, "wood", 100.0f);
	CHECK_FALSE(rig.match->can_place(hut, 0, Vector3(0.5f, 0, 0.5f)));
	CHECK(rig.match->place_structure(hut, 0, Vector3(0.5f, 0, 0.5f)) == nullptr);
	CHECK(rig.match->get_amount(0, "wood") == 140.0f);
	CHECK(rig.match->can_place(hut, 0, Vector3(10, 0, 10)));

	built->take_damage(1000.0f);
	CHECK(rig.match->can_place(hut, 0, Vector3(0.5f, 0, 0.5f)));
}

TEST_CASE("[Stage][RtsMatch] A structure is refused when it is off the map, unaffordable or not a structure") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	const Ref<RtsUnitDefinition> hut = make_structure("hut", 2, 60.0f);
	CHECK_FALSE(rig.match->can_place(hut, 0, Vector3(500, 0, 0)));
	CHECK(rig.match->place_structure(hut, 0, Vector3(500, 0, 0)) == nullptr);
	CHECK_FALSE(rig.match->can_place(make_structure("tower", 2, 500.0f), 0, Vector3()));
	CHECK_FALSE(rig.match->can_place(make_definition("grunt"), 0, Vector3()));
	CHECK_FALSE(rig.match->can_place(Ref<RtsUnitDefinition>(), 0, Vector3()));
	CHECK_FALSE(rig.match->can_place(hut, 4, Vector3()));
	CHECK(rig.match->get_amount(0, "wood") == 100.0f);
}

TEST_CASE("[Stage][RtsMatch] A unit sees a disc for its own team and the explored cells stay") {
	Rig rig;
	RtsUnit3D *scout = rig.match->spawn_unit(make_definition("scout", 6.0f), 0, Vector3(0, 0, 0));
	rig.match->refresh_vision();
	CHECK(rig.match->is_visible(0, Vector3(4, 0, 0)));
	CHECK_FALSE(rig.match->is_visible(0, Vector3(15, 0, 0)));
	CHECK_FALSE(rig.match->is_visible(1, Vector3(4, 0, 0)));
	CHECK_FALSE(rig.match->is_visible(0, Vector3(500, 0, 0)));

	scout->set_position(Vector3(-15, 0, 0));
	rig.match->refresh_vision();
	CHECK_FALSE(rig.match->is_visible(0, Vector3(4, 0, 0)));
	CHECK(rig.match->is_explored(0, Vector3(4, 0, 0)));
	CHECK(rig.match->is_visible(0, Vector3(-14, 0, 0)));
	CHECK_FALSE(rig.match->is_explored(1, Vector3(4, 0, 0)));

	scout->take_damage(1000.0f);
	rig.match->refresh_vision();
	CHECK_FALSE(rig.match->is_visible(0, Vector3(-14, 0, 0)));
}

TEST_CASE("[Stage][RtsMatch] The nearest enemy is the closest one the team can see") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f);
	rig.match->spawn_unit(definition, 0, Vector3(0, 0, 0));
	RtsUnit3D *friendly = rig.match->spawn_unit(definition, 0, Vector3(2, 0, 0));
	RtsUnit3D *near_enemy = rig.match->spawn_unit(definition, 1, Vector3(6, 0, 0));
	RtsUnit3D *far_enemy = rig.match->spawn_unit(definition, 1, Vector3(9, 0, 0));
	RtsUnit3D *hidden_enemy = rig.match->spawn_unit(make_definition("lurker", 0.0f), 1, Vector3(19, 0, 0));
	rig.match->refresh_vision();

	CHECK(rig.match->get_nearest_enemy(0, Vector3(0, 0, 0), 20.0f) == near_enemy);
	CHECK(rig.match->get_nearest_enemy(0, Vector3(0, 0, 0), 3.0f) == nullptr);
	CHECK(rig.match->get_nearest_enemy(0, Vector3(9, 0, 0), 20.0f) == far_enemy);
	CHECK(rig.match->get_nearest_enemy(1, Vector3(2, 0, 0), 20.0f) == friendly);
	CHECK(rig.match->is_visible(1, hidden_enemy->get_global_position()));
	CHECK_FALSE(rig.match->is_visible(0, hidden_enemy->get_global_position()));

	near_enemy->take_damage(1000.0f);
	far_enemy->take_damage(1000.0f);
	CHECK(rig.match->get_nearest_enemy(0, Vector3(0, 0, 0), 40.0f) == nullptr);
}

TEST_CASE("[Stage][RtsMatch] A unit placed by hand below the match joins it") {
	Rig rig;
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	unit->set_definition(make_definition("grunt"));
	unit->set_team(1);
	rig.match->add_child(unit);
	CHECK(unit->get_match() == rig.match);
	CHECK(rig.match->get_unit_count(1) == 1);
	rig.match->remove_child(unit);
	CHECK(unit->get_match() == nullptr);
	CHECK(rig.match->get_unit_count(1) == 0);
	heap_delete(unit);
}

TEST_CASE("[Stage][RtsMatch] A unit elsewhere in the stage finds the first match") {
	Rig rig;
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	unit->set_team(0);
	Stage::get_singleton()->get_root()->add_child(unit);
	CHECK(unit->get_match() == rig.match);
	CHECK(rig.match->get_unit_count(0) == 1);
	heap_delete(unit);
}

TEST_CASE("[Stage][RtsMatch] A unit with no match is harmless") {
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	Stage::get_singleton()->get_root()->add_child(unit);
	CHECK(unit->get_match() == nullptr);
	unit->take_damage(1000.0f);
	CHECK_FALSE(unit->is_alive());
	heap_delete(unit);
}

TEST_CASE("[Stage][RtsMatch] A unit of a team the match lacks is refused") {
	Rig rig;
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	unit->set_team(5);
	ErrorDetector errors;
	rig.match->add_child(unit);
	CHECK(errors.has_error);
	CHECK(rig.match->get_unit_count(5) == 0);
	CHECK(rig.match->get_units(0).size() == 0);
}

TEST_CASE("[Stage][RtsMatch] Freeing a match with live units frees the units too") {
	RtsMatch *match = heap_new(RtsMatch);
	Stage::get_singleton()->get_root()->add_child(match);
	const ObjectID id = match->spawn_unit(make_definition("grunt"), 0, Vector3())->get_instance_id();
	match->spawn_unit(make_structure("hut", 2, 0.0f), 1, Vector3(8, 0, 8));
	heap_delete(match);
	CHECK(ObjectRegistry::get_instance(id) == nullptr);
}

TEST_CASE("[Stage][RtsMatch] The map and the cell size reshape the grids and ignore bad values") {
	RtsMatch *match = heap_new(RtsMatch);
	match->set_map_rect(Rect2(0, 0, 0, 10));
	CHECK(match->get_map_rect() == Rect2(-64, -64, 128, 128));
	match->set_cell_size(NAN);
	CHECK(match->get_cell_size() == 2.0f);
	match->set_cell_size(0.0f);
	CHECK(match->get_cell_size() == 0.25f);
	match->set_team_count(100);
	CHECK(match->get_team_count() == RtsFogGrid::MAX_TEAMS);
	match->set_team_count(0);
	CHECK(match->get_team_count() == 1);
	heap_delete(match);
}

TEST_CASE("[Stage][RtsMatch] A structure that needs a unit is refused until the team owns one") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	const Ref<RtsUnitDefinition> keep = make_structure("keep", 2, 10.0f);
	PackedStringArray needs;
	needs.push_back("hall");
	keep->set_needs(needs);

	CHECK_FALSE(rig.match->can_place(keep, 0, Vector3(10, 0, 10)));
	CHECK(rig.match->place_structure(keep, 0, Vector3(10, 0, 10)) == nullptr);
	CHECK(rig.match->get_amount(0, "wood") == 100.0f);

	rig.match->spawn_unit(make_definition("hall"), 0, Vector3());
	CHECK(rig.match->can_place(keep, 0, Vector3(10, 0, 10)));
	CHECK(rig.match->place_structure(keep, 0, Vector3(10, 0, 10)) != nullptr);
}

TEST_CASE("[Stage][RtsMatch] A map too big for its cell size gets bigger cells and keeps every point on the grid") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	rig.match->set_map_rect(Rect2(0, 0, 8192, 8192));
	rig.match->set_cell_size(0.25f);
	CHECK(rig.match->get_cell_size() >= 8192.0f / RtsFogGrid::MAX_SIDE);

	const Ref<RtsUnitDefinition> hut = make_structure("hut", 1, 10.0f);
	CHECK(rig.match->can_place(hut, 0, Vector3(8000, 0, 8000)));
	CHECK(rig.match->place_structure(hut, 0, Vector3(8000, 0, 8000)) != nullptr);
}

TEST_CASE("[Stage][RtsMatch] A structure keeps its cells when the grid is rebuilt around it") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	const Ref<RtsUnitDefinition> hut = make_structure("hut", 2, 10.0f);
	REQUIRE(rig.match->place_structure(hut, 0, Vector3(0.5f, 0, 0.5f)) != nullptr);
	CHECK_FALSE(rig.match->can_place(hut, 0, Vector3(0.5f, 0, 0.5f)));

	rig.match->set_cell_size(1.0f);
	CHECK_FALSE(rig.match->can_place(hut, 0, Vector3(0.5f, 0, 0.5f)));
	rig.match->set_map_rect(Rect2(-30, -30, 60, 60));
	CHECK_FALSE(rig.match->can_place(hut, 0, Vector3(0.5f, 0, 0.5f)));
	CHECK(rig.match->can_place(hut, 0, Vector3(10, 0, 10)));
}

TEST_CASE("[Stage][RtsMatch] A team added after the start is paid the starting resources at once") {
	Dictionary start;
	start["wood"] = 100;
	Rig rig(start);
	rig.match->deposit(0, "wood", 25.0f);
	rig.match->set_team_count(3);
	CHECK(rig.match->get_amount(2, "wood") == 100.0f);
	CHECK(rig.match->get_amount(1, "wood") == 100.0f);
	CHECK(rig.match->get_amount(0, "wood") == 125.0f);
}

static RtsUnit3D *unit_at(const Array &in_units, int in_index) {
	return Object::cast_to<RtsUnit3D>(in_units[in_index]);
}

TEST_CASE("[Stage][RtsMatch] Units come back in the order they joined, minus the dead") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f, 10.0f);
	RtsUnit3D *units[5];
	for (int i = 0; i < 5; i++) {
		units[i] = rig.match->spawn_unit(definition, 0, Vector3(float(i), 0, 0));
	}
	units[1]->take_damage(100.0f);
	units[3]->take_damage(100.0f);
	CHECK(rig.match->get_unit_count(0) == 3);
	CHECK(rig.match->get_unit_count(0, "grunt") == 3);
	const Array alive = rig.match->get_units(0);
	REQUIRE(alive.size() == 3);
	CHECK(unit_at(alive, 0) == units[0]);
	CHECK(unit_at(alive, 1) == units[2]);
	CHECK(unit_at(alive, 2) == units[4]);
}

TEST_CASE("[Stage][RtsMatch] A crowd of two thousand comes and goes and the team is defeated by the last death") {
	Rig rig;
	SIGNAL_WATCH(rig.match, "team_defeated");
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 2.0f, 10.0f);
	LocalVector<RtsUnit3D *> units;
	for (int i = 0; i < 2000; i++) {
		units.push_back(rig.match->spawn_unit(definition, i % 2, Vector3(float(i % 40) - 20.0f, 0, float(i / 40 % 40) - 20.0f)));
	}
	CHECK(rig.match->get_unit_count(0) == 1000);
	CHECK(rig.match->get_unit_count(1) == 1000);
	CHECK(rig.match->get_units(1).size() == 1000);
	for (int i = 0; i < 2000; i += 2) {
		units[i]->take_damage(100.0f);
	}
	CHECK(rig.match->get_unit_count(0) == 0);
	CHECK(rig.match->get_unit_count(1) == 1000);
	CHECK(rig.match->is_team_defeated(0));
	CHECK_FALSE(rig.match->is_team_defeated(1));
	SIGNAL_CHECK("team_defeated", one_emit(0));
	SIGNAL_UNWATCH(rig.match, "team_defeated");
}

TEST_CASE("[Stage][RtsMatch] A unit that changes team or definition moves in the counts and in targeting") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f);
	rig.match->spawn_unit(definition, 1, Vector3());
	RtsUnit3D *mover = rig.match->spawn_unit(definition, 0, Vector3(4, 0, 0));
	rig.match->refresh_vision();
	CHECK(rig.match->get_nearest_enemy(1, Vector3(), 20.0f) == mover);

	mover->set_team(1);
	rig.match->refresh_vision();
	CHECK(rig.match->get_unit_count(0) == 0);
	CHECK(rig.match->get_unit_count(1) == 2);
	CHECK(rig.match->get_units(1).size() == 2);
	CHECK(rig.match->get_nearest_enemy(1, Vector3(), 20.0f) == nullptr);

	mover->set_team(0);
	rig.match->refresh_vision();
	CHECK(rig.match->get_unit_count(0) == 1);
	CHECK(rig.match->get_nearest_enemy(1, Vector3(), 20.0f) == mover);

	CHECK(rig.match->get_unit_count(0, "grunt") == 1);
	mover->set_definition(make_definition("archer", 10.0f));
	CHECK(rig.match->get_unit_count(0, "grunt") == 0);
	CHECK(rig.match->get_unit_count(0, "archer") == 1);
	CHECK(rig.match->get_unit_count(0) == 1);
}

TEST_CASE("[Stage][RtsMatch] A unit moved from outside is found where it stands once the transform settles") {
	Rig rig;
	rig.match->spawn_unit(make_definition("watcher", 30.0f), 1, Vector3());
	RtsUnit3D *enemy = rig.match->spawn_unit(make_definition("grunt", 1.0f), 0, Vector3(15, 0, 15));
	rig.match->refresh_vision();
	CHECK(rig.match->get_nearest_enemy(1, Vector3(-15, 0, -15), 5.0f) == nullptr);

	enemy->set_global_position(Vector3(-15, 0, -14));
	enemy->force_update_transform();
	CHECK(rig.match->get_nearest_enemy(1, Vector3(-15, 0, -15), 5.0f) == enemy);
	CHECK(rig.match->get_nearest_enemy(1, Vector3(15, 0, 15), 5.0f) == nullptr);
}

class DeathProbe : public Object {
	ORBLIT_CLASS(DeathProbe, Object);

public:
	RtsMatch *match = nullptr;
	int count_seen = -1;
	RtsUnit3D *nearest_seen = nullptr;

	void on_died(Object *in_unit) {
		count_seen = match->get_unit_count(0);
		nearest_seen = match->get_nearest_enemy(1, Vector3(), 40.0f);
	}
};

TEST_CASE("[Stage][RtsMatch] A handler of unit_died sees the unit already gone") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f, 10.0f);
	rig.match->spawn_unit(make_definition("watcher", 30.0f), 1, Vector3());
	RtsUnit3D *dying = rig.match->spawn_unit(definition, 0, Vector3(4, 0, 0));
	RtsUnit3D *standing = rig.match->spawn_unit(definition, 0, Vector3(8, 0, 0));
	rig.match->refresh_vision();
	DeathProbe *probe = heap_new(DeathProbe);
	probe->match = rig.match;
	rig.match->connect("unit_died", member_callable(probe, &DeathProbe::on_died));

	dying->take_damage(100.0f);
	CHECK(probe->count_seen == 1);
	CHECK(probe->nearest_seen == standing);
	heap_delete(probe);
}

TEST_CASE("[Stage][RtsMatch] Units at the same reach go to the one that joined later") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 1.0f);
	rig.match->spawn_unit(make_definition("watcher", 12.0f), 1, Vector3());
	rig.match->spawn_unit(definition, 0, Vector3(5, 0, 0));
	RtsUnit3D *later = rig.match->spawn_unit(definition, 0, Vector3(-5, 0, 0));
	rig.match->refresh_vision();
	CHECK(rig.match->get_nearest_enemy(1, Vector3(), 10.0f) == later);
}

TEST_CASE("[Stage][RtsMatch] A dead unit that changes team does not rejoin the match") {
	Rig rig;
	const Ref<RtsUnitDefinition> definition = make_definition("grunt", 10.0f, 10.0f);
	RtsUnit3D *unit = rig.match->spawn_unit(definition, 0, Vector3(3, 0, 0));
	unit->take_damage(100.0f);
	unit->set_team(1);
	unit->set_definition(make_definition("archer", 10.0f, 10.0f));
	CHECK(rig.match->get_unit_count(0) == 0);
	CHECK(rig.match->get_unit_count(1) == 0);
	CHECK(rig.match->get_units(1).size() == 0);
	rig.match->spawn_unit(make_definition("watcher", 12.0f), 0, Vector3());
	rig.match->refresh_vision();
	CHECK(rig.match->get_nearest_enemy(0, Vector3(), 20.0f) == nullptr);
}

TEST_CASE("[Stage][RtsMatch] The vision refreshes at once on the first step and then once each interval") {
	Rig rig;
	RtsUnit3D *scout = rig.match->spawn_unit(make_definition("scout", 6.0f), 0, Vector3());
	CHECK_FALSE(rig.match->is_visible(0, Vector3(4, 0, 0)));
	rig.match->step_vision(0.016f);
	CHECK(rig.match->is_visible(0, Vector3(4, 0, 0)));

	scout->set_position(Vector3(-15, 0, 0));
	rig.match->step_vision(0.05f);
	CHECK(rig.match->is_visible(0, Vector3(4, 0, 0)));
	CHECK_FALSE(rig.match->is_visible(0, Vector3(-14, 0, 0)));
	rig.match->step_vision(0.06f);
	CHECK_FALSE(rig.match->is_visible(0, Vector3(4, 0, 0)));
	CHECK(rig.match->is_visible(0, Vector3(-14, 0, 0)));
}

} // namespace TestRtsMatch
