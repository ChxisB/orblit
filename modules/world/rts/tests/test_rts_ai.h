/**************************************************************************/
/*  test_rts_ai.h                                                         */

#pragma once

#include "../rts_ai.h"
#include "../rts_ai_controller.h"
#include "test_rts_construction.h"
#include "test_rts_gather.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestRtsAi {

using TestRtsConstruction::make_builder;
using TestRtsConstruction::make_site;
using TestRtsGather::make_node;
using TestRtsGather::make_store;
using TestRtsGather::make_worker;
using TestRtsProduction::give_gold;
using TestRtsProduction::make_barracks;
using TestRtsProduction::make_product;
using TestRtsUnit::make_fighter;
using TestRtsUnit::Rig;

// The AI plays team 0, and every second it thinks once and the units step ten times.
struct AiRig : Rig {
	RtsAiController *ai = heap_new(RtsAiController);

	AiRig() {
		ai->set_team(0);
		match->add_child(ai);
	}

	void play(float in_seconds) {
		for (float elapsed = 0.0f; elapsed < in_seconds - 0.001f; elapsed += 1.0f) {
			ai->think();
			run(1.0f);
		}
	}
};

static TypedArray<RtsUnitDefinition> order_of(const Ref<RtsUnitDefinition> &in_first, const Ref<RtsUnitDefinition> &in_second = Ref<RtsUnitDefinition>()) {
	TypedArray<RtsUnitDefinition> order;
	order.push_back(in_first);
	if (in_second.is_valid()) {
		order.push_back(in_second);
	}
	return order;
}

static Ref<RtsUnitDefinition> make_paid_worker() {
	Ref<RtsUnitDefinition> definition = make_worker();
	definition->set_build_rate(1.0f);
	Dictionary cost;
	cost["gold"] = 10.0f;
	definition->set_cost(cost);
	definition->set_build_time(3.0f);
	return definition;
}

TEST_CASE("[RtsAi] Sites run outward in rings of eight and a bad index counts as the first") {
	const Vector3 first = RtsAi::get_site_offset(0, 6.0f);
	CHECK(first.is_equal_approx(Vector3(6, 0, 0)));
	CHECK(RtsAi::get_site_offset(2, 6.0f).is_equal_approx(Vector3(0, 0, 6)));
	CHECK(RtsAi::get_site_offset(4, 6.0f).is_equal_approx(Vector3(-6, 0, 0)));
	CHECK(RtsAi::get_site_offset(8, 6.0f).is_equal_approx(Vector3(12, 0, 0)));
	CHECK(RtsAi::get_site_offset(17, 6.0f).is_equal_approx(Vector3(18, 0, 18)));
	CHECK(RtsAi::get_site_offset(-5, 6.0f).is_equal_approx(first));
	for (int i = 1; i < 8; i++) {
		CHECK_FALSE(RtsAi::get_site_offset(i, 6.0f).is_equal_approx(first));
	}
}

TEST_CASE("[RtsAi] Settings clamp to values the controller can play with") {
	RtsAiController *ai = heap_new(RtsAiController);
	ai->set_team(-3);
	CHECK(ai->get_team() == 0);
	ai->set_worker_target(-1);
	CHECK(ai->get_worker_target() == 0);
	ai->set_wave_size(0);
	CHECK(ai->get_wave_size() == 1);
	ai->set_think_interval(0.0f);
	CHECK(ai->get_think_interval() == doctest::Approx(0.1f));
	ai->set_think_interval(Math::NaN);
	CHECK(ai->get_think_interval() == doctest::Approx(1.0f));
	heap_delete(ai);
}

TEST_CASE("[Stage][RtsAi] A controller with no match does nothing") {
	RtsAiController *ai = heap_new(RtsAiController);
	Stage::get_singleton()->get_root()->add_child(ai);
	CHECK(RtsMatch::find_for(ai) == nullptr);
	ai->think();
	heap_delete(ai);
}

