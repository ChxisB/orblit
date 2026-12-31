/**************************************************************************/
/*  test_graph_reflect.h                                                  */

#pragma once

#include "../graph_step_catalogue.h"
#include "test_graph_script_run.h"

#include "core/config/engine.h"
#include "core/object/object.h"
#include "scene/stage/entity.h"

namespace TestGraphReflect {

using TestGraphScriptRun::attach;
using TestGraphScriptRun::Graph;

// Port numbers follow the port lists that graph_step_reflect.cpp derives. A flow step has
// the run input first. A pure step has none.
constexpr int RUN = 0;
constexpr int THEN = 0;
constexpr int OUT_PORT = 0;
constexpr int VALUE = 1;
constexpr int FLOW_TARGET = 1;
constexpr int FLOW_ARGUMENT = 2;
constexpr int PARENT_ARGUMENT = 1;
constexpr int FLOW_RESULT = 1;
constexpr int PURE_TARGET = 0;
constexpr int NEW_OBJECT = 1;
constexpr int FREE_OBJECT = 1;

String quoted(const String &in_text) {
	return "\"" + in_text + "\"";
}

// Adds a step that names a class and one member of it.
void add_member(Graph &in_graph, int in_id_arg, const String &in_kind, const String &in_class, const char *in_parameter, const String &in_member) {
	in_graph.add(in_id_arg, in_kind);
	in_graph.set(in_id_arg, "class", quoted(in_class));
	in_graph.set(in_id_arg, in_parameter, quoted(in_member));
}

void add_method(Graph &in_graph, int in_id_arg, const String &in_kind, const String &in_class, const String &in_method) {
	add_member(in_graph, in_id_arg, in_kind, in_class, "method", in_method);
}

// Adds a Return step that gives the output of another step.
void add_return(Graph &in_graph, int in_id_arg, int in_from, int in_port_arg) {
	in_graph.add(in_id_arg, "return");
	in_graph.wire(in_from, in_port_arg, in_id_arg, VALUE);
}

int64_t id_of(Entity *in_entity) {
	return int64_t(in_entity->get("id"));
}

// Makes an object of a class, stores its id in the variable "id" and frees it.
Entity *attach_new_and_free(Graph &in_graph, const String &in_class) {
	in_graph.variable("id", Variant::INT);
	in_graph.add(1, "entry");
	in_graph.add(2, "new");
	in_graph.set(2, "class", quoted(in_class));
	add_method(in_graph, 3, "query_method", "Object", "get_instance_id");
	in_graph.add_named(4, "set", "id");
	in_graph.add(5, "free");
	in_graph.wire(1, THEN, 2, RUN);
	in_graph.wire(2, THEN, 4, RUN);
	in_graph.wire(4, THEN, 5, RUN);
	in_graph.wire(2, NEW_OBJECT, 3, PURE_TARGET);
	in_graph.wire(3, OUT_PORT, 4, VALUE);
	in_graph.wire(2, NEW_OBJECT, 5, FREE_OBJECT);
	return attach(in_graph.script);
}

bool has_entry(const Vector<GraphStepEntry> &in_entries, const String &in_kind, const String &in_group_arg, const char *in_parameter, const String &in_member) {
	for (const GraphStepEntry &entry : in_entries) {
		if (entry.kind == StringName(in_kind) && entry.group == in_group_arg && String(entry.parameters.get(in_parameter, "")) == in_member) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[Stage][GraphScript] Call method runs a method of another entity and a query reads it back") {
	Graph graph("go");
	graph.variable("other", Variant::OBJECT);
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "set_name");
	graph.set(2, "argument_0", quoted("Renamed"));
	graph.add_named(3, "get", "other");
	add_method(graph, 4, "query_method", "Entity", "get_name");
	add_return(graph, 5, 4, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_TARGET);
	graph.wire(3, OUT_PORT, 4, PURE_TARGET);
	graph.wire(2, THEN, 5, RUN);

	Entity *entity = attach(graph.script);
	Entity *other = heap_new(Entity);
	entity->set("other", other);
	CHECK(String(entity->call("go")) == "Renamed");
	CHECK(other->get_name() == StringName("Renamed"));
	heap_delete(other);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A call with no target wired runs on the owner of the script") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "query_method", "Entity", "get_child_count");
	add_return(graph, 3, 2, OUT_PORT);
	graph.wire(1, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	entity->add_child(heap_new(Entity));
	entity->add_child(heap_new(Entity));
	CHECK(entity->call("go") == Variant(2));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A call to a singleton's class runs on the singleton when no target is wired") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Engine", "set_max_fps");
	graph.set(2, "argument_0", "77");
	add_method(graph, 3, "query_method", "Engine", "get_max_fps");
	add_return(graph, 4, 3, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 4, RUN);

	Entity *entity = attach(graph.script);
	const int before = Engine::get_singleton()->get_max_fps();
	ErrorDetector errors;
	CHECK(entity->call("go") == Variant(77));
	CHECK(Engine::get_singleton()->get_max_fps() == 77);
	CHECK_FALSE(errors.has_error);
	Engine::get_singleton()->set_max_fps(before);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A property of a singleton's class is written on the singleton when no target is wired") {
	Graph graph("go");
	graph.add(1, "entry");
	add_member(graph, 2, "set_property", "Engine", "property", "max_fps");
	graph.set(2, "value", "77");
	add_member(graph, 3, "get_property", "Engine", "property", "max_fps");
	add_return(graph, 4, 3, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 4, RUN);

	Entity *entity = attach(graph.script);
	const int before = Engine::get_singleton()->get_max_fps();
	CHECK(entity->call("go") == Variant(77));
	CHECK(Engine::get_singleton()->get_max_fps() == 77);
	Engine::get_singleton()->set_max_fps(before);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A wired target that holds nothing is an error and does not run on the owner") {
	Graph graph("go");
	graph.variable("other", Variant::OBJECT);
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "set_name");
	graph.set(2, "argument_0", quoted("Renamed"));
	graph.add_named(3, "get", "other");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_TARGET);

