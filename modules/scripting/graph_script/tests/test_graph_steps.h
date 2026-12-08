/**************************************************************************/
/*  test_graph_steps.h                                                    */

#pragma once

#include "../graph_script_instance.h"
#include "test_graph_script_run.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/resource_loader.h"
#include "core/math/random_number_generator.h"
#include "core/object/message_queue.h"
#include "core/os/keyboard.h"
#include "core/string/print_string.h"
#include "scene/resources/prefab.h"

namespace TestGraphSteps {

using TestGraphScriptRun::attach;
using TestGraphScriptRun::Graph;

// Port numbers follow the port lists in graph_step_kinds.cpp.
constexpr int RUN = 0;
constexpr int THEN = 0;
constexpr int ELSE = 1;
constexpr int VALUE = 1;
constexpr int DEFAULT = 0;
constexpr int CASE_0 = 1;
constexpr int CASE_1 = 2;
constexpr int OUT_PORT = 0;
constexpr int VALID = 1;
constexpr int PART_1 = 1;
constexpr int PREFAB = 1;
constexpr int MADE = 1;

// Adds a Return step that gives the output of another step.
void add_return(Graph &in_graph, int in_id_arg, int in_from, int in_port_arg) {
	in_graph.add(in_id_arg, "return");
	in_graph.wire(in_from, in_port_arg, in_id_arg, VALUE);
}

// Adds a Return step that gives a fixed value.
void add_return_value(Graph &in_graph, int in_id_arg, const String &in_text) {
	in_graph.add(in_id_arg, "return");
	in_graph.set(in_id_arg, "value", in_text);
}

void add_increment(Graph &in_graph, int in_id_arg, const String &in_variable) {
	in_graph.add_named(in_id_arg, "set", in_variable);
	in_graph.add_operator(in_id_arg + 1, "+");
	in_graph.add_named(in_id_arg + 2, "get", in_variable);
	in_graph.set(in_id_arg + 1, "b", "1");
	in_graph.wire(in_id_arg + 1, OUT_PORT, in_id_arg, VALUE);
	in_graph.wire(in_id_arg + 2, OUT_PORT, in_id_arg + 1, 0);
}

void seed(Entity *in_entity, uint64_t in_seed) {
	Ref<RandomNumberGenerator> random;
	random.instantiate();
	random->set_seed(in_seed);
	static_cast<GraphScriptInstance *>(in_entity->get_script_instance())->set_random(random);
}

TEST_CASE("[Stage][GraphScript] Chance takes both ways and repeats with the same seed") {
	Graph graph("go");
	graph.variable("hits", Variant::INT);
	graph.variable("misses", Variant::INT);
	graph.add(1, "entry");
	graph.add(2, "chance");
	graph.set(2, "chance", "0.5");
	graph.wire(1, THEN, 2, RUN);
	add_increment(graph, 10, "hits");
	add_increment(graph, 20, "misses");
	graph.wire(2, THEN, 10, RUN);
	graph.wire(2, ELSE, 20, RUN);

	Entity *entity = attach(graph.script);
	int64_t first_hits = 0;
	for (int round = 0; round < 2; round++) {
		entity->set("hits", 0);
		entity->set("misses", 0);
		seed(entity, 7);
		for (int i = 0; i < 40; i++) {
			entity->call("go");
		}
		const int64_t hits = entity->get("hits");
		CHECK(hits > 0);
		CHECK(int64_t(entity->get("misses")) > 0);
		CHECK(hits + int64_t(entity->get("misses")) == 40);
		if (round == 0) {
			first_hits = hits;
		} else {
			CHECK(hits == first_hits);
		}
	}

	graph.set(2, "chance", "1.0");
	entity->set("hits", 0);
	for (int i = 0; i < 10; i++) {
		entity->call("go");
	}
	CHECK(entity->get("hits") == Variant(10));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Pick random gives an item and fails on an empty array") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "pick_random");
	graph.set(2, "items", "[4, 5, 6]");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	seed(entity, 3);
	bool seen[3] = {};
	for (int i = 0; i < 30; i++) {
		const int64_t picked = entity->call("go");
		REQUIRE(picked >= 4);
		REQUIRE(picked <= 6);
		seen[picked - 4] = true;
	}
	CHECK(seen[0]);
	CHECK(seen[1]);
	CHECK(seen[2]);

	graph.set(2, "items", "[]");
	{
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
	}
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("step 2"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Select gives the value its condition chooses") {
	Graph graph("go");
	graph.variable("flag", Variant::BOOL);
	graph.add(1, "entry");
	graph.add(2, "select");
	graph.add_named(3, "get", "flag");
	graph.set(2, "a", "10");
	graph.set(2, "b", "20");
	graph.wire(3, OUT_PORT, 2, 0);
	add_return(graph, 4, 2, OUT_PORT);
	graph.wire(1, THEN, 4, RUN);

	Entity *entity = attach(graph.script);
	entity->set("flag", true);
	CHECK(entity->call("go") == Variant(10));
	entity->set("flag", false);
	CHECK(entity->call("go") == Variant(20));
	heap_delete(entity);
}

// Builds a Switch on the variable "n" whose default and two cases each return a number.
Graph switch_graph(Variant::Type in_type_arg, const String &in_case_type, const String &in_case_0, const String &in_case_1) {
	Graph graph("go");
	graph.variable("n", in_type_arg);
	graph.add(1, "entry");
	graph.add(2, "switch");
	graph.add_named(3, "get", "n");
	CHECK(graph.script->set_step_pins("go", 2, 2) == OK);
	graph.set(2, "case_type", "\"" + in_case_type + "\"");
	graph.set(2, "case0", in_case_0);
	graph.set(2, "case1", in_case_1);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, VALUE);
	add_return_value(graph, 10, "100");
	add_return_value(graph, 11, "101");
	add_return_value(graph, 12, "102");
	graph.wire(2, DEFAULT, 10, RUN);
	graph.wire(2, CASE_0, 11, RUN);
	graph.wire(2, CASE_1, 12, RUN);
	return graph;
}

TEST_CASE("[Stage][GraphScript] Switch picks a case and falls back to the default") {
	Graph integers = switch_graph(Variant::INT, "integer", "1", "2");
	Entity *entity = attach(integers.script);
	entity->set("n", 1);
	CHECK(entity->call("go") == Variant(101));
	entity->set("n", 2);
	CHECK(entity->call("go") == Variant(102));
	entity->set("n", 5);
	CHECK(entity->call("go") == Variant(100));
	heap_delete(entity);

	Graph strings = switch_graph(Variant::STRING, "string", "\"left\"", "\"right\"");
	entity = attach(strings.script);
	entity->set("n", "right");
	CHECK(entity->call("go") == Variant(102));
	entity->set("n", "up");
	CHECK(entity->call("go") == Variant(100));
	heap_delete(entity);

	Graph named = switch_graph(Variant::INT, "enum", "\"KEY_ESCAPE\"", "\"KEY_SPACE\"");
	entity = attach(named.script);
	entity->set("n", int64_t(Key::SPACE));
	CHECK(entity->call("go") == Variant(102));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Compose builds a Vector3 and Decompose gives the parts back") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "compose");
	graph.set(2, "type", "\"Vector3\"");
	CHECK(graph.script->set_step_pins("go", 2, 3) == OK);
	graph.set(2, "argument0", "1.0");
	graph.set(2, "argument1", "2.0");
	graph.set(2, "argument2", "3.0");
	graph.add(3, "decompose");
	graph.set(3, "type", "\"Vector3\"");
	CHECK(graph.script->set_step_pins("go", 3, 3) == OK);
	graph.wire(2, OUT_PORT, 3, 0);
	graph.variable("made", Variant::VECTOR3);
	graph.add_named(4, "set", "made");
	graph.wire(2, OUT_PORT, 4, VALUE);
	graph.wire(1, THEN, 4, RUN);
	add_return(graph, 5, 3, PART_1);
	graph.wire(4, THEN, 5, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(2.0));
	CHECK(entity->get("made") == Variant(Vector3(1, 2, 3)));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Convert changes the type of a value") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "convert");
	graph.set(2, "value", "\"42\"");
	graph.set(2, "to", "\"int\"");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(42));
	graph.set(2, "value", "2.7");
	CHECK(entity->call("go") == Variant(2));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Cast to a wrong class gives null and a false flag") {
	Graph graph("go");
	graph.variable("held", Variant::OBJECT);
	graph.variable("fits", Variant::BOOL);
	graph.add(1, "entry");
	graph.add(2, "self");
	graph.add(3, "cast");
	graph.set(3, "class", "\"Resource\"");
	graph.wire(2, OUT_PORT, 3, 0);
	graph.add_named(4, "set", "held");
	graph.add_named(5, "set", "fits");
	graph.wire(3, OUT_PORT, 4, VALUE);
	graph.wire(3, VALID, 5, VALUE);
	graph.wire(1, THEN, 4, RUN);
	graph.wire(4, THEN, 5, RUN);

