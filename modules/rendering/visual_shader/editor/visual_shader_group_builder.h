/**************************************************************************/
/*  visual_shader_group_builder.h                                         */

#pragma once

#include "../shader_graph.h"
#include "../visual_shader.h"
#include "../visual_shader_group.h"

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"

// Turns a selection of nodes into a node group. These steps work on the shader graph alone,
// so they run without any widget.
namespace VisualShaderGroupBuilder {

// A port of the new group. It stands for all links that leave one output port of the outer graph.
struct Port {
	int source_node = 0;
	int source_port = 0;
	VisualShaderNode::PortType type = VisualShaderNode::PORT_TYPE_SCALAR;
	String name;
	Vector2 source_position; // Kept for sorting.
};

struct BuildData {
	LocalVector<int> node_ids;
	LocalVector<ShaderGraph::Connection> inner_connections;
	LocalVector<ShaderGraph::Connection> incoming_connections;
	LocalVector<ShaderGraph::Connection> outgoing_connections;
	LocalVector<Port> input_ports;
	LocalVector<Port> output_ports;
};

struct BuildOptions {
	float ui_scale = 1.0f; // Node sizes are stored scaled by the editor theme.
	Shader::Mode shader_mode = Shader::MODE_MAX; // Input nodes inside a group are limited to this mode.
};

[[nodiscard]] int find_port(const LocalVector<Port> &in_ports, int in_source_node, int in_source_port);

[[nodiscard]] bool is_groupable(const StringName &in_type_name);

// True when a path leaves the selection and comes back. Grouping such a selection would make a cycle.
[[nodiscard]] bool selection_closes_cycle(const Ref<ShaderGraph> &in_graph, const HashSet<int> &in_selection);

[[nodiscard]] Rect2 node_rect(const Ref<ShaderGraph> &in_graph, int in_node_id, float in_ui_scale);

// Sorts the selected nodes and links into the data. Returns an error message, or an empty string when the data is usable.
[[nodiscard]] String gather(const Ref<ShaderGraph> &in_graph, const LocalVector<int> &in_selected_ids, BuildData &out_data);

[[nodiscard]] Ref<VisualShaderGroup> build(const Ref<ShaderGraph> &in_graph, const BuildData &in_data, const BuildOptions &in_options);

} // namespace VisualShaderGroupBuilder