	Entity *entity = attach(graph.script);
	entity->set_name("Original");
	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(entity->get_name() == StringName("Original"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call method passes the extra arguments of a method that takes any number") {
	Graph graph("go");
	graph.variable("other", Variant::OBJECT);
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Object", "call");
	graph.add_named(3, "get", "other");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_TARGET);
	CHECK(graph.script->set_step_pins(graph.function, 2, 1) == OK);
	graph.set(2, "argument_0", quoted("set_name"));
	graph.set(2, "extra0", quoted("ViaCall"));

	Entity *entity = attach(graph.script);
	Entity *other = heap_new(Entity);
	entity->set("other", other);
	entity->call("go");
	CHECK(other->get_name() == StringName("ViaCall"));
	heap_delete(other);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A failed call ends the function and names the step") {
	Graph graph("go");
	graph.variable("after", Variant::INT);
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "get_child_count");
	graph.add_named(3, "set", "after");
	graph.set(3, "value", "1");
	graph.add(4, "constant");
	graph.set(4, "value", "5");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);
	// A number is no object, so the call has nothing to run on.
	graph.wire(4, OUT_PORT, 2, FLOW_TARGET);

	Entity *entity = attach(graph.script);
	ErrorDetector errors;
	MUTE_ERROR_PRINTING;
	entity->call("go");
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.has_error);
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("step 2"));
	CHECK(entity->get("after") == Variant(0));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Set property and get property write and read a property") {
	Graph graph("go");
	graph.add(1, "entry");
	add_member(graph, 2, "set_property", "Entity", "property", "run_priority");
	graph.set(2, "value", "7");
	add_member(graph, 3, "get_property", "Entity", "property", "run_priority");
	add_return(graph, 4, 3, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 4, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(7));
	CHECK(entity->get("run_priority") == Variant(7));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Emit reaches a function that Connect attached to the signal") {
	Graph graph("go");
	CHECK(graph.script->add_signal("ping") == OK);
	graph.variable("heard", Variant::INT);
	Graph listener(graph.script, "on_ping");
	listener.add(1, "entry");
	listener.add_named(2, "set", "heard");
	listener.set(2, "value", "1");
	listener.wire(1, THEN, 2, RUN);
	graph.add(1, "entry");
	graph.add(2, "connect");
	graph.set(2, "signal", quoted("ping"));
	graph.set(2, "method", quoted("on_ping"));
	graph.add(3, "emit");
	graph.set(3, "signal", quoted("ping"));
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	entity->call("go");
	CHECK(entity->get("heard") == Variant(1));
	// A second run connects the same pair again, and that is fine.
	entity->set("heard", 0);
	{
		ErrorDetector errors;
		entity->call("go");
		CHECK_FALSE(errors.has_error);
	}
	CHECK(entity->get("heard") == Variant(1));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Emit on sends a signal of a class from another object") {
	Graph graph("go");
	graph.variable("heard", Variant::INT);
	Graph listener(graph.script, "on_renamed");
	listener.add(1, "entry");
	listener.add_named(2, "set", "heard");
	listener.set(2, "value", "1");
	listener.wire(1, THEN, 2, RUN);
	graph.add(1, "entry");
	graph.add(2, "connect");
	graph.set(2, "signal", quoted("renamed"));
	graph.set(2, "method", quoted("on_renamed"));
	graph.add(3, "emit_on");
	graph.set(3, "class", quoted("Entity"));
	graph.set(3, "signal", quoted("renamed"));
	graph.add(4, "self");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);
	graph.wire(4, OUT_PORT, 2, 1);
	graph.wire(4, OUT_PORT, 3, FLOW_TARGET);

	Entity *entity = attach(graph.script);
	entity->call("go");
	CHECK(entity->get("heard") == Variant(1));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call builtin runs methods of a string and of an array") {
	Graph graph("go");
	graph.variable("list", Variant::ARRAY);
	graph.variable("shout", Variant::STRING);
	graph.add(1, "entry");
	graph.add(2, "call_builtin");
	graph.set(2, "type", quoted("Array"));
	graph.set(2, "method", quoted("append"));
	graph.set(2, "argument_0", "5");
	graph.add_named(3, "get", "list");
	graph.add(4, "query_builtin");
	graph.set(4, "type", quoted("String"));
	graph.set(4, "method", quoted("to_upper"));
	graph.set(4, "target", quoted("abc"));
	graph.add_named(5, "set", "shout");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_TARGET);
	graph.wire(2, THEN, 5, RUN);
	graph.wire(4, OUT_PORT, 5, VALUE);

	Entity *entity = attach(graph.script);
	entity->call("go");
	const Array list = entity->get("list");
	REQUIRE(list.size() == 1);
	CHECK(list[0] == Variant(5));
	CHECK(entity->get("shout") == Variant("ABC"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A step that changes a constant array does not change the constant") {
	Graph graph("go");
	graph.variable("count", Variant::INT);
	graph.add(1, "entry");
	graph.add(2, "call_builtin");
	graph.set(2, "type", quoted("Array"));
	graph.set(2, "method", quoted("append"));
	graph.set(2, "argument_0", "5");
	graph.add(3, "constant");
	graph.set(3, "value", "[1]");
	graph.add(4, "query_builtin");
	graph.set(4, "type", quoted("Array"));
	graph.set(4, "method", quoted("size"));
	graph.add_named(5, "set", "count");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_TARGET);
	graph.wire(3, OUT_PORT, 4, PURE_TARGET);
	graph.wire(2, THEN, 5, RUN);
	graph.wire(4, OUT_PORT, 5, VALUE);

	Entity *entity = attach(graph.script);
	entity->call("go");
	entity->call("go");
	CHECK(entity->get("count") == Variant(1));
	heap_delete(entity);
}