TEST_CASE("[Stage][RtsAi] An idle worker goes to the nearest resource and a unit that cannot gather stays put") {
	AiRig rig;
	rig.spawn(make_store("gold"), 0, Vector3());
	RtsResourceNode3D *near_node = make_node(rig, "gold", 100.0f, Vector3(10, 0, 0));
	RtsResourceNode3D *far_node = make_node(rig, "gold", 100.0f, Vector3(-30, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3(2, 0, 0));
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(0, 0, 2));

	rig.ai->think();
	CHECK(worker->get_order_count() == 1);
	CHECK(builder->get_order_count() == 0);
	rig.run(6.0f);
	CHECK(near_node->get_amount() < 100.0f);
	CHECK(far_node->get_amount() == doctest::Approx(100.0f));
}

TEST_CASE("[Stage][RtsAi] Workers are made up to the target and then no more") {
	AiRig rig;
	give_gold(rig, 100.0f);
	Ref<RtsUnitDefinition> worker = make_paid_worker();
	Ref<RtsUnitDefinition> store = make_store("gold");
	store->set_produces(order_of(worker));
	RtsUnit3D *hall = rig.spawn(store, 0, Vector3());
	rig.spawn(worker, 0, Vector3(0, 0, 6));
	rig.ai->set_worker_target(2);

	rig.ai->think();
	CHECK(hall->get_queue_size() == 1);
	rig.ai->think();
	CHECK(hall->get_queue_size() == 1);
	rig.run(4.0f);
	CHECK(rig.match->get_unit_count(0, "worker") == 2);
	rig.ai->think();
	CHECK(hall->get_queue_size() == 0);
}

TEST_CASE("[Stage][RtsAi] A barracks makes soldiers even when the team wants workers, and waits for the gold") {
	AiRig rig;
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("soldier", 10.0f, 1.0f)), 0, Vector3());
	rig.ai->set_worker_target(5);
	rig.ai->think();
	CHECK(barracks->get_queue_size() == 0);

	give_gold(rig, 30.0f);
	rig.ai->think();
	CHECK(barracks->get_queue_size() == 1);
	rig.run(1.5f);
	CHECK(rig.match->get_unit_count(0, "soldier") == 1);
}

TEST_CASE("[Stage][RtsAi] The next structure of the order goes up beside the base and a worker raises it") {
	AiRig rig;
	rig.spawn(make_store("gold"), 0, Vector3());
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(0, 0, 4));
	rig.ai->set_build_order(order_of(make_site(4.0f)));

	rig.ai->think();
	REQUIRE(rig.match->get_unit_count(0, "barracks") == 1);
	CHECK(builder->get_order_count() == 1);
	RtsUnit3D *site = Object::cast_to<RtsUnit3D>(rig.match->get_units(0)[2]);
	REQUIRE(site != nullptr);
	CHECK_FALSE(site->is_complete());
	CHECK(builder->is_working_on(site));
	CHECK(site->get_global_position().distance_to(Vector3()) > 3.0f);
	CHECK(site->get_global_position().distance_to(Vector3()) < 9.0f);

	rig.play(12.0f);
	CHECK(site->is_complete());
	CHECK(rig.match->get_unit_count(0, "barracks") == 1);
}

TEST_CASE("[Stage][RtsAi] Two entries of the same name make two structures, one after the other") {
	AiRig rig;
	rig.spawn(make_builder(), 0, Vector3());
	Ref<RtsUnitDefinition> site = make_site(2.0f);
	rig.ai->set_build_order(order_of(site, site));

	rig.ai->think();
	CHECK(rig.match->get_unit_count(0, "barracks") == 1);
	rig.play(1.0f);
	CHECK(rig.match->get_unit_count(0, "barracks") == 1);
	rig.play(12.0f);
	CHECK(rig.match->get_unit_count(0, "barracks") == 2);
}

TEST_CASE("[Stage][RtsAi] A structure the team cannot pay for is not placed, and one that is taken goes beside it") {
	AiRig rig;
	rig.spawn(make_builder(), 0, Vector3());
	Ref<RtsUnitDefinition> site = make_site(2.0f);
	Dictionary cost;
	cost["gold"] = 50.0f;
	site->set_cost(cost);
	rig.ai->set_build_order(order_of(site, site));

	rig.ai->think();
	CHECK(rig.match->get_unit_count(0, "barracks") == 0);

	give_gold(rig, 200.0f);
	rig.ai->think();
	REQUIRE(rig.match->get_unit_count(0, "barracks") == 1);
	rig.play(8.0f);
	rig.ai->think();
	REQUIRE(rig.match->get_unit_count(0, "barracks") == 2);
	const Array units = rig.match->get_units(0);
	const RtsUnit3D *first = Object::cast_to<RtsUnit3D>(units[1]);
	const RtsUnit3D *second = Object::cast_to<RtsUnit3D>(units[2]);
	CHECK(first->get_global_position().distance_to(second->get_global_position()) > 3.9f);
}

