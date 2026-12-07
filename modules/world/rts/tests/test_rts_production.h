/**************************************************************************/
/*  test_rts_production.h                                                 */

#pragma once

#include "test_rts_unit.h"

namespace TestRtsProduction {

using TestRtsUnit::make_fighter;
using TestRtsUnit::make_tower;
using TestRtsUnit::one_emit;
using TestRtsUnit::Rig;

static Ref<RtsUnitDefinition> make_product(const String &in_name_arg, float in_gold, float in_time) {
	Ref<RtsUnitDefinition> definition = make_fighter();
	definition->set_unit_name(in_name_arg);
	Dictionary cost;
	cost["gold"] = in_gold;
	definition->set_cost(cost);
	definition->set_build_time(in_time);
	return definition;
}

static Ref<RtsUnitDefinition> make_barracks(const Ref<RtsUnitDefinition> &in_product) {
	Ref<RtsUnitDefinition> definition = make_tower();
	definition->set_unit_name("barracks");
	definition->set_attack_range(0.0f);
	definition->set_attack_damage(0.0f);
	TypedArray<RtsUnitDefinition> produces;
	produces.push_back(in_product);
	definition->set_produces(produces);
	return definition;
}

static void give_gold(Rig &out_rig, float in_amount) {
	out_rig.match->deposit(0, "gold", in_amount);
}

TEST_CASE("[Stage][RtsProduction] The team pays while a unit is made and the unit appears when done") {
	Rig rig;
	give_gold(rig, 100.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 50.0f, 2.0f)), 0, Vector3());
	CHECK(barracks->get_product_count() == 1);
	CHECK(barracks->can_queue(0));
	barracks->queue_unit(0);
	CHECK(barracks->get_queue_size() == 1);

	rig.run(1.0f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(75.0f));
	CHECK(barracks->get_production_progress() == doctest::Approx(0.5f));
	CHECK(rig.match->get_unit_count(0, "grunt") == 0);

	rig.run(1.2f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(50.0f));
	CHECK(rig.match->get_unit_count(0, "grunt") == 1);
	CHECK(barracks->get_queue_size() == 0);
}

TEST_CASE("[Stage][RtsProduction] A new unit stands clear of the structure and walks to the rally point") {
	Rig rig;
	give_gold(rig, 100.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 10.0f, 0.5f)), 0, Vector3());
	SIGNAL_WATCH(barracks, "produced");
	barracks->set_rally_point(Vector3(10, 0, 0));
	barracks->queue_unit(0);
	rig.run(0.6f);

	const Array grunts = rig.match->get_units(0);
	REQUIRE(grunts.size() == 2);
	RtsUnit3D *grunt = Object::cast_to<RtsUnit3D>(grunts[1]);
	REQUIRE(grunt != nullptr);
	CHECK(grunt->get_definition()->get_unit_name() == "grunt");
	// The footprint is two cells of two meters, so the edge is two meters out, then the radius and the gap.
	// It may have walked one step toward the rally point since.
	CHECK(grunt->get_global_position().x > 2.99f);
	CHECK(grunt->get_global_position().x < 3.5f);
	CHECK(Math::abs(grunt->get_global_position().z) < 0.01f);
	CHECK(grunt->get_order_count() == 1);
	SIGNAL_CHECK("produced", one_emit(Variant(grunt)));
	SIGNAL_UNWATCH(barracks, "produced");
}

TEST_CASE("[Stage][RtsProduction] Production waits while the team is short and goes on when it can pay") {
	Rig rig;
	give_gold(rig, 5.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 50.0f, 2.0f)), 0, Vector3());
	barracks->queue_unit(0);
	rig.run(1.0f);
	CHECK(barracks->is_production_stalled());
	CHECK(barracks->get_production_progress() < 0.2f);
	const float stuck = barracks->get_production_progress();
	rig.run(0.5f);
	CHECK(barracks->get_production_progress() == doctest::Approx(stuck));

	give_gold(rig, 100.0f);
	rig.run(0.2f);
	CHECK_FALSE(barracks->is_production_stalled());
	CHECK(barracks->get_production_progress() > stuck);
}

TEST_CASE("[Stage][RtsProduction] Canceling gives back what was paid") {
	Rig rig;
	give_gold(rig, 100.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 50.0f, 2.0f)), 0, Vector3());
	barracks->queue_unit(0);
	rig.run(1.0f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(75.0f));
	barracks->cancel_queued(0);
	CHECK(barracks->get_queue_size() == 0);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(100.0f));
	barracks->cancel_queued(3);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(100.0f));
}

TEST_CASE("[Stage][RtsProduction] A structure that dies gives back what its queue has paid") {
	Rig rig;
	give_gold(rig, 100.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 50.0f, 2.0f)), 0, Vector3());
	barracks->queue_unit(0);
	rig.run(1.0f);
	barracks->take_damage(1000.0f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(100.0f));
}

TEST_CASE("[Stage][RtsProduction] A unit needs the structures named in its needs") {
	Rig rig;
	give_gold(rig, 500.0f);
	Ref<RtsUnitDefinition> elite = make_product("elite", 10.0f, 1.0f);
	PackedStringArray needs;
	needs.push_back("tech");
	elite->set_needs(needs);
	RtsUnit3D *barracks = rig.spawn(make_barracks(elite), 0, Vector3());
	CHECK_FALSE(barracks->can_queue(0));
	barracks->queue_unit(0);
	CHECK(barracks->get_queue_size() == 0);

	Ref<RtsUnitDefinition> tech = make_tower();
	tech->set_unit_name("tech");
	rig.spawn(tech, 0, Vector3(10, 0, 0));
	CHECK(barracks->can_queue(0));
	CHECK(rig.match->has_requirements(0, elite));
	CHECK_FALSE(rig.match->has_requirements(1, elite));
}

TEST_CASE("[Stage][RtsProduction] The queue holds five and refuses an index it does not have") {
	Rig rig;
	give_gold(rig, 500.0f);
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 1.0f, 100.0f)), 0, Vector3());
	for (int i = 0; i < 7; i++) {
		barracks->queue_unit(0);
	}
	CHECK(barracks->get_queue_size() == 5);
	CHECK_FALSE(barracks->can_queue(0));
	CHECK_FALSE(barracks->can_queue(1));
	CHECK_FALSE(barracks->can_queue(-1));
	CHECK(barracks->get_product(1).is_null());
}

TEST_CASE("[Stage][RtsProduction] A structure is not a product that can be queued") {
	Rig rig;
	give_gold(rig, 500.0f);
	Ref<RtsUnitDefinition> wall = make_tower();
	wall->set_unit_name("wall");
	RtsUnit3D *barracks = rig.spawn(make_barracks(wall), 0, Vector3());
	CHECK_FALSE(barracks->can_queue(0));
}

} // namespace TestRtsProduction
