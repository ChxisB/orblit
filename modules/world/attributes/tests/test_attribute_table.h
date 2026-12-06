/**************************************************************************/
/*  test_attribute_table.h                                                */

#pragma once

#include "../attribute_table.h"

#include "tests/test_macros.h"

namespace TestAttributeTable {

static AttributeTable::Spec make_spec(const char *in_name_arg, float in_base, bool in_pool = false) {
	AttributeTable::Spec spec;
	spec.name = in_name_arg;
	spec.base = in_base;
	spec.is_pool = in_pool;
	return spec;
}

static AttributeTable::Modifier make_modifier(const char *in_source, AttributeTable::ModifierKind in_kind, float in_amount, float in_duration = 0.0f) {
	AttributeTable::Modifier modifier;
	modifier.source = in_source;
	modifier.kind = in_kind;
	modifier.amount = in_amount;
	modifier.timed = in_duration > 0.0f;
	modifier.remaining = in_duration;
	return modifier;
}

TEST_CASE("[AttributeTable] An empty name, a taken name and an empty range are refused") {
	AttributeTable table;
	CHECK(table.add(make_spec("", 1)) == -1);
	CHECK(table.add(make_spec("speed", 1)) == 0);
	CHECK(table.add(make_spec("speed", 2)) == -1);

	AttributeTable::Spec inverted = make_spec("luck", 1);
	inverted.minimum = 5;
	inverted.maximum = 2;
	CHECK(table.add(inverted) == -1);
	CHECK(table.get_count() == 1);
}

TEST_CASE("[AttributeTable] The base value is kept inside the range") {
	AttributeTable table;
	AttributeTable::Spec spec = make_spec("armor", 50);
	spec.maximum = 20;
	const int armor = table.add(spec);
	CHECK(table.get_base(armor) == doctest::Approx(20));
	table.set_base(armor, -4);
	CHECK(table.get_base(armor) == doctest::Approx(0));
}

TEST_CASE("[AttributeTable] Flat modifiers add before percent modifiers scale") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	table.add_modifier(speed, make_modifier("haste", AttributeTable::MODIFIER_PERCENT, 0.5f));
	CHECK(table.get_value(speed) == doctest::Approx(22.5));
}

TEST_CASE("[AttributeTable] Percent modifiers add together and do not compound") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("haste", AttributeTable::MODIFIER_PERCENT, 0.5f));
	table.add_modifier(speed, make_modifier("potion", AttributeTable::MODIFIER_PERCENT, 0.5f));
	CHECK(table.get_value(speed) == doctest::Approx(20));
}

TEST_CASE("[AttributeTable] A percent penalty below minus one stops at zero scale") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("web", AttributeTable::MODIFIER_PERCENT, -3.0f));
	CHECK(table.get_value(speed) == doctest::Approx(0));
}

TEST_CASE("[AttributeTable] The newest set modifier wins and removing it restores the value") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("slow", AttributeTable::MODIFIER_SET, 2));
	table.add_modifier(speed, make_modifier("freeze", AttributeTable::MODIFIER_SET, 0));
	CHECK(table.get_value(speed) == doctest::Approx(0));
	table.remove_source("freeze");
	CHECK(table.get_value(speed) == doctest::Approx(2));
	table.remove_source("slow");
	CHECK(table.get_value(speed) == doctest::Approx(10));
}

TEST_CASE("[AttributeTable] The value is clamped to the range") {
	AttributeTable table;
	AttributeTable::Spec spec = make_spec("crit", 0.5f);
	spec.maximum = 1;
	const int crit = table.add(spec);
	table.add_modifier(crit, make_modifier("ring", AttributeTable::MODIFIER_FLAT, 4));
	CHECK(table.get_value(crit) == doctest::Approx(1));
}

TEST_CASE("[AttributeTable] A modifier with the same source and kind is replaced, not stacked") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	CHECK(table.get_value(speed) == doctest::Approx(15));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_PERCENT, 1));
	CHECK(table.get_value(speed) == doctest::Approx(30));
	CHECK(table.has_modifier(speed, "boots", AttributeTable::MODIFIER_FLAT));
	CHECK_FALSE(table.has_modifier(speed, "gloves", AttributeTable::MODIFIER_FLAT));
}

TEST_CASE("[AttributeTable] Removing a source clears it from every attribute") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	const int armor = table.add(make_spec("armor", 3));
	table.add_modifier(speed, make_modifier("cursed", AttributeTable::MODIFIER_FLAT, -4));
	table.add_modifier(armor, make_modifier("cursed", AttributeTable::MODIFIER_FLAT, -2));
	table.remove_source("cursed");
	CHECK(table.get_value(speed) == doctest::Approx(10));
	CHECK(table.get_value(armor) == doctest::Approx(3));
}

