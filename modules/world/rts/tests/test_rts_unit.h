/**************************************************************************/
/*  test_rts_unit.h                                                       */

#pragma once

#include "../rts_match.h"
#include "../rts_unit_3d.h"

#include "scene/spatial/navigation/navigation_agent_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_tools.h"

namespace TestRtsUnit {

constexpr float TICK = 0.1f;

static Ref<RtsUnitDefinition> make_fighter(float in_health = 100.0f, float in_damage = 10.0f) {
	Ref<RtsUnitDefinition> definition;
	definition.instantiate();
	definition->set_unit_name("fighter");
	definition->set_move_speed(4.0f);
	definition->set_max_health(in_health);
	definition->set_sight_range(12.0f);
	definition->set_attack_range(2.0f);
	definition->set_attack_damage(in_damage);
	definition->set_attack_cooldown(1.0f);
	return definition;
}

static Ref<RtsUnitDefinition> make_peasant(float in_health = 30.0f) {
	Ref<RtsUnitDefinition> definition = make_fighter(in_health);
	definition->set_attack_range(0.0f);
	definition->set_attack_damage(0.0f);
	return definition;
}

static Ref<RtsUnitDefinition> make_tower() {
	Ref<RtsUnitDefinition> definition = make_fighter();
	definition->set_move_speed(0.0f);
	definition->set_attack_range(6.0f);
	definition->set_footprint(Vector2i(2, 2));
	return definition;
}

struct Rig {
	RtsMatch *match = heap_new(RtsMatch);

	Rig() {
		match->set_map_rect(Rect2(-40, -40, 80, 80));
		Stage::get_singleton()->get_root()->add_child(match);
	}

	~Rig() { heap_delete(match); }

	RtsUnit3D *spawn(const Ref<RtsUnitDefinition> &in_definition, int in_team, const Vector3 &in_position) { return match->spawn_unit(in_definition, in_team, in_position); }

	// The match refreshes the fog and then every living unit works on its orders, as one physics step would.
	void run(float in_seconds) {
		for (float elapsed = 0.0f; elapsed < in_seconds - 0.001f; elapsed += TICK) {
			match->refresh_vision();
			for (int team = 0; team < match->get_team_count(); team++) {
				const Array units = match->get_units(team);
				for (int i = 0; i < units.size(); i++) {
					Object::cast_to<RtsUnit3D>(units[i])->step_orders(TICK);
				}
			}
		}
	}
};

static Array one_emit(const Variant &in_argument) {
	Array arguments;
	arguments.push_back(in_argument);
	Array emits;
	emits.push_back(arguments);
	return emits;
}

static bool is_near(const RtsUnit3D *in_unit, const Vector3 &in_point) {
	return in_unit->get_global_position().distance_to(in_point) < 0.05f;
}

TEST_CASE("[Stage][RtsUnit] A move order walks at the speed of the unit and ends on arrival") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	unit->move_to(Vector3(8, 0, 0));
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
	CHECK(unit->get_order_count() == 1);
	// The unit faces where it walks, and forward is the negative z axis.
	CHECK((-unit->get_global_transform().basis.get_column(2)).is_equal_approx(Vector3(1, 0, 0)));
	rig.run(1.5f);
	CHECK(is_near(unit, Vector3(8, 0, 0)));
	CHECK(unit->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsUnit] Queued orders run in turn and a plain order replaces them") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	unit->move_to(Vector3(4, 0, 0));
	unit->move_to(Vector3(4, 0, 4), true);
	CHECK(unit->get_order_count() == 2);
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 4)));
	CHECK(unit->get_order_count() == 0);

	unit->move_to(Vector3(100, 0, 4));
	unit->move_to(Vector3(4, 0, 100));
	CHECK(unit->get_order_count() == 1);
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 8)));
}

