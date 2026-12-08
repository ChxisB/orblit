/**************************************************************************/
/*  test_graph_exports.h                                                  */

#pragma once

#include "test_graph_functions.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/script_language.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/entity_spatial.h"
#include "tests/test_utils.h"

namespace TestGraphExports {

using TestGraphFunctions::entry_text;
using TestGraphFunctions::list_text;
using TestGraphScriptRun::attach;
using TestGraphScriptRun::Graph;

constexpr int RUN = 0;

Ref<GraphScript> make_speed_script() {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("speed", Variant::FLOAT) == OK);
	CHECK(script->set_variable_exported("speed", true) == OK);
	CHECK(script->set_variable_default("speed", "2.5") == OK);
	return script;
}

int find_property(const List<PropertyInfo> &in_list_arg, const String &in_name_arg) {
	int index = 0;
	for (const PropertyInfo &property : in_list_arg) {
		if (property.name == in_name_arg) {
			return index;
		}
		index++;
	}
	return -1;
}

bool has_warning(const Array &in_warnings, const String &in_kind, const String &in_name_arg) {
	for (const Variant &value : in_warnings) {
		const Dictionary warning = value;
		if (warning["kind"] == Variant(in_kind) && warning["name"] == Variant(in_name_arg)) {
			return true;
		}
	}
	return false;
}

#ifdef TOOLS_ENABLED
// Makes the engine behave as the editor does: a script that is not a tool is not run.
struct EditorScripting {
	EditorScripting() {
		ScriptSystem::set_scripting_enabled(false);
		Engine::get_singleton()->set_editor_hint(true);
	}
	~EditorScripting() {
		ScriptSystem::set_scripting_enabled(true);
		Engine::get_singleton()->set_editor_hint(false);
	}
};
#endif // TOOLS_ENABLED

TEST_CASE("[Stage][GraphScript] An exported variable lists its hint and group, and edits survive a reload") {
	Ref<GraphScript> script = make_speed_script();
	CHECK(script->set_variable_hint("speed", PROPERTY_HINT_RANGE, "0,10,0.5") == OK);
	CHECK(script->set_variable_info("speed", "Movement", "How fast it goes.") == OK);

	List<PropertyInfo> properties;
	script->get_script_property_list(&properties);
	const int group = find_property(properties, "Movement");
	const int speed = find_property(properties, "speed");
	REQUIRE(group >= 0);
	REQUIRE(speed == group + 1);
	for (const PropertyInfo &property : properties) {
		if (property.name == "Movement") {
			CHECK((property.usage & PROPERTY_USAGE_GROUP) != 0);
		}
		if (property.name == "speed") {
			CHECK(property.hint == PROPERTY_HINT_RANGE);
			CHECK(property.hint_string == "0,10,0.5");
		}
	}

	Entity *entity = attach(script);
	CHECK(entity->get("speed") == Variant(2.5));
	entity->set("speed", 7.0);
	CHECK(script->reload() == OK);
	CHECK(entity->get("speed") == Variant(7.0));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] The hint, group and description of a variable are checked and saved") {
	Ref<GraphScript> script = make_speed_script();
	CHECK(script->set_variable_hint("speed", PROPERTY_HINT_MAX, "") == ERR_INVALID_PARAMETER);
	CHECK(script->set_variable_hint("speed", -1, "") == ERR_INVALID_PARAMETER);
	CHECK(script->set_variable_hint("missing", PROPERTY_HINT_NONE, "") == ERR_DOES_NOT_EXIST);
	CHECK(script->set_variable_info("missing", "", "") == ERR_DOES_NOT_EXIST);

	// A plain variable keeps the four keys older files have.
	const Dictionary plain = Array(script->get_variables())[0];
	CHECK(plain.size() == 4);

	CHECK(script->set_variable_hint("speed", PROPERTY_HINT_RANGE, "0,10") == OK);
	CHECK(script->set_variable_info("speed", "Movement", "How fast it goes.") == OK);
	const String path = TestUtils::get_temp_path("exports.ograph");
	CHECK(ResourceSaver::save(script, path) == OK);
	Ref<GraphScript> loaded = ResourceLoader::load(path, "", ResourceLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_variables() == script->get_variables());
	CHECK(loaded->get_variable("speed")->category == "Movement");
	CHECK(loaded->get_variable("speed")->description == "How fast it goes.");
	CHECK(loaded->get_variable("speed")->hint_string == "0,10");
}

