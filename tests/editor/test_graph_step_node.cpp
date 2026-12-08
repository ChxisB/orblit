/**************************************************************************/
/*  test_graph_step_node.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_graph_step_node)

#ifdef TOOLS_ENABLED

#include "core/io/json.h"
#include "core/io/resource.h"
#include "core/object/class_registry.h"
#include "editor/script/graph_step_node.h"
#include "editor/settings/editor_settings.h"

namespace TestGraphStepNode {

// The editor does not link the graph script module, so a build without it has nothing to draw.
static Ref<Resource> make_script() {
	if (!ClassRegistry::can_instantiate("GraphScript")) {
		return Ref<Resource>();
	}
	return Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("GraphScript")));
}

static Dictionary find_step(const Ref<Resource> &in_script, int in_id_arg) {
	const Dictionary document = JSON::parse_string(String(in_script->call("get_document")));
	const Dictionary function = Array(document["functions"])[0];
	for (const Variant &entry : Array(function["steps"])) {
		if (int(Dictionary(entry)["id"]) == in_id_arg) {
			return entry;
		}
	}
	return Dictionary();
}

TEST_CASE("[Editor][GraphScript] A step node is named after its step and has a slot for every port") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 7, "branch")) == OK);
	REQUIRE(int(script->call("move_step", "run", 7, 120.0f, 80.0f)) == OK);
	const Dictionary step = find_step(script, 7);
	REQUIRE_FALSE(step.is_empty());

	GraphStepNode *node = heap_new(GraphStepNode(step, HashSet<int>(), PackedStringArray(), GraphStepNodeCalls()));

	CHECK(node->get_name() == "s7");
	CHECK(GraphStepNode::get_step_id_of(node->get_name()) == 7);
	CHECK(node->get_position_offset() == Vector2(120, 80));
	// The port counts of a node are only worked out when it is laid out, so the slots are read instead.
	const int inputs = Array(step["inputs"]).size();
	const int outputs = Array(step["outputs"]).size();
	for (int row = 0; row < MAX(inputs, outputs); row++) {
		CHECK(node->is_slot_enabled_left(row) == (row < inputs));
		CHECK(node->is_slot_enabled_right(row) == (row < outputs));
	}

	heap_delete(node);
}

TEST_CASE("[Editor][GraphScript] A flow port is darker on a light editor than on a dark one") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 7, "branch")) == OK);
	const Dictionary step = find_step(script, 7);
	REQUIRE_FALSE(step.is_empty());

	const Variant old_base = GET_EDITOR_SETTING("interface/theme/base_color");
	EditorSettings::get_singleton()->set_manually("interface/theme/base_color", Color(0.1, 0.1, 0.1));
	GraphStepNode *on_dark = heap_new(GraphStepNode(step, HashSet<int>(), PackedStringArray(), GraphStepNodeCalls()));
	EditorSettings::get_singleton()->set_manually("interface/theme/base_color", Color(0.9, 0.9, 0.9));
	GraphStepNode *on_light = heap_new(GraphStepNode(step, HashSet<int>(), PackedStringArray(), GraphStepNodeCalls()));
	EditorSettings::get_singleton()->set_manually("interface/theme/base_color", old_base);

	CHECK(on_dark->get_slot_color_left(0).get_luminance() > on_light->get_slot_color_left(0).get_luminance());

	heap_delete(on_dark);
	heap_delete(on_light);
}

TEST_CASE("[Editor][GraphScript] A restored snapshot brings back a step the editor took away") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 3, "branch")) == OK);
	const String before = script->call("get_snapshot");

	REQUIRE(int(script->call("remove_step", "run", 3)) == OK);
	CHECK(find_step(script, 3).is_empty());

	REQUIRE(int(script->call("restore_snapshot", before)) == OK);
	CHECK_FALSE(find_step(script, 3).is_empty());
}

} // namespace TestGraphStepNode

#endif // TOOLS_ENABLED