	Entity *entity = attach(graph.script);
	entity->set("fits", true);
	entity->call("go");
	CHECK(entity->get("fits") == Variant(false));
	CHECK(entity->get("held").get_validated_object() == nullptr);

	graph.set(3, "class", "\"Entity\"");
	entity->call("go");
	CHECK(entity->get("fits") == Variant(true));
	CHECK(entity->get("held").get_validated_object() == entity);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Make array and Make dictionary keep the order of their pins") {
	Graph graph("go");
	graph.variable("list", Variant::ARRAY);
	graph.variable("table", Variant::DICTIONARY);
	graph.add(1, "entry");
	graph.add(2, "make_array");
	CHECK(graph.script->set_step_pins("go", 2, 3) == OK);
	graph.set(2, "item0", "3");
	graph.set(2, "item1", "1");
	graph.set(2, "item2", "2");
	graph.add(3, "make_dictionary");
	CHECK(graph.script->set_step_pins("go", 3, 3) == OK);
	const char *keys[] = { "b", "a", "c" };
	for (int i = 0; i < 3; i++) {
		graph.set(3, vformat("key%d", i), String("\"") + keys[i] + "\"");
		graph.set(3, vformat("value%d", i), itos(i));
	}
	graph.add_named(4, "set", "list");
	graph.add_named(5, "set", "table");
	graph.wire(2, OUT_PORT, 4, VALUE);
	graph.wire(3, OUT_PORT, 5, VALUE);
	graph.wire(1, THEN, 4, RUN);
	graph.wire(4, THEN, 5, RUN);