TEST_CASE("[Stage][GraphScript] A variable typed as an entity class keeps its link through a prefab") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("target", Variant::OBJECT) == OK);
	CHECK(script->set_variable_exported("target", true) == OK);
	CHECK(script->set_variable_hint("target", PROPERTY_HINT_ENTITY_TYPE, "Entity3D") == OK);
	List<PropertyInfo> properties;
	script->get_script_property_list(&properties);
	REQUIRE(find_property(properties, "target") >= 0);
	for (const PropertyInfo &property : properties) {
		if (property.name == "target") {
			CHECK(property.hint == PROPERTY_HINT_ENTITY_TYPE);
			CHECK(property.hint_string == "Entity3D");
		}
	}

	Entity *root = attach(script);
	Entity3D *target = heap_new(Entity3D);
	target->set_name("Target");
	root->add_child(target);
	target->set_owner(root);
	root->set("target", target);
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(root) == OK);
	Entity *copy = prefab->instantiate();
	REQUIRE(copy != nullptr);
	const Object *linked = copy->get("target");
	CHECK(linked == copy->get_entity(EntityPath("Target")));
	CHECK(linked != target);
	heap_delete(copy);
	heap_delete(root);
}

TEST_CASE("[GraphScript] A new type drops the class of a variable and keeps another hint") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("look", Variant::OBJECT) == OK);
	CHECK(script->set_variable_hint("look", PROPERTY_HINT_RESOURCE_TYPE, "Material") == OK);
	CHECK(script->set_variable_type("look", Variant::OBJECT) == OK);
	CHECK(script->get_variable("look")->hint_string == "Material");

	CHECK(script->set_variable_type("look", Variant::INT) == OK);
	CHECK(script->get_variable("look")->hint == PROPERTY_HINT_NONE);
	CHECK(script->get_variable("look")->hint_string.is_empty());

	CHECK(script->add_variable("speed", Variant::INT) == OK);
	CHECK(script->set_variable_hint("speed", PROPERTY_HINT_RANGE, "0,10") == OK);
	CHECK(script->set_variable_type("speed", Variant::FLOAT) == OK);
	CHECK(script->get_variable("speed")->hint == PROPERTY_HINT_RANGE);
	CHECK(script->get_variable("speed")->hint_string == "0,10");
}

// A placeholder exists only in an editor build.
#ifdef TOOLS_ENABLED
TEST_CASE("[Stage][GraphScript] A placeholder lists the exports and follows edits") {
	Ref<GraphScript> script = make_speed_script();
	CHECK(script->add_variable("hidden", Variant::INT) == OK);

	Entity *entity = heap_new(Entity);
	ScriptInstance *placeholder = script->placeholder_instance_create(entity);
	REQUIRE(placeholder != nullptr);
	CHECK(placeholder->is_placeholder());
	List<PropertyInfo> properties;
	placeholder->get_property_list(&properties);
	CHECK(find_property(properties, "speed") >= 0);

	CHECK(script->add_variable("lives", Variant::INT) == OK);
	CHECK(script->set_variable_exported("lives", true) == OK);
	properties.clear();
	placeholder->get_property_list(&properties);
	CHECK(find_property(properties, "lives") >= 0);

	heap_delete(placeholder);
	heap_delete(entity);
	// The script drops the placeholder when it is deleted, so this edit has nobody to tell.
	CHECK(script->remove_variable("lives") == OK);
}

TEST_CASE("[Stage][GraphScript] An entity in the editor holds a placeholder and not a running script") {
	Ref<GraphScript> script = make_speed_script();
	{
		EditorScripting editor;
		CHECK_FALSE(script->can_instantiate());
		Entity *entity = attach(script);
		REQUIRE(entity->get_script_instance() != nullptr);
		CHECK(entity->get_script_instance()->is_placeholder());
		CHECK(entity->get("speed") == Variant(2.5));
		heap_delete(entity);
	}
	CHECK(script->can_instantiate());
}
#endif // TOOLS_ENABLED