TEST_CASE("[GraphScript] Call builtin refuses a method that changes a type copied into the step") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "call_builtin");
	graph.set(2, "type", quoted("String"));
	graph.set(2, "method", quoted("erase"));

	CHECK(graph.script->get_error().contains("step 2"));
}

TEST_CASE("[Stage][GraphScript] Call utility and query utility run utility functions") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "call_utility");
	graph.set(2, "function", quoted("randomize"));
	graph.add(3, "query_utility");
	graph.set(3, "function", quoted("maxi"));
	graph.set(3, "argument_0", "3");
	graph.set(3, "argument_1", "8");
	add_return(graph, 4, 3, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 4, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(8));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call static runs a static method of a class") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_static", "JSON", "stringify");
	graph.set(2, "argument_0", "[1, 2]");
	add_return(graph, 3, 2, FLOW_RESULT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant("[1,2]"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] New then Free makes an object and deletes it at once") {
	Graph graph("go");
	Entity *entity = attach_new_and_free(graph, "Object");
	entity->call("go");
	CHECK(ObjectRegistry::get_instance(ObjectID(uint64_t(id_of(entity)))) == nullptr);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Free queues an entity instead of deleting it in the middle of a frame") {
	Graph graph("go");
	Entity *entity = attach_new_and_free(graph, "Entity");
	entity->call("go");
	Object *made = ObjectRegistry::get_instance(ObjectID(uint64_t(id_of(entity))));
	REQUIRE(made != nullptr);
	CHECK(made->is_queued_for_deletion());
	heap_delete(made);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Free refuses an object that counts its references") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "new");
	graph.set(2, "class", quoted("RefCounted"));
	graph.add(3, "free");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);
	graph.wire(2, NEW_OBJECT, 3, FREE_OBJECT);

	Entity *entity = attach(graph.script);
	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("step 3"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call function runs another function of the script and reads its result") {
	Graph graph("go");
	Graph helper(graph.script, "helper");
	helper.add(1, "entry");
	helper.add(2, "return");
	helper.set(2, "value", "9");
	helper.wire(1, THEN, 2, RUN);
	graph.add(1, "entry");
	graph.add(2, "call_function");
	graph.set(2, "function", quoted("helper"));
	add_return(graph, 3, 2, FLOW_RESULT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(2, THEN, 3, RUN);

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(9));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A function that calls itself stops at the depth limit") {
	Graph graph("go");
	graph.add(1, "entry");
	graph.add(2, "call_function");
	graph.set(2, "function", quoted("go"));
	graph.wire(1, THEN, 2, RUN);

	Entity *entity = attach(graph.script);
	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("deeper"));
	heap_delete(entity);
}

