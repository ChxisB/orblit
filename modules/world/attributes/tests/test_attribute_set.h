/**************************************************************************/
/*  test_attribute_set.h                                                  */

#pragma once

#include "../attribute_set.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestAttributeSet {

static Ref<AttributeDefinition> make_definition(const char *in_name_arg, float in_base, bool in_pool = false) {
	Ref<AttributeDefinition> definition;
	definition.instantiate();
	definition->set_attribute_name(in_name_arg);
	definition->set_base_value(in_base);
	definition->set_pool(in_pool);
	return definition;
}

static TypedArray<AttributeDefinition> make_definitions() {
	TypedArray<AttributeDefinition> definitions;
	definitions.push_back(make_definition("health", 100, true));
	definitions.push_back(make_definition("speed", 5));
	return definitions;
}

TEST_CASE("[AttributeSet] Definitions become attributes") {
	AttributeSet *set = heap_new(AttributeSet);
	set->set_definitions(make_definitions());

	CHECK(set->has_attribute("health"));
	CHECK(set->has_attribute("speed"));
	CHECK_FALSE(set->has_attribute("mana"));
	CHECK(set->get_value("speed") == doctest::Approx(5));
	CHECK(set->get_current("health") == doctest::Approx(100));
	heap_delete(set);
}

TEST_CASE("[AttributeSet] A bad definition is skipped and the warning list says so") {
	AttributeSet *set = heap_new(AttributeSet);
	TypedArray<AttributeDefinition> definitions = make_definitions();
	definitions.push_back(make_definition("speed", 9));
	MUTE_ERROR_PRINTING;
	set->set_definitions(definitions);
	UNMUTE_ERROR_PRINTING;

	CHECK(set->get_value("speed") == doctest::Approx(5));
	CHECK(set->get_configuration_warnings().size() == 1);
	heap_delete(set);
}

TEST_CASE("[AttributeSet] Adding an attribute at run time appends its definition") {
	AttributeSet *set = heap_new(AttributeSet);
	set->add_attribute(make_definition("mana", 30, true));
	CHECK(set->has_attribute("mana"));
	CHECK(set->get_definitions().size() == 1);
	heap_delete(set);
}

TEST_CASE("[AttributeSet] An unknown attribute reads zero and prints an error") {
	AttributeSet *set = heap_new(AttributeSet);
	MUTE_ERROR_PRINTING;
	CHECK(set->get_value("ghost") == doctest::Approx(0));
	UNMUTE_ERROR_PRINTING;
	heap_delete(set);
}

TEST_CASE("[AttributeSet] A modifier sends value_changed with the old and new value") {
	AttributeSet *set = heap_new(AttributeSet);
	set->set_definitions(make_definitions());
	SIGNAL_WATCH(set, "value_changed");

	set->add_modifier("speed", "boots", AttributeSet::MODIFIER_FLAT, 3);

	Array args;
	args.push_back(StringName("speed"));
	args.push_back(5.0f);
	args.push_back(8.0f);
	Array expected;
	expected.push_back(args);
	SIGNAL_CHECK("value_changed", expected);
	SIGNAL_UNWATCH(set, "value_changed");
	heap_delete(set);
}

TEST_CASE("[AttributeSet] Hitting zero sends current_changed then depleted") {
	AttributeSet *set = heap_new(AttributeSet);
	set->set_definitions(make_definitions());
	SIGNAL_WATCH(set, "current_changed");
	SIGNAL_WATCH(set, "depleted");

	set->change_current("health", -30);
	SIGNAL_CHECK_FALSE("depleted");
	set->change_current("health", -500);

	Array depleted_args;
	depleted_args.push_back(StringName("health"));
	Array expected;
	expected.push_back(depleted_args);
	SIGNAL_CHECK("depleted", expected);
	CHECK(set->get_current("health") == doctest::Approx(0));
	SIGNAL_UNWATCH(set, "current_changed");
	SIGNAL_UNWATCH(set, "depleted");
	heap_delete(set);
}

TEST_CASE("[AttributeSet] A timed modifier turns stepping on and removing it turns stepping off") {
	AttributeSet *set = heap_new(AttributeSet);
	set->set_definitions(make_definitions());
	CHECK_FALSE(set->is_step_enabled());

	set->add_modifier("speed", "haste", AttributeSet::MODIFIER_PERCENT, 0.5f, 4.0f);
	CHECK(set->is_step_enabled());
	CHECK(set->has_modifier("speed", "haste", AttributeSet::MODIFIER_PERCENT));

	set->remove_modifiers("haste");
	CHECK_FALSE(set->is_step_enabled());
	CHECK(set->get_value("speed") == doctest::Approx(5));
	heap_delete(set);
}

TEST_CASE("[AttributeSet] A permanent modifier leaves stepping off") {
	AttributeSet *set = heap_new(AttributeSet);
	set->set_definitions(make_definitions());
	set->add_modifier("speed", "boots", AttributeSet::MODIFIER_FLAT, 2);
	CHECK_FALSE(set->is_step_enabled());
	CHECK(set->get_value("speed") == doctest::Approx(7));
	heap_delete(set);
}

} // namespace TestAttributeSet