TEST_CASE("[Stage][RtsUnit] Stop ends the orders and the unit stays where it is") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	unit->move_to(Vector3(20, 0, 0));
	rig.run(1.0f);
	unit->stop();
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
	CHECK(unit->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsUnit] A unit ignores an order it cannot carry out") {
	Rig rig;
	RtsUnit3D *tower = rig.spawn(make_tower(), 0, Vector3());
	RtsUnit3D *peasant = rig.spawn(make_peasant(), 0, Vector3(5, 0, 5));
	RtsUnit3D *enemy = rig.spawn(make_fighter(), 1, Vector3(20, 0, 20));
	tower->move_to(Vector3(9, 0, 9));
	tower->attack_move_to(Vector3(9, 0, 9));
	tower->patrol_to(Vector3(9, 0, 9));
	CHECK(tower->get_order_count() == 0);
	peasant->attack(enemy);
	CHECK(peasant->get_order_count() == 0);
	peasant->move_to(Vector3(9, 0, 9));
	CHECK(peasant->get_order_count() == 1);
}

TEST_CASE("[Stage][RtsUnit] An attack order on an ally or a dead unit is ignored") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *ally = rig.spawn(make_fighter(), 0, Vector3(3, 0, 0));
	RtsUnit3D *enemy = rig.spawn(make_fighter(10.0f), 1, Vector3(6, 0, 0));
	unit->attack(ally);
	CHECK(unit->get_order_count() == 0);
	enemy->take_damage(100.0f);
	unit->attack(enemy);
	CHECK(unit->get_order_count() == 0);
	ErrorDetector errors;
	unit->attack(nullptr);
	CHECK(errors.has_error);
}

TEST_CASE("[Stage][RtsUnit] An attack order chases the target and fights until it dies") {
	Rig rig;
	RtsUnit3D *hunter = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *prey = rig.spawn(make_fighter(30.0f), 1, Vector3(10, 0, 0));
	SIGNAL_WATCH(hunter, "attacked");
	SIGNAL_WATCH(rig.match, "team_defeated");
	hunter->attack(prey);

	rig.run(1.0f);
	CHECK(hunter->get_global_position().x > 3.0f);
	CHECK(prey->get_health() == 30.0f);
	rig.run(5.0f);
	CHECK_FALSE(prey->is_alive());
	CHECK(hunter->is_alive());
	// The target was idle, so it shot back while the hunter was in its range.
	CHECK(hunter->get_health() < 100.0f);
	CHECK(hunter->get_order_count() == 0);
	CHECK(rig.match->is_team_defeated(1));
	CHECK_FALSE(rig.match->is_team_defeated(0));
	SIGNAL_CHECK("team_defeated", one_emit(1));
	SIGNAL_UNWATCH(hunter, "attacked");
	SIGNAL_UNWATCH(rig.match, "team_defeated");
}

TEST_CASE("[Stage][RtsUnit] A ranged unit stops at the edge of a structure and shoots it from outside the footprint") {
	Rig rig;
	RtsUnit3D *archer = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *tower = rig.spawn(make_tower(), 1, Vector3(14, 0, 0));
	archer->attack(tower);

	rig.run(4.0f);
	// The tower is two cells of two meters wide, so its edge is two meters from its center.
	CHECK(archer->get_global_position().distance_to(tower->get_global_position()) > tower->get_extent());
	CHECK(tower->get_health() < 100.0f);
}

TEST_CASE("[Stage][RtsUnit] The weapon waits out its cooldown between shots") {
	Rig rig;
	RtsUnit3D *shooter = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *dummy = rig.spawn(make_peasant(100.0f), 1, Vector3(2, 0, 0));
	shooter->attack(dummy);
	rig.run(0.5f);
	CHECK(dummy->get_health() == 90.0f);
	rig.run(0.5f);
	CHECK(dummy->get_health() == 90.0f);
	rig.run(0.2f);
	CHECK(dummy->get_health() == 80.0f);
}

