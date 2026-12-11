/**************************************************************************/
/*  test_visual_shader_group_builder.cpp                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_visual_shader_group_builder)

#ifdef TOOLS_ENABLED

#include "modules/rendering/visual_shader/editor/visual_shader_group_builder.h"
#include "modules/rendering/visual_shader/vs_nodes/visual_shader_nodes.h"

namespace TestVisualShaderGroupBuilder {

using namespace VisualShaderGroupBuilder;

// Chain of three nodes: a constant feeds op1, and op1 feeds op2.
struct Chain {
	Ref<ShaderGraph> graph;
	int constant_id = 1;
	int first_op_id = 2;
	int second_op_id = 3;
};

Chain make_chain() {
	Chain chain;
	chain.graph.instantiate();

	Ref<VisualShaderNodeFloatConstant> constant;
	constant.instantiate();
	chain.graph->add_node(constant, Vector2(0, 0), chain.constant_id);

	Ref<VisualShaderNodeFloatOp> first_op;
	first_op.instantiate();
	chain.graph->add_node(first_op, Vector2(200, 0), chain.first_op_id);

	Ref<VisualShaderNodeFloatOp> second_op;
	second_op.instantiate();
	chain.graph->add_node(second_op, Vector2(400, 0), chain.second_op_id);

	CHECK(chain.graph->connect_nodes(chain.constant_id, 0, chain.first_op_id, 0) == OK);
	CHECK(chain.graph->connect_nodes(chain.first_op_id, 0, chain.second_op_id, 0) == OK);
	return chain;
}

LocalVector<int> ids_of(std::initializer_list<int> in_ids) {
	LocalVector<int> ids;
	for (const int id : in_ids) {
		ids.push_back(id);
	}
	return ids;
}

HashSet<int> set_of(std::initializer_list<int> in_ids) {
	HashSet<int> ids;
	for (const int id : in_ids) {
		ids.insert(id);
	}
	return ids;
}

TEST_CASE("[Editor][VisualShader] A group port is found by its source output") {
	LocalVector<Port> ports;
	Port first;
	first.source_node = 4;
	first.source_port = 1;
	ports.push_back(first);
	Port second;
	second.source_node = 4;
	second.source_port = 2;
	ports.push_back(second);

	CHECK(find_port(ports, 4, 1) == 0);
	CHECK(find_port(ports, 4, 2) == 1);
	CHECK(find_port(ports, 4, 3) == -1);
	CHECK(find_port(ports, 5, 1) == -1);
}

TEST_CASE("[Editor][VisualShader] Whole shader nodes and group boundaries cannot be grouped") {
	CHECK(is_groupable(VisualShaderNodeFloatOp::get_static_class_name()));
	CHECK(is_groupable(VisualShaderNodeFloatConstant::get_static_class_name()));
	CHECK_FALSE(is_groupable(VisualShaderNodeFloatParameter::get_static_class_name()));
	CHECK_FALSE(is_groupable(VisualShaderNodeParameterRef::get_static_class_name()));
	CHECK_FALSE(is_groupable(VisualShaderNodeVaryingSetter::get_static_class_name()));
	CHECK_FALSE(is_groupable(VisualShaderNodeGroupInput::get_static_class_name()));
	CHECK_FALSE(is_groupable(VisualShaderNodeGroupOutput::get_static_class_name()));
}

TEST_CASE("[Editor][VisualShader] A node rectangle uses the stored size divided by the UI scale") {
	Ref<ShaderGraph> graph;
	graph.instantiate();

	Ref<VisualShaderNodeFrame> frame;
	frame.instantiate();
	frame->set_size(Size2(200, 100));
	graph->add_node(frame, Vector2(10, 20), 1);

	Ref<VisualShaderNodeFloatConstant> constant;
	constant.instantiate();
	graph->add_node(constant, Vector2(30, 40), 2);

	const Rect2 scaled = node_rect(graph, 1, 2.0f);
	CHECK(scaled.position == Vector2(10, 20));
	CHECK(scaled.size == Size2(100, 50));

	// A node that cannot be resized has no size of its own.
	const Rect2 fixed = node_rect(graph, 2, 2.0f);
	CHECK(fixed.position == Vector2(30, 40));
	CHECK(fixed.size == Size2());
}

TEST_CASE("[Editor][VisualShader] A selection that a path leaves and enters again closes a cycle") {
	const Chain chain = make_chain();

	CHECK(selection_closes_cycle(chain.graph, set_of({ chain.constant_id, chain.second_op_id })));
	CHECK_FALSE(selection_closes_cycle(chain.graph, set_of({ chain.constant_id, chain.first_op_id })));
	CHECK_FALSE(selection_closes_cycle(chain.graph, set_of({ chain.first_op_id, chain.second_op_id })));
	CHECK_FALSE(selection_closes_cycle(chain.graph, set_of({ chain.constant_id, chain.first_op_id, chain.second_op_id })));
}

TEST_CASE("[Editor][VisualShader] Gathering a selection finds the links that cross its border") {
	const Chain chain = make_chain();
	BuildData data;

	const String problem = gather(chain.graph, ids_of({ chain.first_op_id }), data);

	CHECK(problem.is_empty());
	CHECK(data.node_ids.size() == 1);
	CHECK(data.inner_connections.size() == 0);
	REQUIRE(data.incoming_connections.size() == 1);
	CHECK(data.incoming_connections[0].from_node == chain.constant_id);
	REQUIRE(data.outgoing_connections.size() == 1);
	CHECK(data.outgoing_connections[0].to_node == chain.second_op_id);
	REQUIRE(data.input_ports.size() == 1);
	CHECK(data.input_ports[0].source_node == chain.constant_id);
	CHECK(data.input_ports[0].type == VisualShaderNode::PORT_TYPE_SCALAR);
	REQUIRE(data.output_ports.size() == 1);
	CHECK(data.output_ports[0].source_node == chain.first_op_id);
}

TEST_CASE("[Editor][VisualShader] Links from one output share a single group port") {
	const Chain chain = make_chain();
	// The constant also feeds the second input of the first op.
	CHECK(chain.graph->connect_nodes(chain.constant_id, 0, chain.first_op_id, 1) == OK);
	BuildData data;

	const String problem = gather(chain.graph, ids_of({ chain.first_op_id }), data);

	CHECK(problem.is_empty());
	CHECK(data.incoming_connections.size() == 2);
	CHECK(data.input_ports.size() == 1);
}

TEST_CASE("[Editor][VisualShader] Gathering a selection that closes a cycle fails with a message") {
	const Chain chain = make_chain();
	BuildData data;

	const String problem = gather(chain.graph, ids_of({ chain.constant_id, chain.second_op_id }), data);

	CHECK_FALSE(problem.is_empty());
	CHECK(problem.contains("cycle"));
}

TEST_CASE("[Editor][VisualShader] Gathering names the nodes that a group cannot hold") {
	Ref<ShaderGraph> graph;
	graph.instantiate();
	Ref<VisualShaderNodeFloatParameter> parameter;
	parameter.instantiate();
	graph->add_node(parameter, Vector2(), 1);
	BuildData data;

	const String problem = gather(graph, ids_of({ 1 }), data);

	CHECK_FALSE(problem.is_empty());
	CHECK(problem.contains(parameter->get_caption()));
	CHECK(data.node_ids.size() == 0);
}

TEST_CASE("[Editor][VisualShader] Gathered ports are ordered from top to bottom") {
	Ref<ShaderGraph> graph;
	graph.instantiate();
	Ref<VisualShaderNodeFloatConstant> lower;
	lower.instantiate();
	graph->add_node(lower, Vector2(0, 300), 1);
	Ref<VisualShaderNodeFloatConstant> upper;
	upper.instantiate();
	graph->add_node(upper, Vector2(0, 100), 2);
	Ref<VisualShaderNodeFloatOp> sum;
	sum.instantiate();
	graph->add_node(sum, Vector2(200, 0), 3);
	// The lower constant is connected first, yet its port comes second.
	CHECK(graph->connect_nodes(1, 0, 3, 0) == OK);
	CHECK(graph->connect_nodes(2, 0, 3, 1) == OK);
	BuildData data;

	const String problem = gather(graph, ids_of({ 3 }), data);

	CHECK(problem.is_empty());
	REQUIRE(data.input_ports.size() == 2);
	CHECK(data.input_ports[0].source_node == 2);
	CHECK(data.input_ports[1].source_node == 1);
}

TEST_CASE("[Editor][VisualShader] Building a group copies the nodes and rewires the border links") {
	const Chain chain = make_chain();
	BuildData data;
	REQUIRE(gather(chain.graph, ids_of({ chain.first_op_id }), data).is_empty());

	const Ref<VisualShaderGroup> group = build(chain.graph, data, BuildOptions());

	REQUIRE(group.is_valid());
	CHECK(group->get_input_port_count() == 1);
	CHECK(group->get_output_port_count() == 1);
	// Input node, output node and the copy of the selected node.
	const Vector<int> inner_ids = group->get_node_ids();
	CHECK(inner_ids.size() == 3);

	List<ShaderGraph::Connection> inner_links;
	group->get_node_connections(&inner_links);
	// One link from the group input to the copy and one from the copy to the group output.
	CHECK(inner_links.size() == 2);

	// The originals stay in the outer graph, because undo needs them.
	CHECK(chain.graph->get_node(chain.first_op_id).is_valid());
}

TEST_CASE("[Editor][VisualShader] Building a group keeps the layout of the selection") {
	const Chain chain = make_chain();
	BuildData data;
	REQUIRE(gather(chain.graph, ids_of({ chain.first_op_id, chain.second_op_id }), data).is_empty());

	const Ref<VisualShaderGroup> group = build(chain.graph, data, BuildOptions());

	REQUIRE(group.is_valid());
	List<ShaderGraph::Connection> inner_links;
	group->get_node_connections(&inner_links);
	// Group input to the first copy, and the first copy to the second. Nothing leaves the selection.
	CHECK(inner_links.size() == 2);
	CHECK(group->get_output_port_count() == 0);

	// The copies keep their distance of 200 and start 300 right of the group input.
	float lowest_x = 1e9;
	float highest_x = -1e9;
	for (const int id : group->get_node_ids()) {
		const Ref<VisualShaderNodeFloatOp> copy = group->get_node(id);
		if (copy.is_null()) {
			continue;
		}
		lowest_x = MIN(lowest_x, group->get_node_position(id).x);
		highest_x = MAX(highest_x, group->get_node_position(id).x);
	}
	CHECK(lowest_x == doctest::Approx(300.0f));
	CHECK(highest_x - lowest_x == doctest::Approx(200.0f));
}

TEST_CASE("[Editor][VisualShader] Building a group from no nodes gives nothing") {
	const Chain chain = make_chain();
	BuildData data;

	MUTE_ERROR_PRINTING;
	const Ref<VisualShaderGroup> group = build(chain.graph, data, BuildOptions());
	UNMUTE_ERROR_PRINTING;

	CHECK(group.is_null());
}

} // namespace TestVisualShaderGroupBuilder

#endif // TOOLS_ENABLED
