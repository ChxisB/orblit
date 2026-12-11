/**************************************************************************/
/*  test_connection_rules.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_connection_rules)

#ifdef TOOLS_ENABLED

#include "editor/scene/connection_rules.h"
#include "scene/stage/entity.h"

namespace TestConnectionRules {

static MethodInfo _method(const String &in_name, const Vector<PropertyInfo> &in_arguments) {
	MethodInfo method(in_name);
	method.arguments = in_arguments;
	return method;
}

TEST_CASE("[Editor][ConnectionRules] A signature spells out the type of every argument") {
	MethodInfo method = _method("changed", {
												   PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_CLASS_IS_ENUM, "Entity.ProcessMode"),
												   PropertyInfo(Variant::ARRAY, "items", PROPERTY_HINT_ARRAY_TYPE, "int"),
												   PropertyInfo(Variant::DICTIONARY, "map", PROPERTY_HINT_DICTIONARY_TYPE, "String;int"),
												   PropertyInfo(Variant::OBJECT, "who", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Entity"),
												   PropertyInfo(Variant::NIL, ""),
										   });

	PackedStringArray arguments;
	CHECK(connection_rules::signature(method, &arguments) == "changed(mode: Entity.ProcessMode, items: Array[int], map: Dictionary[String, int], who: Entity, arg4: Variant)");
	CHECK(arguments.size() == 5);

	method.flags |= METHOD_FLAG_VARARG;
	arguments.clear();
	CHECK(connection_rules::signature(method, &arguments).ends_with("arg4: Variant, ...)"));
	CHECK_MESSAGE(arguments.size() == 5, "The vararg marker is not an argument.");
}

TEST_CASE("[Editor][ConnectionRules] A typed signature is cut back to the method name") {
	CHECK(connection_rules::method_name_in("_on_pressed") == "_on_pressed");
	CHECK(connection_rules::method_name_in("_on_pressed (a: int)") == "_on_pressed");
}

TEST_CASE("[Editor][ConnectionRules] A callback name keeps only identifier characters") {
	CHECK(connection_rules::callback_name("My Entity!", "size_changed", "_on_{node_name}_{signal_name}") == "_on_my_entity_size_changed");
	// A digit cannot open a method name.
	CHECK(connection_rules::callback_name("2", "pressed", "{NodeName}_{signal_name}") == "_pressed");
}

TEST_CASE("[Editor][ConnectionRules] Delivered arguments are the kept signal arguments and the binds") {
	const MethodInfo signal = _method("moved", { PropertyInfo(Variant::INT, "a"), PropertyInfo(Variant::STRING, "b") });

	const Vector<connection_rules::DeliveredArgument> delivered = connection_rules::delivered_arguments(signal, 1, { Variant(2.0) });

	REQUIRE(delivered.size() == 2);
	CHECK(delivered[0].type == Variant::INT);
	CHECK(delivered[1].type == Variant::FLOAT);
}

TEST_CASE("[Editor][ConnectionRules] A filter matches method names") {
	connection_rules::MethodFilter filter;
	CHECK(filter.accepts(MethodInfo("any")));
	CHECK_FALSE(filter.accepts(MethodInfo("@inline_setter")));

	filter.search = "PRESS";
	CHECK(filter.accepts(MethodInfo("_on_pressed")));
	CHECK_FALSE(filter.accepts(MethodInfo("_on_toggled")));
}

TEST_CASE("[Editor][ConnectionRules] A filter can require compatible arguments") {
	connection_rules::MethodFilter filter;
	filter.match_arguments = true;
	filter.delivered = { { Variant::INT, StringName() } };

	CHECK_FALSE(filter.accepts(MethodInfo("none")));
	CHECK(filter.accepts(_method("number", { PropertyInfo(Variant::INT, "a") })));
	CHECK(filter.accepts(_method("anything", { PropertyInfo(Variant::NIL, "a") })));
	CHECK_FALSE(filter.accepts(_method("text", { PropertyInfo(Variant::STRING, "a") })));

	MethodInfo optional = _method("optional", { PropertyInfo(Variant::INT, "a"), PropertyInfo(Variant::INT, "b") });
	CHECK_FALSE(filter.accepts(optional));
	optional.default_arguments.push_back(0);
	CHECK(filter.accepts(optional));

	filter.delivered = { { Variant::OBJECT, "Entity" } };
	CHECK(filter.accepts(_method("base", { PropertyInfo(Variant::OBJECT, "a", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Object") })));
	CHECK_FALSE(filter.accepts(_method("other", { PropertyInfo(Variant::OBJECT, "a", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT, "Resource") })));

	const List<MethodInfo> accepted = filter.apply({ MethodInfo("none"), _method("anything", { PropertyInfo(Variant::NIL, "a") }) });
	CHECK(accepted.size() == 1);
}

TEST_CASE("[Editor][ConnectionRules] A connection row lists what changes the call") {
	SignalConnectionData connection;
	connection.method = "_on_done";
	CHECK(connection_rules::connection_label("Child", connection) == "Child :: _on_done()");

	connection.flags = Object::CONNECT_DEFERRED | Object::CONNECT_ONE_SHOT | Object::CONNECT_APPEND_SOURCE_OBJECT;
	connection.unbinds = 1;
	connection.binds = { 2, "three" };
	CHECK(connection_rules::connection_label("..", connection) == ".. :: _on_done() (deferred) (one-shot) unbinds(1) (source) binds(2, three)");
}

TEST_CASE("[Editor][ConnectionRules] A signal is named after the class that declares it") {
	Entity *entity = heap_new(Entity);

	CHECK(connection_rules::declaring_class_name(*entity, "renamed") == "Entity");
	CHECK(connection_rules::declaring_class_name(*entity, "script_changed") == "Object");
	CHECK(connection_rules::first_scripted_node(entity) == nullptr);
	CHECK(connection_rules::first_scripted_node(nullptr) == nullptr);

	heap_delete(entity);
}

} // namespace TestConnectionRules

#endif // TOOLS_ENABLED
