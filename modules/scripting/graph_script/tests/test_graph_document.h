/**************************************************************************/
/*  test_graph_document.h                                                 */

#pragma once

#include "test_graph_script_run.h"

#include "core/io/json.h"

namespace TestGraphDocument {

using TestGraphScriptRun::Graph;

constexpr int RUN = 0;
constexpr int THEN = 0;
constexpr int OUT_PORT = 0;
constexpr int VALUE = 1;

Dictionary read_document(const Ref<GraphScript> &in_script) {
	const Variant parsed = JSON::parse_string(in_script->get_document());
	REQUIRE(parsed.get_type() == Variant::DICTIONARY);
	return parsed;
}

Dictionary first_function(const Dictionary &in_document) {
	const Array functions = in_document["functions"];
	REQUIRE(functions.size() >= 1);
	return functions[0];
}

Dictionary find_step(const Dictionary &in_function, int in_id_arg) {
	const Array steps = in_function["steps"];
	for (const Variant &step : steps) {
		const Dictionary entry = step;
		if (int(entry["id"]) == in_id_arg) {
			return entry;
		}
	}
	FAIL(vformat("The document has no step %d.", in_id_arg));
	return Dictionary();
}

bool lists_kind(const String &in_json, const String &in_kind) {
	const Array entries = JSON::parse_string(in_json);
	for (const Variant &value : entries) {
		const Dictionary entry = value;
		if (entry["kind"] == Variant(in_kind)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Stage][GraphScript] The document lists steps with their ports and the wires between them") {
	Graph graph("main");
	graph.variable("total", Variant::INT);
	graph.add(1, "entry");
	graph.add_named(2, "set", "total");
	graph.add(3, "constant");
	graph.set(3, "value", "Vector2(1, 2)");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, VALUE);

	const Dictionary function = first_function(read_document(graph.script));
	CHECK(function["name"] == Variant("main"));
	CHECK(String(function["error"]).is_empty());
	CHECK(Array(function["steps"]).size() == 3);

	const Dictionary entry = find_step(function, 1);
	CHECK(entry["kind"] == Variant("entry"));
	CHECK(bool(entry["known"]));
	const Array entry_outputs = entry["outputs"];
	REQUIRE(entry_outputs.size() >= 1);
	CHECK(Dictionary(entry_outputs[0])["name"] == Variant("then"));
	CHECK(Dictionary(entry_outputs[0])["sort"] == Variant("flow"));

	const Dictionary set = find_step(function, 2);
	const Array set_inputs = set["inputs"];
	REQUIRE(set_inputs.size() == 2);
	CHECK(Dictionary(set_inputs[0])["sort"] == Variant("flow"));
	CHECK(Dictionary(set_inputs[1])["sort"] == Variant("data"));
	CHECK(Dictionary(set["parameters"])["name"] == Variant("\"total\""));

	// A parameter is Variant text, the same text set_step_parameter takes.
	CHECK(Dictionary(Dictionary(find_step(function, 3))["parameters"])["value"] == Variant("Vector2(1, 2)"));

	const Array wires = function["wires"];
	REQUIRE(wires.size() == 2);
	const Dictionary wire = wires[0];
	CHECK(int(wire["from_step"]) == 1);
	CHECK(int(wire["to_step"]) == 2);
}

TEST_CASE("[Stage][GraphScript] The document says which steps grow pins and how many they have") {
	Graph graph("main");
	graph.add(1, "sequence");
	graph.add(2, "branch");
	CHECK(graph.script->set_step_pins("main", 1, 4) == OK);

	const Dictionary function = first_function(read_document(graph.script));
	const Dictionary sequence = Dictionary(find_step(function, 1))["growth"];
	CHECK(sequence["side"] == Variant("output"));
	CHECK(int(sequence["minimum"]) == 2);
	CHECK(int(sequence["count"]) == 4);
	CHECK(int(sequence["maximum"]) == GraphStepKinds::MAX_PINS);
	CHECK(Dictionary(Dictionary(find_step(function, 2))["growth"])["side"] == Variant("none"));
}

TEST_CASE("[Stage][GraphScript] The document carries variables and signals in one shape") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("speed", Variant::FLOAT) == OK);
	CHECK(script->set_variable_default("speed", "2.5") == OK);
	CHECK(script->set_variable_exported("speed", true) == OK);
	CHECK(script->set_variable_info("speed", "Movement", "How fast it goes") == OK);
	// A signal with no arguments is stored as its name, and the document still gives it a list.
	CHECK(script->add_signal("hit") == OK);
	CHECK(script->add_signal("scored") == OK);
	CHECK(script->set_signal_arguments("scored", "[{\"name\": \"amount\", \"type\": 2}]") == OK);

	const Dictionary document = read_document(script);
	const Array variables = document["variables"];
	REQUIRE(variables.size() == 1);
	const Dictionary speed = variables[0];
	CHECK(speed["name"] == Variant("speed"));
	CHECK(int(speed["type"]) == int(Variant::FLOAT));
	CHECK(speed["default"] == Variant("2.5"));
	CHECK(bool(speed["exported"]));
	CHECK(speed["category"] == Variant("Movement"));
	CHECK(speed["description"] == Variant("How fast it goes"));

	const Array signals = document["signals"];
	REQUIRE(signals.size() == 2);
	CHECK(Array(Dictionary(signals[0])["arguments"]).is_empty());
	const Array arguments = Dictionary(signals[1])["arguments"];
	REQUIRE(arguments.size() == 1);
	CHECK(Dictionary(arguments[0])["name"] == Variant("amount"));
	CHECK(int(Dictionary(arguments[0])["type"]) == int(Variant::INT));
}

