/**************************************************************************/
/*  test_stage_rules.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_rules)

#ifdef TOOLS_ENABLED

#include "core/object/callable_mp.h"
#include "editor/scene/stage_rules.h"
#include "scene/stage/entity.h"
#include "scene/stage/timer.h"

namespace TestStageRules {

TEST_CASE("[Editor][StageRules] Only a word with a colon names a filter") {
	CHECK(stage_rules::parse_filter_term("camera").parameter.is_empty());

	const stage_rules::FilterTerm term = stage_rules::parse_filter_term("type:camera");
	CHECK(term.parameter == "type");
	CHECK(term.argument == "camera");

	const stage_rules::FilterTerm unfinished = stage_rules::parse_filter_term("group:");
	CHECK(unfinished.parameter == "group");
	CHECK(unfinished.argument.is_empty());
}

TEST_CASE("[Editor][StageRules] A class term matches the class chain below Entity") {
	Timer *timer = heap_new(Timer);
	Entity *plain = heap_new(Entity);

	CHECK(stage_rules::matches_class_term(timer, "tim"));
	CHECK_FALSE(stage_rules::matches_class_term(timer, "camera"));
	CHECK(stage_rules::matches_class_term(plain, ""));
	CHECK_FALSE(stage_rules::matches_class_term(plain, "entity"));
	CHECK_FALSE(stage_rules::has_script_path(plain, "res://missing.os"));

	heap_delete(plain);
	heap_delete(timer);
}

TEST_CASE("[Editor][StageRules] A group term only sees saved groups") {
	Entity *entity = heap_new(Entity);
	entity->add_to_group("runtime_only");
	CHECK_FALSE(stage_rules::matches_group_term(entity, ""));
	CHECK_FALSE(stage_rules::matches_group_term(entity, "runtime"));

	entity->add_to_group("Enemies", true);
	CHECK(stage_rules::matches_group_term(entity, ""));
	CHECK(stage_rules::matches_group_term(entity, "enem"));
	CHECK_FALSE(stage_rules::matches_group_term(entity, "runtime"));

	heap_delete(entity);
}

TEST_CASE("[Editor][StageRules] The warning icon counts up to four") {
	CHECK(stage_rules::warning_icon_name(1) == StringName("NodeWarning"));
	CHECK(stage_rules::warning_icon_name(2) == StringName("NodeWarnings2"));
	CHECK(stage_rules::warning_icon_name(3) == StringName("NodeWarnings3"));
	CHECK(stage_rules::warning_icon_name(9) == StringName("NodeWarnings4Plus"));
}

TEST_CASE("[Editor][StageRules] Warnings are listed with bullets") {
	CHECK(stage_rules::warning_tooltip_list({ "first\nmore" }) == String(U"\n•  first\n    more"));
	CHECK(stage_rules::warning_tooltip_list({ "first", "second" }) == String(U"\n\n•  first\n\n•  second"));
	CHECK(stage_rules::warning_dialog_text({ "first" }) == String(U"•  first"));
	// The wrap leaves two blank lines between warnings. The dialog has always shown them.
	CHECK(stage_rules::warning_dialog_text({ "first", "second" }) == String(U"•  first\n\n\n•  second"));
	CHECK(stage_rules::wrapped_description("short") == "\n\nshort");
}

TEST_CASE("[Editor][StageRules] The link button follows signals and groups") {
	Entity *entity = heap_new(Entity);
	Entity *listener = heap_new(Entity);

	CHECK(stage_rules::summarize_links(entity).tooltip.is_empty());

	entity->add_to_group("enemies", true);
	stage_rules::LinkSummary summary = stage_rules::summarize_links(entity);
	CHECK(summary.opens_groups);
	CHECK(summary.icon == StringName("Groups"));
	CHECK(summary.tooltip == String(U"Node is in this group:\n•  enemies\nClick to show groups dock."));

	entity->connect("renamed", member_callable(listener, &Entity::queue_destroy), Object::CONNECT_PERSIST);
	summary = stage_rules::summarize_links(entity);
	CHECK_FALSE(summary.opens_groups);
	CHECK(summary.icon == StringName("SignalsAndGroups"));
	CHECK(summary.tooltip == String(U"Node has one connection.\nNode is in this group:\n•  enemies\nClick to show signals dock."));

	entity->remove_from_group("enemies");
	summary = stage_rules::summarize_links(entity);
	CHECK(summary.icon == StringName("Signals"));
	CHECK(summary.tooltip == "Node has one connection.\nClick to show signals dock.");

	heap_delete(listener);
	heap_delete(entity);
}

} // namespace TestStageRules

#endif // TOOLS_ENABLED