TEST_CASE("[AttributeTable] A change is queued only when the value moves") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("nothing", AttributeTable::MODIFIER_FLAT, 0));
	CHECK(table.get_changes().is_empty());

	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	REQUIRE(table.get_changes().size() == 1);
	CHECK(table.get_changes()[0].kind == AttributeTable::CHANGE_VALUE);
	CHECK(table.get_changes()[0].previous == doctest::Approx(10));
	CHECK(table.get_changes()[0].current == doctest::Approx(15));

	table.clear_changes();
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[AttributeTable] A stat reads its value as its current amount and ignores set_current") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.set_current(speed, 3);
	CHECK(table.get_current(speed) == doctest::Approx(10));
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[AttributeTable] A pool starts full and clamps its current amount") {
	AttributeTable table;
	const int health = table.add(make_spec("health", 100, true));
	CHECK(table.get_current(health) == doctest::Approx(100));
	table.set_current(health, 140);
	CHECK(table.get_current(health) == doctest::Approx(100));
	table.set_current(health, 60);
	CHECK(table.get_current(health) == doctest::Approx(60));
	table.set_current(health, -10);
	CHECK(table.get_current(health) == doctest::Approx(0));
}

TEST_CASE("[AttributeTable] A pool reports depleted once, when it reaches its minimum") {
	AttributeTable table;
	const int health = table.add(make_spec("health", 100, true));
	table.set_current(health, 40);
	table.clear_changes();

	table.set_current(health, 0);
	REQUIRE(table.get_changes().size() == 2);
	CHECK(table.get_changes()[0].kind == AttributeTable::CHANGE_CURRENT);
	CHECK(table.get_changes()[1].kind == AttributeTable::CHANGE_DEPLETED);

	table.clear_changes();
	table.set_current(health, -5);
	CHECK(table.get_changes().is_empty());
}

TEST_CASE("[AttributeTable] A lower maximum cuts the current amount and a higher one does not heal") {
	AttributeTable table;
	const int health = table.add(make_spec("health", 100, true));
	table.add_modifier(health, make_modifier("curse", AttributeTable::MODIFIER_FLAT, -40));
	CHECK(table.get_value(health) == doctest::Approx(60));
	CHECK(table.get_current(health) == doctest::Approx(60));

	table.remove_source("curse");
	CHECK(table.get_value(health) == doctest::Approx(100));
	CHECK(table.get_current(health) == doctest::Approx(60));
}

TEST_CASE("[AttributeTable] Regeneration fills a pool and stops at the maximum") {
	AttributeTable table;
	AttributeTable::Spec spec = make_spec("stamina", 10, true);
	spec.regeneration = 2;
	const int stamina = table.add(spec);
	CHECK_FALSE(table.needs_tick());

	table.set_current(stamina, 0);
	CHECK(table.needs_tick());
	table.tick(1.0);
	CHECK(table.get_current(stamina) == doctest::Approx(2));
	table.tick(10.0);
	CHECK(table.get_current(stamina) == doctest::Approx(10));
	CHECK_FALSE(table.needs_tick());
}

TEST_CASE("[AttributeTable] A negative rate drains a pool down to its minimum") {
	AttributeTable table;
	AttributeTable::Spec spec = make_spec("warmth", 10, true);
	spec.regeneration = -4;
	const int warmth = table.add(spec);
	CHECK(table.needs_tick());
	table.tick(1.0);
	CHECK(table.get_current(warmth) == doctest::Approx(6));
	table.tick(5.0);
	CHECK(table.get_current(warmth) == doctest::Approx(0));
	CHECK_FALSE(table.needs_tick());
}

TEST_CASE("[AttributeTable] A timed modifier ends when its time runs out") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("haste", AttributeTable::MODIFIER_PERCENT, 1, 2.0f));
	CHECK(table.needs_tick());
	CHECK(table.get_value(speed) == doctest::Approx(20));

	table.tick(1.5);
	CHECK(table.get_value(speed) == doctest::Approx(20));
	table.tick(1.0);
	CHECK(table.get_value(speed) == doctest::Approx(10));
	CHECK_FALSE(table.has_modifier(speed, "haste", AttributeTable::MODIFIER_PERCENT));
	CHECK_FALSE(table.needs_tick());
}

TEST_CASE("[AttributeTable] A permanent modifier never expires") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	table.tick(1000.0);
	CHECK(table.get_value(speed) == doctest::Approx(15));
	CHECK_FALSE(table.needs_tick());
}

TEST_CASE("[AttributeTable] Clear drops every attribute and queued change") {
	AttributeTable table;
	const int speed = table.add(make_spec("speed", 10));
	table.add_modifier(speed, make_modifier("boots", AttributeTable::MODIFIER_FLAT, 5));
	table.clear();
	CHECK(table.get_count() == 0);
	CHECK(table.find("speed") == -1);
	CHECK(table.get_changes().is_empty());
}

} // namespace TestAttributeTable
