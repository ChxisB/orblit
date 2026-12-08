/**************************************************************************/
/*  test_rts_construction.h                                               */

#pragma once

#include "../rts_construction.h"
#include "test_rts_production.h"

namespace TestRtsConstruction {

using RtsConstruction::Action;
using RtsConstruction::View;
using TestRtsProduction::make_barracks;
using TestRtsProduction::make_product;
using TestRtsUnit::make_fighter;
using TestRtsUnit::make_peasant;
using TestRtsUnit::Rig;

static Ref<RtsUnitDefinition> make_builder(float in_build_rate = 1.0f, float in_repair_rate = 0.0f) {
	Ref<RtsUnitDefinition> definition = make_peasant();
	definition->set_unit_name("builder");
	definition->set_build_rate(in_build_rate);
	definition->set_repair_rate(in_repair_rate);
	return definition;
}

// A barracks that takes in_time builder seconds to raise.
static Ref<RtsUnitDefinition> make_site(float in_time) {
	Ref<RtsUnitDefinition> definition = make_barracks(make_product("grunt", 10.0f, 1.0f));
	definition->set_construction_time(in_time);
	return definition;
}

// A builder that stands right beside the site, so a test can count work without counting the walk.
static RtsUnit3D *spawn_beside(Rig &out_rig, const RtsUnit3D *in_site, float in_slide = 0.0f) {
	const Vector3 offset(-(in_site->get_extent() + 0.5f), 0.0f, in_slide);
	return out_rig.spawn(make_builder(), 0, in_site->get_global_position() + offset);
}

TEST_CASE("[RtsConstruction] A builder with nothing to do is finished, and one out of reach walks first") {
	View view;
	CHECK(RtsConstruction::decide(view) == Action::FINISH);
	view.in_reach = true;
	CHECK(RtsConstruction::decide(view) == Action::FINISH);

	view.needs_building = true;
	view.in_reach = false;
	CHECK(RtsConstruction::decide(view) == Action::GO_TO_SITE);
	view.in_reach = true;
	CHECK(RtsConstruction::decide(view) == Action::BUILD);

	view.needs_building = false;
	view.needs_repair = true;
	CHECK(RtsConstruction::decide(view) == Action::REPAIR);
	view.in_reach = false;
	CHECK(RtsConstruction::decide(view) == Action::GO_TO_SITE);
}

TEST_CASE("[RtsConstruction] Work is a share of the construction time and a bad number adds nothing") {
	CHECK(RtsConstruction::get_progress_gain(1.0f, 4.0f) == doctest::Approx(0.25f));
	CHECK(RtsConstruction::get_progress_gain(8.0f, 4.0f) == doctest::Approx(2.0f));
	CHECK(RtsConstruction::get_progress_gain(0.1f, 0.0f) == doctest::Approx(1.0f));
	CHECK(RtsConstruction::get_progress_gain(0.0f, 4.0f) == doctest::Approx(0.0f));
	CHECK(RtsConstruction::get_progress_gain(-1.0f, 4.0f) == doctest::Approx(0.0f));
	CHECK(RtsConstruction::get_progress_gain(Math::NaN, 4.0f) == doctest::Approx(0.0f));
	CHECK(RtsConstruction::get_progress_gain(1.0f, Math::INF) == doctest::Approx(0.0f));
}

TEST_CASE("[RtsConstruction] Only a unit that can move and has a rate counts as a builder, and bad rates clamp to zero") {
	Ref<RtsUnitDefinition> definition = make_peasant();
	CHECK_FALSE(definition->can_build());
	definition->set_repair_rate(2.0f);
	CHECK(definition->can_build());
	definition->set_repair_rate(0.0f);
	definition->set_build_rate(1.0f);
	CHECK(definition->can_build());
	definition->set_move_speed(0.0f);
	CHECK_FALSE(definition->can_build());

	definition->set_build_rate(-3.0f);
	CHECK(definition->get_build_rate() == doctest::Approx(0.0f));
	definition->set_repair_rate(Math::NaN);
	CHECK(definition->get_repair_rate() == doctest::Approx(0.0f));
	definition->set_construction_time(-1.0f);
	CHECK(definition->get_construction_time() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][RtsConstruction] A structure with no construction time stands finished the moment it is placed") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(0.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	CHECK(site->is_complete());
	CHECK(site->get_construction_progress() == doctest::Approx(1.0f));
	CHECK_FALSE(site->needs_work());
}

TEST_CASE("[Stage][RtsConstruction] An unfinished structure does nothing until it is built") {
	Rig rig;
	rig.match->deposit(0, "gold", 100.0f);
	Ref<RtsUnitDefinition> shop = make_barracks(make_product("grunt", 10.0f, 1.0f));
	shop->set_construction_time(5.0f);
	shop->set_accepts(PackedStringArray({ "gold" }));
	RtsUnit3D *site = rig.match->place_structure(shop, 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	CHECK_FALSE(site->is_complete());
	CHECK(site->get_construction_progress() == doctest::Approx(0.0f));
	CHECK(site->needs_work());
	CHECK_FALSE(site->can_queue(0));
	CHECK(rig.match->get_nearest_drop_off(0, "gold", Vector3()) == nullptr);

	rig.run(1.0f);
	CHECK(site->get_construction_progress() == doctest::Approx(0.0f));

	site->add_work(5.0f);
	CHECK(site->is_complete());
	CHECK(site->can_queue(0));
	CHECK(rig.match->get_nearest_drop_off(0, "gold", Vector3()) == site);
}

TEST_CASE("[Stage][RtsConstruction] A structure that is not finished does not meet the needs of another") {
	Rig rig;
	Ref<RtsUnitDefinition> forge = make_site(5.0f);
	forge->set_unit_name("forge");
	Ref<RtsUnitDefinition> tower = make_peasant();
	tower->set_unit_name("keep");
	tower->set_needs(PackedStringArray({ "forge" }));
	CHECK_FALSE(rig.match->has_requirements(0, tower));

	RtsUnit3D *site = rig.match->place_structure(forge, 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	CHECK_FALSE(rig.match->has_requirements(0, tower));
	site->add_work(5.0f);
	CHECK(rig.match->has_requirements(0, tower));
}

static Array finished_once() {
	Array emits;
	emits.push_back(Array());
	return emits;
}

static float get_progress_after(int in_builders, float in_seconds) {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(20.0f), 0, Vector3(10, 0, 0));
	for (int i = 0; i < in_builders; i++) {
		spawn_beside(rig, site, 0.1f * i)->work_on(site);
	}
	rig.run(in_seconds);
	return site->get_construction_progress();
}

TEST_CASE("[Stage][RtsConstruction] A builder walks to a new structure, raises it over its time and says when it stands") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(10.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(-4, 0, 0));
	SIGNAL_WATCH(site, "construction_finished");
	builder->work_on(site);
	CHECK(builder->is_working_on(site));

	rig.run(2.0f);
	CHECK(builder->get_global_position().x > -4.0f);
	CHECK(site->get_construction_progress() == doctest::Approx(0.0f));

	rig.run(3.0f);
	const float partway = site->get_construction_progress();
	CHECK(partway > 0.0f);
	CHECK(partway < 1.0f);
	rig.run(1.0f);
	CHECK(site->get_construction_progress() == doctest::Approx(partway + 0.1f).epsilon(0.05));

	rig.run(10.0f);
	CHECK(site->is_complete());
	CHECK(builder->get_order_count() == 0);
	SIGNAL_CHECK("construction_finished", finished_once());
	SIGNAL_UNWATCH(site, "construction_finished");
}

TEST_CASE("[Stage][RtsConstruction] Two builders raise a structure twice as fast as one") {
	const float one = get_progress_after(1, 4.0f);
	const float two = get_progress_after(2, 4.0f);
	CHECK(one == doctest::Approx(4.0f / 20.0f).epsilon(0.05));
	CHECK(two == doctest::Approx(2.0f * one).epsilon(0.05));
}

TEST_CASE("[Stage][RtsConstruction] A builder chains orders and raises one structure after the other") {
	Rig rig;
	RtsUnit3D *first = rig.match->place_structure(make_site(2.0f), 0, Vector3(8, 0, 0));
	RtsUnit3D *second = rig.match->place_structure(make_site(2.0f), 0, Vector3(-8, 0, 0));
	REQUIRE(first != nullptr);
	REQUIRE(second != nullptr);
	RtsUnit3D *builder = spawn_beside(rig, first);
	builder->work_on(first);
	builder->work_on(second, true);
	CHECK(builder->get_order_count() == 2);

	rig.run(30.0f);
	CHECK(first->is_complete());
	CHECK(second->is_complete());
	CHECK(builder->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsConstruction] A builder with a repair rate mends a hurt structure and then stops") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(0.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	site->take_damage(50.0f);
	CHECK(site->needs_work());
	RtsUnit3D *builder = rig.spawn(make_builder(1.0f, 10.0f), 0, site->get_global_position() + Vector3(-1.5f, 0, 0));
	builder->work_on(site);

	rig.run(2.0f);
	CHECK(site->get_health() == doctest::Approx(70.0f).epsilon(0.05));
	rig.run(5.0f);
	CHECK(site->get_health() == doctest::Approx(100.0f));
	CHECK_FALSE(site->needs_work());
	CHECK(builder->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsConstruction] A builder with no repair rate leaves a hurt structure alone") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(0.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	site->take_damage(50.0f);
	RtsUnit3D *builder = spawn_beside(rig, site);
	builder->work_on(site);
	rig.run(2.0f);
	CHECK(site->get_health() == doctest::Approx(50.0f));
	CHECK(builder->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsConstruction] Only a builder takes the order, and only for a structure of its own team") {
	Rig rig;
	RtsUnit3D *mine = rig.match->place_structure(make_site(5.0f), 0, Vector3(10, 0, 0));
	RtsUnit3D *theirs = rig.match->place_structure(make_site(5.0f), 1, Vector3(-10, 0, 0));
	REQUIRE(mine != nullptr);
	REQUIRE(theirs != nullptr);
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3());
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3());

	soldier->work_on(mine);
	CHECK(soldier->get_order_count() == 0);
	builder->work_on(theirs);
	CHECK(builder->get_order_count() == 0);
	builder->work_on(mine);
	CHECK(builder->get_order_count() == 1);

	ErrorDetector errors;
	builder->work_on(nullptr);
	CHECK(errors.has_error);
}

TEST_CASE("[Stage][RtsConstruction] A finished structure that is not hurt gets no order") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(0.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	RtsUnit3D *builder = rig.spawn(make_builder(1.0f, 5.0f), 0, Vector3());
	builder->work_on(site);
	CHECK(builder->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsConstruction] A builder drops the order when its structure is destroyed") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(10.0f), 0, Vector3(10, 0, 0));
	REQUIRE(site != nullptr);
	RtsUnit3D *builder = spawn_beside(rig, site);
	builder->work_on(site);
	rig.run(0.5f);
	site->take_damage(1000.0f);
	rig.run(0.5f);
	CHECK(builder->get_order_count() == 0);
}

} // namespace TestRtsConstruction
