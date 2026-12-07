/**************************************************************************/
/*  test_rts_definition.h                                                 */

#pragma once

#include "../rts_unit_definition.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestRtsDefinition {

static Ref<RtsUnitDefinition> make_definition(const StringName &in_name_arg) {
	Ref<RtsUnitDefinition> definition;
	definition.instantiate();
	definition->set_unit_name(in_name_arg);
	return definition;
}

TEST_CASE("[RtsDefinition] A definition with no footprint is a unit") {
	Ref<RtsUnitDefinition> definition = make_definition("worker");
	CHECK_FALSE(definition->is_structure());
	definition->set_footprint(Vector2i(3, 0));
	CHECK_FALSE(definition->is_structure());
	definition->set_footprint(Vector2i(3, 2));
	CHECK(definition->is_structure());
}

TEST_CASE("[RtsDefinition] Setters hold values in range") {
	Ref<RtsUnitDefinition> definition = make_definition("tank");
	definition->set_move_speed(-3.0f);
	definition->set_radius(0.0f);
	definition->set_max_health(0.0f);
	definition->set_attack_cooldown(0.0f);
	definition->set_build_time(-1.0f);
	definition->set_footprint(Vector2i(-4, 99));
	CHECK(definition->get_move_speed() == 0.0f);
	CHECK(definition->get_radius() > 0.0f);
	CHECK(definition->get_max_health() >= 1.0f);
	CHECK(definition->get_attack_cooldown() > 0.0f);
	CHECK(definition->get_build_time() == 0.0f);
	CHECK(definition->get_footprint() == Vector2i(0, 16));
}

TEST_CASE("[RtsDefinition] The cost list keeps only named amounts above zero") {
	Ref<RtsUnitDefinition> definition = make_definition("tank");
	Dictionary cost;
	cost["gold"] = 50;
	cost[StringName("wood")] = 12.5f;
	cost["stone"] = 0;
	cost["iron"] = -4.0f;
	cost["food"] = "lots";
	cost[7] = 3.0f;
	definition->set_cost(cost);
	const RtsCost amounts = definition->get_cost_amounts();
	CHECK(amounts.size() == 2);
	float total = 0.0f;
	for (const RtsAmount &amount : amounts) {
		total += amount.amount;
	}
	CHECK(Math::is_equal_approx(total, 62.5f));
}

TEST_CASE("[RtsDefinition] An empty produces slot is skipped") {
	Ref<RtsUnitDefinition> barracks = make_definition("barracks");
	TypedArray<RtsUnitDefinition> produces;
	produces.push_back(make_definition("soldier"));
	produces.push_back(Ref<RtsUnitDefinition>());
	barracks->set_produces(produces);
	const LocalVector<Ref<RtsUnitDefinition>> products = barracks->get_products();
	CHECK(products.size() == 1);
	CHECK(products[0]->get_unit_name() == StringName("soldier"));
}

TEST_CASE("[RtsDefinition] A definition round trips through a text resource") {
	Ref<RtsUnitDefinition> barracks = make_definition("barracks");
	barracks->set_footprint(Vector2i(3, 3));
	barracks->set_build_time(25.0f);
	Dictionary cost;
	cost["wood"] = 150;
	barracks->set_cost(cost);
	PackedStringArray needs;
	needs.push_back("town_hall");
	barracks->set_needs(needs);
	Ref<RtsUnitDefinition> soldier = make_definition("soldier");
	soldier->set_attack_range(1.5f);
	soldier->set_attack_damage(7.0f);
	TypedArray<RtsUnitDefinition> produces;
	produces.push_back(soldier);
	barracks->set_produces(produces);

	const String path = TestUtils::get_temp_path("barracks.ores");
	REQUIRE(ResourceSaver::save(barracks, path) == OK);
	Ref<RtsUnitDefinition> loaded = ResourceLoader::load(path, "", ResourceLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_unit_name() == StringName("barracks"));
	CHECK(loaded->get_footprint() == Vector2i(3, 3));
	CHECK(loaded->get_build_time() == 25.0f);
	CHECK(loaded->get_needs() == needs);
	CHECK(loaded->get_cost_amounts().size() == 1);
	const LocalVector<Ref<RtsUnitDefinition>> products = loaded->get_products();
	REQUIRE(products.size() == 1);
	CHECK(products[0]->get_unit_name() == StringName("soldier"));
	CHECK(products[0]->get_attack_damage() == 7.0f);
}

} // namespace TestRtsDefinition