	Entity *entity = attach(graph.script);
	entity->call("go");
	CHECK(entity->get("list") == Variant(Array{ 3, 1, 2 }));
	CHECK(Dictionary(entity->get("table")).keys() == Array{ "b", "a", "c" });
	CHECK(Dictionary(entity->get("table"))["c"] == Variant(2));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Each goes through arrays, dictionaries and counts") {
	struct Case {
		Variant::Type type;
		const char *text;
		int64_t sum;
	};
	const Case cases[] = {
		{ Variant::PACKED_INT32_ARRAY, "PackedInt32Array(1, 2, 3)", 6 },
		{ Variant::DICTIONARY, "{ 4: \"a\", 5: \"b\" }", 9 },
		{ Variant::INT, "4", 6 },
	};
	for (const Case &test : cases) {
		Graph graph("go");
		graph.variable("total", Variant::INT);
		graph.variable("items", test.type, test.text);
		graph.add(1, "entry");
		graph.add(2, "each");
		graph.add_named(3, "get", "items");
		graph.wire(1, THEN, 2, RUN);
		graph.wire(3, OUT_PORT, 2, 1);
		graph.add_running_total(4, "total", 2, 2);
		graph.wire(2, 0, 4, RUN);

		Entity *entity = attach(graph.script);
		entity->call("go");
		CHECK_MESSAGE(entity->get("total") == Variant(test.sum), test.text);
		heap_delete(entity);
	}

	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "each");
	graph.set(2, "items", "true");
	graph.wire(1, THEN, 2, RUN);
	Entity *entity = attach(graph.script);
	{
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
	}
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("step 2"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Constant reads each source") {
	struct Case {
		const char *label;
		const char *source;
		const char *type;
		const char *name;
		Variant expected;
	};
	const Case cases[] = {
		{ "literal", "literal", nullptr, nullptr, Variant(7) },
		{ "builtin type", "type", "Vector3", "UP", Variant(Vector3(0, 1, 0)) },
		{ "math", "math", nullptr, "pi", Variant(Math::PI) },
		{ "global", "global", nullptr, "KEY_ESCAPE", Variant(int64_t(Key::ESCAPE)) },
		{ "class", "class", "Object", "CONNECT_ONE_SHOT", Variant(int64_t(Object::CONNECT_ONE_SHOT)) },
		{ "singleton", "singleton", "ResourceLoader", "CACHE_MODE_REUSE", Variant(int64_t(ResourceLoader::CACHE_MODE_REUSE)) },
	};
	for (const Case &test : cases) {
		Graph graph("go");
		graph.add(1, "entry");
		graph.add(2, "constant");
		graph.set(2, "source", String("\"") + test.source + "\"");
		if (String(test.source) == "literal") {
			graph.set(2, "value", "7");
		} else if (String(test.source) == "singleton") {
			graph.set(2, "singleton", String("\"") + test.type + "\"");
		} else if (test.type) {
			graph.set(2, String(test.source) == "type" ? "type" : "class", String("\"") + test.type + "\"");
		}
		if (test.name) {
			graph.set(2, "name", String("\"") + test.name + "\"");
		}
		add_return(graph, 3, 2, OUT_PORT);
		graph.wire(1, THEN, 3, RUN);

		Entity *entity = attach(graph.script);
		CHECK_MESSAGE(entity->call("go") == test.expected, test.label);
		heap_delete(entity);
	}
}