TEST_CASE("[Stage][RtsUnit] Attack move fights what it sees on the way, then carries on") {
	Rig rig;
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *peasant = rig.spawn(make_peasant(30.0f), 1, Vector3(8, 0, 2));
	soldier->attack_move_to(Vector3(20, 0, 0));
	rig.run(1.0f);
	// It has turned toward the peasant, so it is off the straight line to the goal.
	CHECK(soldier->get_global_position().z > 0.1f);
	rig.run(8.0f);
	CHECK_FALSE(peasant->is_alive());
	rig.run(6.0f);
	CHECK(is_near(soldier, Vector3(20, 0, 0)));
	CHECK(soldier->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsUnit] Attack move leaves alone an enemy beyond sight") {
	Rig rig;
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *peasant = rig.spawn(make_peasant(30.0f), 1, Vector3(0, 0, 25));
	soldier->attack_move_to(Vector3(20, 0, 0));
	rig.run(6.0f);
	CHECK(peasant->get_health() == 30.0f);
	CHECK(is_near(soldier, Vector3(20, 0, 0)));
}

TEST_CASE("[Stage][RtsUnit] A unit holding position shoots in range and never walks") {
	Rig rig;
	RtsUnit3D *guard = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *near_peasant = rig.spawn(make_peasant(20.0f), 1, Vector3(2, 0, 0));
	RtsUnit3D *far_peasant = rig.spawn(make_peasant(20.0f), 1, Vector3(8, 0, 0));
	guard->hold_position();
	rig.run(4.0f);
	CHECK_FALSE(near_peasant->is_alive());
	CHECK(far_peasant->get_health() == 20.0f);
	CHECK(is_near(guard, Vector3()));
	CHECK(guard->get_order_count() == 1);
}

TEST_CASE("[Stage][RtsUnit] A unit with no orders shoots in range and does not chase") {
	Rig rig;
	RtsUnit3D *idle = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *near_peasant = rig.spawn(make_peasant(10.0f), 1, Vector3(2, 0, 0));
	RtsUnit3D *far_peasant = rig.spawn(make_peasant(10.0f), 1, Vector3(8, 0, 0));
	rig.run(3.0f);
	CHECK_FALSE(near_peasant->is_alive());
	CHECK(far_peasant->get_health() == 10.0f);
	CHECK(is_near(idle, Vector3()));
}

TEST_CASE("[Stage][RtsUnit] A tower shoots what walks into its range") {
	Rig rig;
	RtsUnit3D *tower = rig.spawn(make_tower(), 0, Vector3());
	RtsUnit3D *walker = rig.spawn(make_peasant(20.0f), 1, Vector3(12, 0, 0));
	walker->move_to(Vector3(-12, 0, 0));
	rig.run(1.0f);
	CHECK(walker->get_health() == 20.0f);
	rig.run(2.0f);
	CHECK_FALSE(walker->is_alive());
	CHECK(tower->is_alive());
}

TEST_CASE("[Stage][RtsUnit] A patrol walks to the point and back until given another order") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	unit->patrol_to(Vector3(8, 0, 0));
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
	rig.run(2.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(0, 0, 0)));
	rig.run(2.0f);
	CHECK(is_near(unit, Vector3(8, 0, 0)));
	CHECK(unit->get_order_count() == 1);
	unit->move_to(Vector3(8, 0, 4));
	rig.run(2.0f);
	CHECK(is_near(unit, Vector3(8, 0, 4)));
	CHECK(unit->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsUnit] A dead unit takes no orders and does not act") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	unit->take_damage(1000.0f);
	unit->move_to(Vector3(5, 0, 0));
	CHECK(unit->get_order_count() == 0);
	unit->step_orders(1.0f);
	CHECK(is_near(unit, Vector3()));
}

TEST_CASE("[Stage][RtsUnit] A unit with a navigation agent and no path still walks straight") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	unit->add_child(heap_new(NavigationAgent3D));
	unit->move_to(Vector3(8, 0, 0));
	rig.run(1.0f);
	CHECK(is_near(unit, Vector3(4, 0, 0)));
}

TEST_CASE("[Stage][RtsUnit] A unit with no definition cannot walk or fight") {
	RtsMatch *match = heap_new(RtsMatch);
	Stage::get_singleton()->get_root()->add_child(match);
	RtsUnit3D *unit = heap_new(RtsUnit3D);
	match->add_child(unit);
	unit->move_to(Vector3(5, 0, 0));
	CHECK(unit->get_order_count() == 0);
	unit->step_orders(1.0f);
	CHECK(unit->get_global_position() == Vector3());
	heap_delete(match);
}

} // namespace TestRtsUnit
