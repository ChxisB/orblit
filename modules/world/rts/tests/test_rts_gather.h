/**************************************************************************/
/*  test_rts_gather.h                                                     */

#pragma once

#include "../rts_resource_node_3d.h"
#include "test_rts_unit.h"

namespace TestRtsGather {

using TestRtsUnit::make_fighter;
using TestRtsUnit::make_peasant;
using TestRtsUnit::make_tower;
using TestRtsUnit::Rig;

static Ref<RtsUnitDefinition> make_worker(float in_rate = 5.0f, float in_capacity = 10.0f) {
	Ref<RtsUnitDefinition> definition = make_peasant();
	definition->set_unit_name("worker");
	definition->set_gather_rate(in_rate);
	definition->set_carry_capacity(in_capacity);
	return definition;
}

static Ref<RtsUnitDefinition> make_store(const String &in_resource) {
	Ref<RtsUnitDefinition> definition = make_tower();
	definition->set_unit_name("store");
	definition->set_attack_range(0.0f);
	definition->set_attack_damage(0.0f);
	PackedStringArray accepts;
	accepts.push_back(in_resource);
	definition->set_accepts(accepts);
	return definition;
}

static RtsResourceNode3D *make_node(Rig &out_rig, const String &in_resource, float in_amount, const Vector3 &in_position) {
	RtsResourceNode3D *node = heap_new(RtsResourceNode3D);
	node->set_resource(in_resource);
	node->set_amount(in_amount);
	out_rig.match->add_child(node);
	node->set_global_position(in_position);
	return node;
}

TEST_CASE("[Stage][RtsGather] A worker fills up, carries the load to a drop off and goes back for more") {
	Rig rig;
	rig.spawn(make_store("gold"), 0, Vector3());
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(12, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3(4, 0, 0));
	worker->gather(node);
	CHECK(worker->get_order_count() == 1);

	rig.run(1.0f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(0.0f));
	CHECK(worker->get_global_position().x > 4.0f);

	for (int i = 0; i < 100 && rig.match->get_amount(0, "gold") == 0.0f; i++) {
		rig.run(0.1f);
	}
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(10.0f));
	CHECK(node->get_amount() == doctest::Approx(90.0f));
	CHECK(worker->get_carried_amount() == doctest::Approx(0.0f));
	CHECK(worker->get_order_count() == 1);

	rig.run(8.0f);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(20.0f));
}

TEST_CASE("[Stage][RtsGather] A worker stops at the carry cap and a smaller cap fills sooner") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(3, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(5.0f, 4.0f), 0, Vector3());
	worker->gather(node);
	rig.run(3.0f);
	CHECK(worker->get_carried_resource() == "gold");
	CHECK(worker->get_carried_amount() == doctest::Approx(4.0f));
	CHECK(node->get_amount() == doctest::Approx(96.0f));
}

TEST_CASE("[Stage][RtsGather] A node that runs dry ends the order after the last load is paid in") {
	Rig rig;
	rig.spawn(make_store("gold"), 0, Vector3());
	RtsResourceNode3D *node = make_node(rig, "gold", 15.0f, Vector3(8, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3(4, 0, 0));
	SIGNAL_WATCH(node, "depleted");
	worker->gather(node);
	rig.run(20.0f);
	CHECK(node->is_depleted());
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(15.0f));
	CHECK(worker->get_carried_amount() == doctest::Approx(0.0f));
	CHECK(worker->get_order_count() == 0);
	Array emits;
	emits.push_back(Array());
	SIGNAL_CHECK("depleted", emits);
	SIGNAL_UNWATCH(node, "depleted");
}

TEST_CASE("[Stage][RtsGather] A worker with a load and no drop off says so and keeps the load") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(3, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3());
	SIGNAL_WATCH(worker, "gather_blocked");
	worker->gather(node);
	rig.run(5.0f);
	Array emits;
	emits.push_back(Array());
	SIGNAL_CHECK("gather_blocked", emits);
	SIGNAL_UNWATCH(worker, "gather_blocked");
	CHECK(worker->get_order_count() == 0);
	CHECK(worker->get_carried_amount() == doctest::Approx(10.0f));
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][RtsGather] A drop off that takes another resource does not count") {
	Rig rig;
	rig.spawn(make_store("wood"), 0, Vector3());
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(6, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3(4, 0, 0));
	SIGNAL_WATCH(worker, "gather_blocked");
	worker->gather(node);
	rig.run(6.0f);
	Array emits;
	emits.push_back(Array());
	SIGNAL_CHECK("gather_blocked", emits);
	SIGNAL_UNWATCH(worker, "gather_blocked");
}