struct Param {
	const char *name;
	const char *text;
};

// A step of this kind with these parameters stops the compile, and the error names step 2.
void check_refused(const char *in_kind, std::initializer_list<Param> in_parameters, int in_pins, const char *in_expected) {
	// Loading a missing file prints an error that the test does not want in its log.
	MUTE_ERROR_PRINTING;
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, in_kind);
	if (in_pins > 0) {
		CHECK(graph.script->set_step_pins("go", 2, in_pins) == OK);
	}
	for (const Param &parameter : in_parameters) {
		graph.set(2, parameter.name, parameter.text);
	}
	CHECK_MESSAGE(graph.script->reload() == ERR_COMPILATION_FAILED, in_kind);
	CHECK_MESSAGE(graph.script->get_error().contains("step 2"), in_kind);
	CHECK_MESSAGE(graph.script->get_error().contains(in_expected), graph.script->get_error().utf8().get_data());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Stage][GraphScript] The compile refuses steps whose parameters are wrong") {
	check_refused("constant", { { "source", "\"nowhere\"" } }, 0, "source");
	check_refused("constant", { { "source", "\"global\"" }, { "name", "\"NOT_A_CONSTANT\"" } }, 0, "NOT_A_CONSTANT");
	check_refused("constant", { { "source", "\"type\"" }, { "type", "\"Vector3\"" }, { "name", "\"NOPE\"" } }, 0, "NOPE");
	check_refused("switch", { { "case_type", "\"integer\"" } }, 1, "case0");
	check_refused("compose", { { "type", "\"Vector3\"" } }, 2, "constructor");
	check_refused("decompose", { { "type", "\"Vector3\"" } }, 4, "member");
	check_refused("singleton", { { "name", "\"NoSuchSingleton\"" } }, 0, "NoSuchSingleton");
	check_refused("input_action", { { "action", "\"jump\"" }, { "state", "\"wiggled\"" } }, 0, "state");
	check_refused("convert", { { "value", "1" }, { "to", "\"Nonsense\"" } }, 0, "Nonsense");
	check_refused("cast", { { "value", "1" }, { "class", "\"Nonsense\"" } }, 0, "Nonsense");
	check_refused("make_dictionary", { { "value0", "1" } }, 1, "key0");
	check_refused("preload", { { "path", "\"res://no_such_file.tres\"" } }, 0, "no_such_file");
}

TEST_CASE("[Stage][GraphScript] The compile refuses an action or autoload the project lacks, and names the closest") {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set_setting("input/graph_check_jump", Dictionary());
	settings->set_setting("globals/GraphCheckHud", "*res://graph_check_hud.oscn");
	check_refused("input_action", { { "action", "\"graph_check_jumb\"" } }, 0, "Did you mean 'graph_check_jump'?");
	check_refused("autoload", { { "name", "\"GraphCheckHd\"" } }, 0, "Did you mean 'GraphCheckHud'?");
	check_refused("autoload", { { "name", "\"Zzz\"" } }, 0, "there is no autoload named 'Zzz'.");

	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "input_action");
	graph.set(2, "action", "\"graph_check_jump\"");
	graph.add(3, "autoload");
	graph.set(3, "name", "\"GraphCheckHud\"");