TEST_CASE("[Stage][GraphScript] A reload with a renamed variable drops its value and keeps the others") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("a", Variant::INT) == OK);
	CHECK(script->add_variable("b", Variant::INT) == OK);
	CHECK(script->add_variable("c", Variant::INT) == OK);
	Entity *entity = attach(script);
	entity->set("a", 5);
	entity->set("b", 6);
	entity->set("c", 7);

	// "a" is renamed, "b" keeps its name and changes type, "c" is untouched.
	Array variables = script->get_variables();
	Dictionary first = variables[0];
	first["name"] = "renamed";
	Dictionary second = variables[1];
	second["type"] = int(Variant::STRING);
	second["default"] = String();
	script->set_variables(variables);

	CHECK(entity->get("renamed") == Variant(0));
	CHECK(entity->get("b") == Variant(String()));
	CHECK(entity->get("c") == Variant(7));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A base type limits the objects a script goes on") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->get_instance_base_type() == StringName());
	script->set_base_type("Entity");
	CHECK(script->get_instance_base_type() == StringName("Entity"));

	Entity *entity = attach(script);
	CHECK(entity->get_script_instance() != nullptr);
	heap_delete(entity);

	Ref<Resource> resource;
	resource.instantiate();
	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		resource->set_script(script);
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(resource->get_script_instance() == nullptr);

	{
		ErrorDetector errors;
		MUTE_ERROR_PRINTING;
		script->set_base_type("NoSuchClass");
		UNMUTE_ERROR_PRINTING;
		CHECK(errors.has_error);
	}
	CHECK(script->get_instance_base_type() == StringName("Entity"));

	const String path = TestUtils::get_temp_path("base_type.ograph");
	CHECK(ResourceSaver::save(script, path) == OK);
	Ref<GraphScript> loaded = ResourceLoader::load(path, "", ResourceLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_instance_base_type() == StringName("Entity"));
}

TEST_CASE("[GraphScript] The language offers one empty graph per base type") {
	GraphScriptLanguage *language = GraphScriptLanguage::get_singleton();
	CHECK(language->is_using_templates());

	const Vector<ScriptLanguage::ScriptTemplate> templates = language->get_built_in_templates("Entity");
	REQUIRE(templates.size() == 1);
	CHECK(templates[0].inherit == "Entity");
	CHECK_FALSE(templates[0].name.is_empty());

	Ref<GraphScript> made = language->make_template(templates[0].content, "Player", "Entity");
	REQUIRE(made.is_valid());
	CHECK(made->get_instance_base_type() == StringName("Entity"));
	CHECK(made->get_functions().is_empty());

	// The dialog passes a quoted path when the base is another script, and no graph has one.
	Ref<GraphScript> from_path = language->make_template(String(), "Player", "\"res://base.ograph\"");
	REQUIRE(from_path.is_valid());
	CHECK(from_path->get_instance_base_type() == StringName());
}

TEST_CASE("[GraphScript] Variable and function descriptions reach the documentation") {
#ifdef TOOLS_ENABLED
	Ref<GraphScript> script = make_speed_script();
	CHECK(script->set_variable_info("speed", "", "How fast it goes.") == OK);
	Graph graph(script, "go");
	graph.add(1, "entry");
	graph.set(1, "description", "\"Starts moving.\"");

	// A script that was never saved has no name to document under.
	CHECK(script->get_documentation().is_empty());
	const String path = TestUtils::get_temp_path("Mover.ograph");
	CHECK(ResourceSaver::save(script, path) == OK);
	script->set_path(path, true);

	const Vector<DocData::ClassDoc> docs = script->get_documentation();
	REQUIRE(docs.size() == 1);
	CHECK(docs[0].name == "Mover");
	CHECK(script->get_doc_class_name() == StringName("Mover"));
	REQUIRE(docs[0].properties.size() == 1);
	CHECK(docs[0].properties[0].name == "speed");
	CHECK(docs[0].properties[0].description == "How fast it goes.");
	REQUIRE(docs[0].methods.size() == 1);
	CHECK(docs[0].methods[0].description == "Starts moving.");
#endif // TOOLS_ENABLED
}

TEST_CASE("[GraphScript] A variable no step reads or writes is reported, unless it is exported or starts with an underscore") {
	Ref<GraphScript> script;
	script.instantiate();
	CHECK(script->add_variable("spare", Variant::INT) == OK);
	CHECK(script->add_variable("used", Variant::INT) == OK);
	CHECK(script->add_variable("_quiet", Variant::INT) == OK);
	CHECK(script->add_variable("shown", Variant::INT) == OK);
	CHECK(script->set_variable_exported("shown", true) == OK);
	Graph graph(script, "main");
	graph.add(1, "entry");
	graph.add_named(2, "set", "used");
	graph.wire(1, 0, 2, RUN);

	const Array warnings = script->get_warnings();
	CHECK(has_warning(warnings, "unused_variable", "spare"));
	CHECK_FALSE(has_warning(warnings, "unused_variable", "used"));
	CHECK_FALSE(has_warning(warnings, "unused_variable", "_quiet"));
	CHECK_FALSE(has_warning(warnings, "unused_variable", "shown"));
}