TEST_CASE("[GraphScript] A wire whose type cannot convert fails to compile") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "set_name");
	graph.add(3, "make_array");
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_ARGUMENT);

	const String error = graph.script->get_error();
	CHECK(error.contains("step 2"));
	CHECK(error.contains("needs a StringName"));
}

TEST_CASE("[GraphScript] A value typed in by hand must convert to the type of its input") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "set_name");
	graph.set(2, "argument_0", "[1]");
	graph.wire(1, THEN, 2, RUN);

	const String error = graph.script->get_error();
	CHECK(error.contains("step 2"));
	CHECK(error.contains("needs a StringName"));
#ifdef DEBUG_ENABLED
	// Method argument names are compiled out without DEBUG_ENABLED.
	CHECK(error.contains("'name'"));
#endif // DEBUG_ENABLED
}

TEST_CASE("[GraphScript] A query step refuses a method that changes something") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "query_method", "Entity", "set_name");
	graph.set(2, "argument_0", quoted("x"));

	CHECK(graph.script->get_error().contains("step 2"));
}

TEST_CASE("[GraphScript] A step that names a class or method this build lacks fails to compile") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "NoSuchClass", "go");
	CHECK(graph.script->get_error().contains("NoSuchClass"));

	graph.set(2, "class", quoted("Entity"));
	graph.set(2, "method", quoted("no_such_method"));
	CHECK(graph.script->get_error().contains("no_such_method"));
}