#ifdef TOOLS_ENABLED
TEST_CASE("[Stage][GraphScript] A settings change compiles loaded graphs again in the editor, and not in a game") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "autoload");
	graph.set(2, "name", "\"GraphRecheckHud\"");
	graph.script->set_path("res://graph_recheck.ograph");
	REQUIRE(graph.script->reload() == ERR_COMPILATION_FAILED);

	ProjectSettings *settings = ProjectSettings::get_singleton();
	settings->set_setting("globals/GraphRecheckHud", "*res://graph_recheck_hud.oscn");
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(graph.script->get_error().is_empty());

	Engine::get_singleton()->set_editor_hint(true);
	settings->set_setting("input/graph_recheck_jump", Dictionary());
	MessageQueue::get_singleton()->flush();
	CHECK_MESSAGE(graph.script->get_error().is_empty(), graph.script->get_error().utf8().get_data());
	Engine::get_singleton()->set_editor_hint(false);
	settings->set_setting("globals/GraphRecheckHud", Variant());
	settings->set_setting("input/graph_recheck_jump", Variant());
	MessageQueue::get_singleton()->flush();
}
#endif // TOOLS_ENABLED

	CHECK_MESSAGE(graph.script->reload() == OK, graph.script->get_error().utf8().get_data());

	// An action a game adds while it runs counts too.
	InputMap::get_singleton()->add_action("graph_check_live");
	graph.set(2, "action", "\"graph_check_live\"");
	CHECK_MESSAGE(graph.script->reload() == OK, graph.script->get_error().utf8().get_data());
	InputMap::get_singleton()->erase_action("graph_check_live");
	settings->set_setting("input/graph_check_jump", Variant());
	settings->set_setting("globals/GraphCheckHud", Variant());
}

TEST_CASE("[Stage][GraphScript] A wire between types with no conversion stops the compile") {
	InputMap::get_singleton()->add_action("jump");
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "input_action");
	graph.set(2, "action", "\"jump\"");
	graph.set(2, "state", "\"pressed\"");
	graph.add(3, "pick_random");
	graph.wire(2, OUT_PORT, 3, 0);
	CHECK(graph.script->reload() == ERR_COMPILATION_FAILED);
	const String error = graph.script->get_error();
	CHECK(error.contains("step 3"));
	CHECK(error.contains("bool"));
	CHECK(error.contains("Array"));
	InputMap::get_singleton()->erase_action("jump");
}

TEST_CASE("[GraphScript] Pins grow and shrink through one method") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_function("go") == OK);
	CHECK(script->add_step("go", 1, "sequence") == OK);
	CHECK(script->add_step("go", 2, "print") == OK);
	CHECK(script->add_step("go", 3, "print") == OK);
	CHECK(script->connect_steps("go", 1, 1, 2, RUN) == OK);
	CHECK(script->connect_steps("go", 1, 2, 3, RUN) == ERR_INVALID_PARAMETER);

	CHECK(script->set_step_pins("go", 1, 3) == OK);
	CHECK(script->connect_steps("go", 1, 2, 3, RUN) == OK);

	Ref<GraphScript> copy;
	copy.instantiate();
	copy->set_functions(script->get_functions());
	CHECK(copy->get_function("go")->has_wire({ 1, 2, 3, RUN }));

	CHECK(script->set_step_pins("go", 1, 2) == OK);
	CHECK_FALSE(script->get_function("go")->has_wire({ 1, 2, 3, RUN }));
	CHECK(script->get_function("go")->has_wire({ 1, 1, 2, RUN }));

	CHECK(script->set_step_pins("go", 1, 1) == ERR_INVALID_PARAMETER);
	CHECK(script->set_step_pins("go", 2, 3) == ERR_INVALID_PARAMETER);
	CHECK(script->set_step_pins("go", 9, 3) == ERR_DOES_NOT_EXIST);
	CHECK(script->set_step_parameter("go", 1, "pins", "5") == ERR_INVALID_PARAMETER);
}

TEST_CASE("[Stage][GraphScript] Entity at path finds a child and names the step when the path is bad") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "entity_at_path");
	graph.set(2, "path", "\"Child\"");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	Entity *child = heap_new(Entity);
	child->set_name("Child");
	entity->add_child(child);
	CHECK(entity->call("go").get_validated_object() == child);

	graph.set(2, "path", "\"Missing\"");
	{
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
	}
	const String error = GraphScriptLanguage::get_singleton()->debug_get_error();
	CHECK(error.contains("step 2"));
	CHECK(error.contains("Missing"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Self, Stage, Singleton and Autoload give their objects") {
	ProjectSettings::get_singleton()->set_setting("globals/GraphTestAutoload", "*res://graph_test_autoload.oscn");
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "self");
	graph.add(3, "stage");
	graph.add(4, "singleton");
	graph.set(4, "name", "\"ProjectSettings\"");
	graph.add(5, "autoload");
	graph.set(5, "name", "\"GraphTestAutoload\"");
	graph.add(6, "make_array");
	CHECK(graph.script->set_step_pins("go", 6, 4) == OK);
	for (int i = 0; i < 4; i++) {
		graph.wire(2 + i, OUT_PORT, 6, i);
	}
	add_return(graph, 7, 6, OUT_PORT);
	graph.wire(1, THEN, 7, RUN);

	Entity *entity = attach(graph.script);
	Entity *autoload = heap_new(Entity);
	autoload->set_name("GraphTestAutoload");
	Stage::get_singleton()->get_root()->add_child(entity);
	Stage::get_singleton()->get_root()->add_child(autoload);

	const Array found = entity->call("go");
	REQUIRE(found.size() == 4);
	CHECK(found[0].get_validated_object() == entity);
	CHECK(found[1].get_validated_object() == Stage::get_singleton());
	CHECK(found[2].get_validated_object() == ProjectSettings::get_singleton());
	CHECK(found[3].get_validated_object() == autoload);
	heap_delete(entity);
	heap_delete(autoload);
	ProjectSettings::get_singleton()->set_setting("globals/GraphTestAutoload", Variant());
}