TEST_CASE("[GraphScript] A local that no step uses is reported, and the function flag turns it off") {
	Graph graph("main");
	graph.add(1, "entry");
	graph.set(1, "locals", list_text(entry_text("temp", Variant::INT), entry_text("count", Variant::INT)));
	graph.add_named(2, "local", "count");
	graph.add(3, "print");
	graph.wire(1, 0, 3, RUN);
	graph.wire(2, 0, 3, 1);

	CHECK(has_warning(graph.script->get_warnings(), "unused_local", "temp"));
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "unused_local", "count"));

	graph.set(1, "ignored_warnings", "[\"unused_local\"]");
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "unused_local", "temp"));
}

TEST_CASE("[GraphScript] A group that is not global is reported with the closest, and the function flag turns it off") {
	ProjectSettings::get_singleton()->add_global_group("graph_enemies", "");
	Graph graph("main");
	graph.add(1, "entry");
	graph.add(2, "entities_in_group");
	graph.set(2, "group", "\"graph_enemy\"");
	graph.add(3, "entities_in_group");
	graph.set(3, "group", "\"graph_enemies\"");
	graph.add(4, "print");
	graph.wire(1, 0, 4, RUN);
	graph.wire(2, 0, 4, 1);

	Array warnings = graph.script->get_warnings();
	CHECK(has_warning(warnings, "unknown_group", "graph_enemy"));
	CHECK_FALSE(has_warning(warnings, "unknown_group", "graph_enemies"));
	for (const Variant &value : warnings) {
		const Dictionary warning = value;
		if (warning["kind"] == Variant("unknown_group")) {
			CHECK(warning["step"] == Variant(2));
			CHECK(String(warning["text"]).contains("Did you mean 'graph_enemies'?"));
		}
	}

	graph.set(1, "ignored_warnings", "[\"unknown_group\"]");
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "unknown_group", "graph_enemy"));
	ProjectSettings::get_singleton()->remove_global_group("graph_enemies");
}

TEST_CASE("[GraphScript] An action the project does not declare still compiles, and warns with the closest") {
	ProjectSettings::get_singleton()->set_setting("input/graph_warn_crouch", Dictionary());
	Graph graph("main");
	graph.add(1, "entry");
	graph.add(2, "input_action");
	graph.set(2, "action", "\"graph_warn_crouh\"");
	graph.add(3, "input_action");
	graph.set(3, "action", "\"graph_warn_crouch\"");
	graph.add(4, "print");
	graph.wire(1, 0, 4, RUN);
	graph.wire(2, 0, 4, 1);
	CHECK_MESSAGE(graph.script->reload() == OK, graph.script->get_error().utf8().get_data());

	Array warnings = graph.script->get_warnings();
	CHECK(has_warning(warnings, "unknown_action", "graph_warn_crouh"));
	CHECK_FALSE(has_warning(warnings, "unknown_action", "graph_warn_crouch"));
	for (const Variant &value : warnings) {
		const Dictionary warning = value;
		if (warning["kind"] == Variant("unknown_action")) {
			CHECK(warning["step"] == Variant(2));
			CHECK(String(warning["text"]).contains("Did you mean 'graph_warn_crouch'?"));
		}
	}

	graph.set(1, "ignored_warnings", "[\"unknown_action\"]");
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "unknown_action", "graph_warn_crouh"));
	ProjectSettings::get_singleton()->set_setting("input/graph_warn_crouch", Variant());
}

TEST_CASE("[GraphScript] A step the start never reaches is reported, and the function flag turns it off") {
	Graph graph("main");
	graph.add(1, "entry");
	graph.add(2, "print");
	graph.set(2, "text", "\"reached\"");
	graph.add(3, "print");
	graph.set(3, "text", "\"alone\"");
	graph.wire(1, 0, 2, RUN);

	const Array warnings = graph.script->get_warnings();
	REQUIRE(warnings.size() == 1);
	const Dictionary warning = warnings[0];
	CHECK(warning["kind"] == Variant("unreachable_step"));
	CHECK(warning["function"] == Variant("main"));
	CHECK(warning["step"] == Variant(3));

	graph.set(1, "ignored_warnings", "[\"unreachable_step\"]");
	CHECK(graph.script->get_warnings().is_empty());
}