TEST_CASE("[Stage][RtsAi] When the builder dies another worker takes over the site") {
	AiRig rig;
	RtsUnit3D *first = rig.spawn(make_builder(), 0, Vector3());
	RtsUnit3D *second = rig.spawn(make_builder(), 0, Vector3(0, 0, 2));
	rig.ai->set_build_order(order_of(make_site(6.0f)));

	rig.ai->think();
	RtsUnit3D *site = Object::cast_to<RtsUnit3D>(rig.match->get_units(0)[2]);
	REQUIRE(site != nullptr);
	CHECK(first->is_working_on(site));
	CHECK_FALSE(second->is_working_on(site));
	first->take_damage(1000.0f);
	CHECK_FALSE(first->is_alive());

	rig.ai->think();
	CHECK(second->is_working_on(site));
}

TEST_CASE("[Stage][RtsAi] Soldiers wait until there are enough idle ones and then attack move together") {
	AiRig rig;
	rig.ai->set_wave_size(4);
	rig.ai->set_attack_point(Vector3(20, 0, 0));
	Vector<RtsUnit3D *> soldiers;
	for (int i = 0; i < 3; i++) {
		soldiers.push_back(rig.spawn(make_fighter(), 0, Vector3(0, 0, float(i))));
	}
	rig.ai->think();
	for (RtsUnit3D *soldier : soldiers) {
		CHECK(soldier->get_order_count() == 0);
	}

	soldiers.push_back(rig.spawn(make_fighter(), 0, Vector3(0, 0, 3)));
	rig.ai->think();
	for (RtsUnit3D *soldier : soldiers) {
		CHECK(soldier->get_order_count() == 1);
	}
	rig.run(1.0f);
	for (const RtsUnit3D *soldier : soldiers) {
		CHECK(soldier->get_global_position().x > 3.0f);
	}
}

// The team gets a hall, a few workers, gold to mine and a build order. The other team is a single structure that never
// shoots. The controller has to expand, raise a barracks, make an army and win without a single order from the test.
TEST_CASE("[Stage][RtsAi] An opponent left alone builds an economy and an army and destroys a team that does nothing") {
	AiRig rig;
	give_gold(rig, 100.0f);
	Ref<RtsUnitDefinition> worker = make_paid_worker();
	Ref<RtsUnitDefinition> hall = make_store("gold");
	hall->set_produces(order_of(worker));
	Ref<RtsUnitDefinition> barracks = make_barracks(make_product("soldier", 10.0f, 3.0f));
	barracks->set_construction_time(5.0f);
	Dictionary cost;
	cost["gold"] = 40.0f;
	barracks->set_cost(cost);
	Ref<RtsUnitDefinition> dummy = make_store("gold");

	rig.spawn(hall, 0, Vector3(-30, 0, 0));
	rig.spawn(worker, 0, Vector3(-30, 0, 6));
	rig.spawn(worker, 0, Vector3(-30, 0, -6));
	make_node(rig, "gold", 5000.0f, Vector3(-22, 0, 0));
	RtsUnit3D *target = rig.spawn(dummy, 1, Vector3(30, 0, 0));
	rig.ai->set_worker_target(3);
	rig.ai->set_wave_size(4);
	rig.ai->set_attack_point(Vector3(30, 0, 0));
	rig.ai->set_build_order(order_of(barracks));

	for (int second = 0; second < 300 && rig.match->get_unit_count(1) > 0; second++) {
		rig.play(1.0f);
	}

	CHECK(rig.match->get_unit_count(0, "worker") == 3);
	CHECK(rig.match->get_unit_count(0, "barracks") == 1);
	CHECK(rig.match->get_unit_count(0, "soldier") >= 4);
	CHECK_FALSE(target->is_alive());
	CHECK(rig.match->is_team_defeated(1));
	CHECK_FALSE(rig.match->is_team_defeated(0));
}

} // namespace TestRtsAi