TEST_CASE("[GraphScript] Changing the method of a step drops the wires its new ports cannot hold") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_method", "Entity", "set_name");
	graph.add(3, "constant");
	graph.set(3, "value", quoted("x"));
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, FLOW_ARGUMENT);
	CHECK(graph.script->get_function(graph.function)->get_wire_count() == 2);

	graph.set(2, "method", quoted("get_name"));
	CHECK(graph.script->get_function(graph.function)->get_wire_count() == 1);
	CHECK(graph.script->get_error().is_empty());
}

TEST_CASE("[GraphScript] A saved wire on a step whose class is missing survives a load") {
	GraphFunction function("go");
	CHECK(function.add_step(1, "entry") == OK);
	CHECK(function.add_step(2, "call_method") == OK);
	CHECK(function.set_step_parameter(2, "class", "Entity") == OK);
	CHECK(function.set_step_parameter(2, "method", "get_name") == OK);
	CHECK(function.connect_steps({ 1, 0, 2, 0 }) == OK);

	Dictionary saved = function.to_dictionary();
	const Array steps = saved["steps"];
	const Dictionary step = steps[1];
	Dictionary parameters = step["parameters"];
	parameters["class"] = "Missing";

	GraphFunction loaded;
	CHECK(GraphFunction::from_dictionary(saved, loaded) == OK);
	CHECK(loaded.get_wire_count() == 1);
}

#ifndef SPATIAL_DISABLED
TEST_CASE("[GraphScript] The catalog finds a spatial method from a part of its name") {
	const Vector<GraphStepEntry> found = GraphStepCatalogue::find("translate", GraphWireFilter());
	CHECK(has_entry(found, "call_method", "Entity3D", "method", "translate"));
}

TEST_CASE("[GraphScript] The catalog offers a Set step for a vector only when the dragged wire is a vector") {
	GraphWireFilter vector;
	vector.dragged_from = GraphPinSide::OUTPUT;
	vector.type = Variant::VECTOR3;
	GraphWireFilter flag;
	flag.dragged_from = GraphPinSide::OUTPUT;
	flag.type = Variant::BOOL;

	CHECK(has_entry(GraphStepCatalogue::find("position", vector), "set_property", "Entity3D", "property", "position"));
	CHECK_FALSE(has_entry(GraphStepCatalogue::find("position", flag), "set_property", "Entity3D", "property", "position"));
}
#endif // SPATIAL_DISABLED

TEST_CASE("[GraphScript] The catalog lists the table steps for no text and the engine for some") {
	const Vector<GraphStepEntry> table = GraphStepCatalogue::find("", GraphWireFilter());
	bool has_branch = false;
	for (const GraphStepEntry &entry : table) {
		has_branch = has_branch || (entry.kind == StringName("branch") && entry.group == "Flow" && entry.label == "Branch");
		CHECK(String(entry.kind) != "call_method");
	}
	CHECK(has_branch);

	const Vector<GraphStepEntry> found = GraphStepCatalogue::find("count loop", GraphWireFilter());
	REQUIRE(found.size() >= 1);
	CHECK(found[0].kind == StringName("count_loop"));
}

TEST_CASE("[GraphScript] A label row gives a builtin method a plain name") {
	const Vector<GraphStepEntry> found = GraphStepCatalogue::find("add to array", GraphWireFilter());
	REQUIRE(found.size() >= 1);
	CHECK(found[0].kind == StringName("call_builtin"));
	CHECK(found[0].label == "Add to array");
	CHECK(String(found[0].parameters["type"]) == "Array");
	CHECK(String(found[0].parameters["method"]) == "append");
}