TEST_CASE("[GraphScript] An argument or local named like a variable is reported, and the function flag turns it off") {
	Graph graph("main");
	graph.variable("speed", Variant::INT);
	graph.add(1, "entry");
	graph.set(1, "arguments", list_text(entry_text("speed", Variant::INT)));
	graph.set(1, "locals", list_text(entry_text("lives", Variant::INT)));
	graph.variable("lives", Variant::INT);

	const Array warnings = graph.script->get_warnings();
	CHECK(has_warning(warnings, "shadowed_name", "speed"));
	CHECK(has_warning(warnings, "shadowed_name", "lives"));

	graph.set(1, "ignored_warnings", "[\"shadowed_name\"]");
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "shadowed_name", "speed"));
}

TEST_CASE("[GraphScript] A member named like one of the base class is reported, unless it overrides a virtual") {
	Graph graph("get_parent");
	graph.script->set_base_type("Entity");
	graph.add(1, "entry");
	Graph frame(graph.script, "_frame");
	frame.add(1, "entry");
	graph.variable("name", Variant::STRING_NAME);
	CHECK(graph.script->add_signal("started") == OK);

	const Array warnings = graph.script->get_warnings();
	CHECK(has_warning(warnings, "shadowed_member", "name"));
	CHECK(has_warning(warnings, "shadowed_member", "started"));
	CHECK(has_warning(warnings, "shadowed_member", "get_parent"));
	CHECK_FALSE(has_warning(warnings, "shadowed_member", "_frame"));

	graph.set(1, "ignored_warnings", "[\"shadowed_member\"]");
	CHECK_FALSE(has_warning(graph.script->get_warnings(), "shadowed_member", "name"));
}

TEST_CASE("[GraphScript] A member of a script with no base type is checked against Object") {
	Graph graph("get_class");
	graph.add(1, "entry");

	CHECK(has_warning(graph.script->get_warnings(), "shadowed_member", "get_class"));
}

// A function that runs one Call function step to the named function.
void add_call(Graph &in_graph, const String &in_callee) {
	in_graph.add(1, "entry");
	in_graph.add(2, "call_function");
	in_graph.set(2, "function", "\"" + in_callee + "\"");
	in_graph.wire(1, 0, 2, RUN);
}

TEST_CASE("[GraphScript] A call that runs on past a function that waits is reported, and the function flag turns it off") {
	Graph pause("pause");
	pause.add(1, "entry");
	pause.add(2, "wait");
	pause.set(2, "seconds", "1.0");
	pause.wire(1, 0, 2, RUN);
	Graph relay(pause.script, "relay");
	add_call(relay, "pause");
	relay.set(2, "wait", "true");
	Graph main(pause.script, "main");
	add_call(main, "relay");

	// "relay" waits only through its call, so the call to it is reported.
	CHECK(has_warning(pause.script->get_warnings(), "unwaited_call", "relay"));
	CHECK_FALSE(has_warning(pause.script->get_warnings(), "unwaited_call", "pause"));

	// A call that does not wait ends its function at once, so a call to that function is not reported.
	relay.set(2, "wait", "false");
	CHECK(has_warning(pause.script->get_warnings(), "unwaited_call", "pause"));
	CHECK_FALSE(has_warning(pause.script->get_warnings(), "unwaited_call", "relay"));

	relay.set(1, "ignored_warnings", "[\"unwaited_call\"]");
	CHECK_FALSE(has_warning(pause.script->get_warnings(), "unwaited_call", "pause"));
}

TEST_CASE("[GraphScript] A function that does not compile gives no warnings of its own") {
	Graph graph("main");
	graph.add(1, "entry");
	graph.add(2, "print");
	graph.set(2, "text", "\"x\"");
	CHECK(graph.script->set_step_parameter("main", 1, "arguments", "5") == OK);
	CHECK_FALSE(graph.script->is_script_valid());
	CHECK(graph.script->get_warnings().is_empty());
}

} // namespace TestGraphExports