TEST_CASE("[Stage][GraphScript] The document names the function that does not compile and lists warnings") {
	Graph graph("main");
	graph.add(1, "entry");
	graph.add(2, "set");
	graph.wire(1, THEN, 2, RUN);

	const Dictionary document = read_document(graph.script);
	// The Set step names no variable, so the function does not compile.
	CHECK_FALSE(String(first_function(document)["error"]).is_empty());
	CHECK(document["error"] == Variant(graph.script->get_error()));
	CHECK(document["warnings"].get_type() == Variant::ARRAY);
}

TEST_CASE("[Stage][GraphScript] A step of an unknown kind is in the document with no ports") {
	Graph graph("main");
	graph.add(1, "entry");
	Array functions = graph.script->get_functions();
	Dictionary function = functions[0];
	Array steps = function["steps"];
	Dictionary step = steps[0];
	step["kind"] = "future_kind";
	graph.script->set_functions(functions);

	const Dictionary shown = find_step(first_function(read_document(graph.script)), 1);
	CHECK(shown["kind"] == Variant("future_kind"));
	CHECK_FALSE(bool(shown["known"]));
	CHECK(Array(shown["inputs"]).is_empty());
	CHECK(Array(shown["outputs"]).is_empty());
}

TEST_CASE("[Stage][GraphScript] Find steps offers what fits a dragged flow wire") {
	Ref<GraphScript> script;
	script.instantiate();

	const String from_flow = script->find_steps("", "output", Variant::NIL, "flow");
	CHECK(lists_kind(from_flow, "branch"));
	CHECK_FALSE(lists_kind(from_flow, "constant"));

	const String from_nothing = script->find_steps("", "", Variant::NIL, "flow");
	CHECK(lists_kind(from_nothing, "branch"));
	CHECK(lists_kind(from_nothing, "constant"));

	const Array entries = JSON::parse_string(from_flow);
	REQUIRE(entries.size() >= 1);
	const Dictionary first = entries[0];
	CHECK(first.has("group"));
	CHECK(first.has("label"));
	CHECK(first["parameters"].get_type() == Variant::DICTIONARY);
}

TEST_CASE("[Stage][GraphScript] Find steps lists the ports each step will have") {
	Ref<GraphScript> script;
	script.instantiate();

	const Array entries = JSON::parse_string(script->find_steps("branch", "", Variant::NIL, "flow"));
	Dictionary branch;
	for (const Variant &value : entries) {
		const Dictionary entry = value;
		if (entry["kind"] == Variant("branch")) {
			branch = entry;
		}
	}
	REQUIRE_FALSE(branch.is_empty());
	const Array inputs = branch["inputs"];
	const Array outputs = branch["outputs"];
	REQUIRE(inputs.size() == 2);
	CHECK(Dictionary(inputs[0])["sort"] == Variant("flow"));
	CHECK(Dictionary(inputs[1])["name"] == Variant("condition"));
	CHECK(int(Dictionary(inputs[1])["type"]) == Variant::BOOL);
	REQUIRE(outputs.size() == 2);
	CHECK(Dictionary(outputs[1])["name"] == Variant("else"));
}

TEST_CASE("[Stage][GraphScript] Find steps refuses a side or sort it does not know") {
	Ref<GraphScript> script;
	script.instantiate();

	MUTE_ERROR_PRINTING;
	CHECK(script->find_steps("", "sideways", Variant::NIL, "flow").is_empty());
	CHECK(script->find_steps("", "output", Variant::NIL, "sparkle").is_empty());
	UNMUTE_ERROR_PRINTING;
}

#ifdef DEBUG_ENABLED
TEST_CASE("[GraphScript] Find overrides lists the virtual functions of the base type and the ones above it") {
	Ref<GraphScript> script;
	script.instantiate();
	script->set_base_type("Entity");

	const Array entries = JSON::parse_string(script->find_overrides());

	bool found = false;
	for (const Variant &item : entries) {
		const Dictionary entry = item;
		if (entry["label"] == "_frame") {
			found = true;
			CHECK(entry["group"] == "Entity");
			CHECK(entry["kind"] == "event");
			const Dictionary parameters = entry["parameters"];
			CHECK(parameters.has("arguments"));
		}
	}
	CHECK(found);
}

TEST_CASE("[GraphScript] Find overrides of a script with no base type lists what an object can override") {
	Ref<GraphScript> script;
	script.instantiate();

	const Array entries = JSON::parse_string(script->find_overrides());

	CHECK(entries.size() > 0);
	for (const Variant &item : entries) {
		const Dictionary entry = item;
		CHECK(entry["group"] == "Object");
	}
}
#endif // DEBUG_ENABLED

} // namespace TestGraphDocument