TEST_CASE("[Stage][GraphScript] In group asks an entity, and Entities in group lists the stage's") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "self");
	graph.add(3, "in_group");
	graph.set(3, "group", "\"graph_test_enemies\"");
	graph.wire(2, OUT_PORT, 3, 0);
	graph.add(4, "entities_in_group");
	graph.set(4, "group", "\"graph_test_enemies\"");
	graph.add(5, "make_array");
	CHECK(graph.script->set_step_pins("go", 5, 2) == OK);
	graph.wire(3, OUT_PORT, 5, 0);
	graph.wire(4, OUT_PORT, 5, 1);
	add_return(graph, 6, 5, OUT_PORT);
	graph.wire(1, THEN, 6, RUN);

	Entity *entity = attach(graph.script);
	Stage::get_singleton()->get_root()->add_child(entity);
	Array found = entity->call("go");
	CHECK(found[0] == Variant(false));
	CHECK(Array(found[1]).is_empty());

	entity->add_to_group("graph_test_enemies");
	found = entity->call("go");
	CHECK(found[0] == Variant(true));
	const Array members = found[1];
	REQUIRE(members.size() == 1);
	CHECK(members[0].get_validated_object() == entity);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Instantiate prefab returns a detached root") {
	Graph graph("go");
	graph.variable("source", Variant::OBJECT);
	graph.variable("made", Variant::OBJECT);
	graph.add(1, "entry");
	graph.add(2, "instantiate_prefab");
	graph.add_named(3, "get", "source");
	graph.add_named(4, "set", "made");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, PREFAB);
	graph.wire(2, THEN, 4, RUN);
	graph.wire(2, MADE, 4, VALUE);

	Entity *packed = heap_new(Entity);
	packed->set_name("Packed");
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(packed) == OK);
	heap_delete(packed);

	Entity *entity = attach(graph.script);
	entity->set("source", prefab);
	entity->call("go");
	Entity *made = Object::cast_to<Entity>(entity->get("made").get_validated_object());
	REQUIRE(made != nullptr);
	CHECK(made->get_name() == StringName("Packed"));
	CHECK(made->get_parent() == nullptr);
	heap_delete(made);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Resource path gives its path and Preload loads a resource") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "resource_path");
	graph.set(2, "path", "\"res://icon.svg\"");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant("res://icon.svg"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Input action reads the pressed state") {
	InputMap::get_singleton()->add_action("graph_test_jump");
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "input_action");
	graph.set(2, "action", "\"graph_test_jump\"");
	graph.set(2, "state", "\"pressed\"");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(false));
	Input::get_singleton()->action_press("graph_test_jump");
	CHECK(entity->call("go") == Variant(true));
	graph.set(2, "state", "\"released\"");
	CHECK(entity->call("go") == Variant(false));
	Input::get_singleton()->action_release("graph_test_jump");
	CHECK(entity->call("go") == Variant(true));
	heap_delete(entity);
	InputMap::get_singleton()->erase_action("graph_test_jump");
}

void collect_print(void *in_text, const String &in_string_arg, bool in_error_arg, bool in_rich) {
	*static_cast<String *>(in_text) += in_string_arg;
}

TEST_CASE("[Stage][GraphScript] Print writes its text to the log and goes on") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "print");
	graph.set(2, "text", "\"hello graph\"");
	add_return_value(graph, 3, "9");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);

	String text;
	PrintHandlerList handler;
	handler.printfunc = collect_print;
	handler.userdata = &text;
	add_print_handler(&handler);
	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(9));
	remove_print_handler(&handler);
	CHECK(text.contains("hello graph"));
	heap_delete(entity);
}

} // namespace TestGraphSteps