TEST_CASE("[Stage][GraphScript] The catalog offers an Operator step for each symbol, and each compiles") {
	CHECK(has_entry(GraphStepCatalogue::find("*", GraphWireFilter()), "operator", "Operators", "operator", "*"));
	CHECK(has_entry(GraphStepCatalogue::find("+", GraphWireFilter()), "operator", "Operators", "operator", "+"));
	CHECK(has_entry(GraphStepCatalogue::find("multiply", GraphWireFilter()), "operator", "Operators", "operator", "*"));

	int offered = 0;
	for (const GraphStepEntry &entry : GraphStepCatalogue::find("", GraphWireFilter())) {
		if (entry.kind != StringName("operator")) {
			continue;
		}
		CAPTURE(entry.label);
		offered++;
		Graph graph("go");
		graph.add(1, "entry");
		graph.add_operator(2, entry.parameters["operator"]);
		graph.set(2, "a", "1");
		graph.set(2, "b", "1");
		CHECK(graph.script->reload() == OK);
	}
	CHECK(offered == 21);
}

TEST_CASE("[GraphScript] The catalog offers a Set that combines, and every variable step holds a name to fill") {
	const Vector<GraphStepEntry> found = GraphStepCatalogue::find("+=", GraphWireFilter());
	CHECK(has_entry(found, "set", "Variables", "operator", "+"));
	CHECK(has_entry(found, "set_local", "Variables", "operator", "+"));

	int named = 0;
	for (const GraphStepEntry &entry : GraphStepCatalogue::find("", GraphWireFilter())) {
		if (entry.group == "Variables") {
			CAPTURE(entry.label);
			CHECK(entry.parameters.has("name"));
			named++;
		}
	}
	// Get, Local, and Set and Set local each plain and with four symbols.
	CHECK(named == 12);
}

TEST_CASE("[Stage][GraphScript] Call parent runs the engine's method and skips the function of the script") {
	// The function is named like the method it calls. A plain call would run itself again.
	Graph graph("set_name");
	graph.add(1, "entry");
	add_method(graph, 2, "call_parent", "Entity", "set_name");
	graph.set(2, "argument_0", quoted("Renamed"));
	graph.wire(1, THEN, 2, RUN);

	Entity *entity = attach(graph.script);
	entity->call("set_name");
	CHECK(entity->get_name() == StringName("Renamed"));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call parent on a class the owner is not fails the call") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_parent", "Resource", "set_name");
	graph.set(2, "argument_0", quoted("Renamed"));
	graph.wire(1, THEN, 2, RUN);

	Entity *entity = attach(graph.script);
	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		entity->call("go");
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(entity->get_name() == StringName());
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Call parent of a virtual method keeps the arguments it was given and does nothing") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_parent", "Entity", "_process");
	graph.set(2, "arguments", "[{\"name\": \"delta\", \"type\": 3}]");
	graph.add(3, "constant");
	graph.set(3, "value", "0.5");
	graph.add(4, "constant");
	graph.set(4, "value", "7");
	add_return(graph, 5, 4, OUT_PORT);
	graph.wire(1, THEN, 2, RUN);
	graph.wire(3, OUT_PORT, 2, PARENT_ARGUMENT);
	graph.wire(2, THEN, 5, RUN);
	CHECK(graph.script->get_error().is_empty());

	Entity *entity = attach(graph.script);
	CHECK(entity->call("go") == Variant(7));
	heap_delete(entity);
}

TEST_CASE("[GraphScript] Call parent needs a method the class has, or the arguments of a virtual one") {
	Graph graph("go");
	graph.add(1, "entry");
	add_method(graph, 2, "call_parent", "Entity", "no_such_method");
	CHECK(graph.script->get_error().contains("no_such_method"));

	graph.set(2, "method", quoted("_no_such_virtual"));
	graph.set(2, "arguments", "[]");
	CHECK(graph.script->get_error().is_empty());
}

} // namespace TestGraphReflect
