/**************************************************************************/
/*  test_graph_names.h                                                    */

#pragma once

#include "../graph_names.h"
#include "../graph_step_catalogue.h"
#include "test_graph_document.h"

namespace TestGraphNames {

using TestGraphScriptRun::Graph;

constexpr const char *ACTION = "input/graph_names_jump";
constexpr const char *AUTOLOAD = "globals/GraphNamesHud";

bool is_sorted(const PackedStringArray &in_names) {
	for (int i = 1; i < in_names.size(); i++) {
		if (in_names[i] < in_names[i - 1]) {
			return false;
		}
	}
	return true;
}

TEST_CASE("[GraphScript] Project names list the input actions and autoloads the settings hold") {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set_setting(ACTION, Dictionary());
	settings->set_setting(AUTOLOAD, "*res://hud.oscn");

	const PackedStringArray actions = GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName());
	CHECK(actions.has("graph_names_jump"));
	CHECK(is_sorted(actions));
	CHECK(GraphNames::get_names(GraphNameSource::AUTOLOAD, StringName()).has("GraphNamesHud"));

	settings->set_setting(ACTION, Variant());
	settings->set_setting(AUTOLOAD, Variant());
	CHECK_FALSE(GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName()).has("graph_names_jump"));
	CHECK_FALSE(GraphNames::get_names(GraphNameSource::AUTOLOAD, StringName()).has("GraphNamesHud"));
}

TEST_CASE("[GraphScript] Group names list the global groups") {
	ProjectSettings::get_singleton()->add_global_group("graph_names_enemies", "");
	CHECK(GraphNames::get_names(GraphNameSource::GROUP, StringName()).has("graph_names_enemies"));
	ProjectSettings::get_singleton()->remove_global_group("graph_names_enemies");
	CHECK_FALSE(GraphNames::get_names(GraphNameSource::GROUP, StringName()).has("graph_names_enemies"));
}

TEST_CASE("[GraphScript] Engine names list singletons, classes and the members of a class") {
	CHECK(GraphNames::get_names(GraphNameSource::SINGLETON, StringName()).has("ProjectSettings"));
	const PackedStringArray classes = GraphNames::get_names(GraphNameSource::CLASS, StringName());
	CHECK(classes.has("Entity3D"));
	CHECK(is_sorted(classes));
	const PackedStringArray methods = GraphNames::get_names(GraphNameSource::METHOD, "Entity3D");
	CHECK(methods.has("add_child"));
	CHECK(methods.has("translate"));
	CHECK(is_sorted(methods));
	const PackedStringArray properties = GraphNames::get_names(GraphNameSource::PROPERTY, "Entity3D");
	CHECK(properties.has("position"));
	CHECK(properties.has("name"));
	CHECK(GraphNames::get_names(GraphNameSource::SIGNAL, "Object").has("script_changed"));
	CHECK(GraphNames::get_names(GraphNameSource::RESOURCE_PATH, StringName()).is_empty());
}

TEST_CASE("[GraphScript] The closest name is the most alike one, or none below the threshold") {
	const PackedStringArray names = { "jump", "crouch" };
	CHECK(GraphNames::find_closest("jumb", names) == "jump");
	CHECK(GraphNames::find_closest("crouh", names) == "crouch");
	CHECK(GraphNames::find_closest("xyz", names).is_empty());
	CHECK(GraphNames::find_closest("jump", PackedStringArray()).is_empty());
}

TEST_CASE("[Stage][GraphScript] A step parameter lists the names of its source") {
	Graph graph("main");
	graph.script->set_base_type("Entity3D");
	graph.variable("health", Variant::INT);
	CHECK(graph.script->add_function("heal") == OK);
	CHECK(graph.script->add_signal("hurt") == OK);
	graph.add(1, "call_function");
	graph.add(2, "get");
	graph.add(3, "emit");
	graph.add(4, "call_method");
	graph.set(4, "class", "\"Entity\"");
	graph.add(5, "input_action");
	graph.add(6, "connect");
	graph.add(7, "call_method");
	ProjectSettings::get_singleton()->set_setting(ACTION, Dictionary());

	const Ref<GraphScript> &script = graph.script;
	CHECK(script->get_parameter_names("main", 1, "function") == PackedStringArray({ "heal", "main" }));
	CHECK(script->get_parameter_names("main", 2, "name") == PackedStringArray({ "health" }));
	const PackedStringArray signals = script->get_parameter_names("main", 3, "signal");
	CHECK(signals.has("hurt"));
	CHECK(signals.has("visibility_changed"));
	CHECK(is_sorted(signals));
	const PackedStringArray methods = script->get_parameter_names("main", 4, "method");
	CHECK(methods.has("add_child"));
	CHECK_FALSE(methods.has("translate"));
	CHECK(script->get_parameter_names("main", 7, "method").is_empty());
	CHECK(script->get_parameter_names("main", 5, "action").has("graph_names_jump"));
	CHECK(script->get_parameter_names("main", 6, "method").has("heal"));
	CHECK(script->get_parameter_names("main", 6, "signal").has("hurt"));
	// A wired target is another object, whose signals are not the owner's.
	graph.add(8, "entity_at_path");
	graph.wire(8, 0, 6, 1);
	CHECK(script->get_parameter_names("main", 6, "signal").is_empty());
	CHECK(script->get_parameter_names("main", 6, "method").has("heal"));
	CHECK(script->get_parameter_names("main", 5, "state").is_empty());
	CHECK(script->get_parameter_names("main", 99, "action").is_empty());
	CHECK(script->get_parameter_names("other", 5, "action").is_empty());
	ProjectSettings::get_singleton()->set_setting(ACTION, Variant());
}

TEST_CASE("[Stage][GraphScript] A local step lists the locals its function declares") {
	Graph graph("main");
	graph.add(1, "entry");
	graph.set(1, "locals", "[{\"name\": \"count\", \"type\": 2}]");
	graph.add(2, "local");
	CHECK(graph.script->get_parameter_names("main", 2, "name") == PackedStringArray({ "count" }));
}

TEST_CASE("[GraphScript] A palette entry for a named step holds each name it needs") {
	const Vector<GraphStepEntry> found = GraphStepCatalogue::find("input action", GraphWireFilter());
	REQUIRE(found.size() >= 1);
	CHECK(found[0].kind == StringName("input_action"));
	CHECK(found[0].parameters.has("action"));

	for (const GraphStepEntry &entry : GraphStepCatalogue::find("", GraphWireFilter())) {
		if (entry.kind == StringName("connect")) {
			CHECK(entry.parameters.has("signal"));
			CHECK(entry.parameters.has("method"));
		}
	}
}

TEST_CASE("[Stage][GraphScript] The document says where a step's names come from") {
	Graph graph("main");
	graph.add(1, "input_action");
	graph.add(2, "branch");
	graph.add(3, "preload");
	const Dictionary function = TestGraphDocument::first_function(TestGraphDocument::read_document(graph.script));
	const Dictionary action = TestGraphDocument::find_step(function, 1);
	CHECK(Dictionary(action["names"])["action"] == Variant("input_action"));
	CHECK(Dictionary(TestGraphDocument::find_step(function, 2)["names"]).is_empty());
	CHECK(Dictionary(TestGraphDocument::find_step(function, 3)["names"])["path"] == Variant("file"));
}

} // namespace TestGraphNames