TEST_CASE("[Stage][RtsGather] A worker that starts on another resource drops the load it held") {
	Rig rig;
	RtsResourceNode3D *wood = make_node(rig, "wood", 4.0f, Vector3(3, 0, 0));
	RtsResourceNode3D *gold = make_node(rig, "gold", 100.0f, Vector3(-3, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3());
	worker->gather(wood);
	rig.run(3.0f);
	CHECK(worker->get_carried_resource() == "wood");
	CHECK(worker->get_carried_amount() == doctest::Approx(4.0f));

	worker->gather(gold);
	rig.run(3.0f);
	CHECK(worker->get_carried_resource() == "gold");
	CHECK(worker->get_carried_amount() == doctest::Approx(10.0f));
}

TEST_CASE("[Stage][RtsGather] Only a worker can gather, and an empty node is not worth a trip") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(3, 0, 0));
	RtsResourceNode3D *empty = make_node(rig, "gold", 0.0f, Vector3(-3, 0, 0));
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3());
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3());
	soldier->gather(node);
	CHECK(soldier->get_order_count() == 0);
	worker->gather(empty);
	CHECK(worker->get_order_count() == 0);
	worker->gather(node);
	worker->gather(node, true);
	CHECK(worker->get_order_count() == 2);

	ErrorDetector detector;
	worker->gather(nullptr);
	CHECK(detector.has_error);
}

TEST_CASE("[Stage][RtsGather] The nearest drop off is the closest living one of the team that takes the resource") {
	Rig rig;
	RtsUnit3D *near_store = rig.spawn(make_store("gold"), 0, Vector3(6, 0, 0));
	RtsUnit3D *far_store = rig.spawn(make_store("gold"), 0, Vector3(20, 0, 0));
	rig.spawn(make_store("gold"), 1, Vector3(1, 0, 0));
	rig.spawn(make_store("wood"), 0, Vector3(2, 0, 0));
	CHECK(rig.match->get_nearest_drop_off(0, "gold", Vector3()) == near_store);
	CHECK(rig.match->get_nearest_drop_off(0, "wood", Vector3(40, 0, 0)) != far_store);
	CHECK(rig.match->get_nearest_drop_off(0, "stone", Vector3()) == nullptr);
	near_store->take_damage(1000.0f);
	CHECK(rig.match->get_nearest_drop_off(0, "gold", Vector3()) == far_store);
}

TEST_CASE("[Stage][RtsGather] A node is found by its edge, not its center, and a spent node is skipped") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(5, 0, 0));
	CHECK(RtsResourceNode3D::find_near(rig.match, Vector3(4.5f, 0, 0), 0.0f) == node);
	CHECK(RtsResourceNode3D::find_near(rig.match, Vector3(3.5f, 0, 0), 0.0f) == nullptr);
	CHECK(RtsResourceNode3D::find_near(rig.match, Vector3(3.5f, 0, 0), 0.5f) == node);
	node->remove(1000.0f);
	CHECK(node->get_amount() == doctest::Approx(0.0f));
	CHECK(RtsResourceNode3D::find_near(rig.match, Vector3(5, 0, 0), 1.0f) == nullptr);
}

TEST_CASE("[Stage][RtsGather] Taking from a node ignores bad amounts and never goes below zero") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 10.0f, Vector3());
	node->remove(NAN);
	node->remove(-3.0f);
	CHECK(node->get_amount() == doctest::Approx(10.0f));
	node->remove(4.0f);
	CHECK(node->get_amount() == doctest::Approx(6.0f));
	node->set_amount(NAN);
	CHECK(node->is_depleted());
}

} // namespace TestRtsGather
