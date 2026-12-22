/**************************************************************************/
/*  visual_shader_group_builder.cpp                                       */

#include "visual_shader_group_builder.h"

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_rules.h"

#include "core/object/class_registry.h"

namespace VisualShaderGroupBuilder {

namespace {

struct PortOrder {
	// Top to bottom, then left to right. Ports of one source node share its position,
	// so they are kept in the order of the source ports.
	bool operator()(const Port &in_first, const Port &in_second) const {
		if (in_first.source_position.y != in_second.source_position.y) {
			return in_first.source_position.y < in_second.source_position.y;
		}
		if (in_first.source_position.x != in_second.source_position.x) {
			return in_first.source_position.x < in_second.source_position.x;
		}
		return in_first.source_port < in_second.source_port;
	}
};

// Some nodes, like inputs, constants and reroutes, have port names that are empty. Their caption is used then.
String name_for_incoming_port(const Ref<ShaderGraph> &in_graph, const ShaderGraph::Connection &in_link) {
	const Ref<VisualShaderNode> inner_node = in_graph->get_node(in_link.to_node);
	const String port_name = inner_node->get_input_port_name(in_link.to_port);
	return port_name.is_empty() ? inner_node->get_caption() : port_name;
}

String name_for_outgoing_port(const Ref<VisualShaderNode> &in_source, int in_port) {
	// Only a node with a single output port can be expanded. Any port after the first one is then a component of it.
	const bool is_component = in_port > 0 && in_port <= int(std_size(vector_expanded_name)) && in_source->get_output_port_count() == 1;

	String port_name = in_source->get_output_port_name(is_component ? 0 : in_port);
	if (port_name.is_empty()) {
		port_name = in_source->get_caption();
	}
	if (is_component) {
		port_name += "_" + vector_expanded_name[in_port - 1];
	}
	return port_name;
}

Port make_boundary_port(const Ref<ShaderGraph> &in_graph, const ShaderGraph::Connection &in_link, bool in_incoming) {
	const Ref<VisualShaderNode> source = in_graph->get_node(in_link.from_node);

	Port created;
	created.source_node = in_link.from_node;
	created.source_port = in_link.from_port;
	created.source_position = in_graph->get_node_position(in_link.from_node);
	created.type = source->get_output_port_type(in_link.from_port);
	created.name = in_incoming ? name_for_incoming_port(in_graph, in_link) : name_for_outgoing_port(source, in_link.from_port);
	return created;
}

// Sorts the links around the selection into the ones that move inside and the ones that cross the border.
void split_links(const Ref<ShaderGraph> &in_graph, const HashSet<int> &in_selection, BuildData &out_data) {
	List<ShaderGraph::Connection> links;
	in_graph->get_node_connections(&links);

	for (const ShaderGraph::Connection &link : links) {
		const bool starts_inside = in_selection.has(link.from_node);
		const bool ends_inside = in_selection.has(link.to_node);
		if (starts_inside && ends_inside) {
			out_data.inner_connections.push_back(link);
			continue;
		}
		if (!starts_inside && !ends_inside) {
			continue;
		}

		(ends_inside ? out_data.incoming_connections : out_data.outgoing_connections).push_back(link);

		// Links that start at the same output port share one group port.
		LocalVector<Port> &ports = ends_inside ? out_data.input_ports : out_data.output_ports;
		if (find_port(ports, link.from_node, link.from_port) == -1) {
			ports.push_back(make_boundary_port(in_graph, link, ends_inside));
		}
	}
}

Rect2 bounds_of(const Ref<ShaderGraph> &in_graph, const LocalVector<int> &in_ids, float in_scale) {
	Rect2 bounds = node_rect(in_graph, in_ids[0], in_scale);
	for (const int id : in_ids) {
		bounds = bounds.merge(node_rect(in_graph, id, in_scale));
	}
	return bounds;
}

bool add_group_ports(const Ref<VisualShaderGroup> &in_group, const BuildData &in_data) {
	for (const Port &port : in_data.input_ports) {
		const String created = in_group->insert_input_port(in_group->get_input_port_count(), port.type, port.name);
		RETURN_VALUE_IF_MSG(created.is_empty(), false, vformat("Could not create the group input port '%s'.", port.name));
	}
	for (const Port &port : in_data.output_ports) {
		const String created = in_group->insert_output_port(in_group->get_output_port_count(), port.type, port.name);
		RETURN_VALUE_IF_MSG(created.is_empty(), false, vformat("Could not create the group output port '%s'.", port.name));
	}
	return true;
}

// Returns the id of the added copy. The copy keeps the layout of the original, shifted by the offset.
int add_copy_of_node(const Ref<ShaderGraph> &in_graph, const Ref<VisualShaderGroup> &in_group, int in_id, const Vector2 &in_offset, const BuildOptions &in_options) {
	const Ref<VisualShaderNode> original = in_graph->get_node(in_id);
	Ref<VisualShaderNode> copy = original->duplicate();

	// Expression nodes keep their ports outside of the stored properties, so the ports are copied by hand.
	const Ref<VisualShaderNodeGroupBase> copy_base = copy;
	if (copy_base.is_valid()) {
		const Ref<VisualShaderNodeGroupBase> original_base = original;
		copy_base->set_inputs(original_base->get_inputs());
		copy_base->set_outputs(original_base->get_outputs());
	}

	const Ref<VisualShaderNodeInput> input_copy = copy;
	if (input_copy.is_valid()) {
		input_copy->set_shader_mode(in_options.shader_mode);
		input_copy->set_shader_type(VisualShader::TYPE_MAX);
	}

	// The frame links of the copy still name nodes of the outer graph.
	copy->set_frame(VisualShader::NODE_ID_INVALID);
	const Ref<VisualShaderNodeFrame> frame_copy = copy;
	if (frame_copy.is_valid()) {
		frame_copy->set_attached_nodes(PackedInt32Array());
	}

	const int new_id = in_group->get_valid_node_id();
	in_group->add_node(copy, in_graph->get_node_position(in_id) + in_offset, new_id);
	return new_id;
}

} // namespace

int find_port(const LocalVector<Port> &in_ports, int in_source_node, int in_source_port) {
	for (uint32_t i = 0; i < in_ports.size(); i++) {
		if (in_ports[i].source_node == in_source_node && in_ports[i].source_port == in_source_port) {
			return int(i);
		}
	}
	return -1;
}

bool is_groupable(const StringName &in_type_name) {
	if (VisualShaderEditorRules::is_type_disallowed_in_group(in_type_name, true)) {
		return false;
	}
	// The boundary nodes of a group cannot be grouped again.
	return in_type_name != VisualShaderNodeGroupInput::get_static_class_name() && in_type_name != VisualShaderNodeGroupOutput::get_static_class_name();
}

bool selection_closes_cycle(const Ref<ShaderGraph> &in_graph, const HashSet<int> &in_selection) {
	HashSet<int> seen;
	List<int> pending;
	const auto visit = [&](int in_from) {
		for (const int next : in_graph->get_next_connected_node_ids(in_from)) {
			if (in_selection.has(next)) {
				return true;
			}
			if (!seen.has(next)) {
				seen.insert(next);
				pending.push_back(next);
			}
		}
		return false;
	};

	// Start from the nodes just outside of the selection. If the walk ever reaches the selection again, it is a cycle.
	for (const int member : in_selection) {
		for (const int next : in_graph->get_next_connected_node_ids(member)) {
			if (!in_selection.has(next) && !seen.has(next)) {
				seen.insert(next);
				pending.push_back(next);
			}
		}
	}
	while (!pending.is_empty()) {
		const int current = pending.front()->get();
		pending.pop_front();
		if (visit(current)) {
			return true;
		}
	}
	return false;
}

Rect2 node_rect(const Ref<ShaderGraph> &in_graph, int in_node_id, float in_ui_scale) {
	Rect2 rect(in_graph->get_node_position(in_node_id), Size2());
	const Ref<VisualShaderNodeResizableBase> resizable = in_graph->get_node(in_node_id);
	if (resizable.is_valid()) {
		rect.size = resizable->get_size() / in_ui_scale;
	}
	return rect;
}

String gather(const Ref<ShaderGraph> &in_graph, const LocalVector<int> &in_selected_ids, BuildData &out_data) {
	HashSet<int> selection;
	Vector<String> blocked_captions;

	for (const int node_id : in_selected_ids) {
		const Ref<VisualShaderNode> node = in_graph->get_node(node_id);
		if (node.is_null() || !node->is_deletable()) {
			continue;
		}

		if (!is_groupable(node->get_class_name())) {
			const String caption = node->get_caption();
			if (!blocked_captions.has(caption)) {
				blocked_captions.push_back(caption);
			}
			continue;
		}
		selection.insert(node_id);
		out_data.node_ids.push_back(node_id);
	}

	if (!blocked_captions.is_empty()) {
		return vformat(TTR("Cannot create a node group: %s can't be used inside a node group."), String(", ").join(blocked_captions));
	}
	if (selection_closes_cycle(in_graph, selection)) {
		return TTR("Cannot create a node group: grouping these nodes would create a cycle.");
	}

	split_links(in_graph, selection, out_data);

	// Ports sorted by the position of their source keep the new links from crossing each other.
	out_data.input_ports.sort_custom<PortOrder>();
	out_data.output_ports.sort_custom<PortOrder>();
	return String();
}

Ref<VisualShaderGroup> build(const Ref<ShaderGraph> &in_graph, const BuildData &in_data, const BuildOptions &in_options) {
	if (in_data.node_ids.is_empty()) {
		return Ref<VisualShaderGroup>();
	}

	Ref<VisualShaderGroup> group;
	group.instantiate();

	// The layout of the selection is kept. It moves right to make room for the group input node.
	const real_t boundary_margin = 300.0;
	const Rect2 bounds = bounds_of(in_graph, in_data.node_ids, in_options.ui_scale);
	const Vector2 offset = -bounds.position + Vector2(boundary_margin, 0);
	const real_t boundary_y = bounds.size.y * 0.5;

	Ref<VisualShaderNodeGroupInput> input_node;
	input_node.instantiate();
	input_node->set_group(group.ptr());
	const int input_id = group->get_valid_node_id();
	group->add_node(input_node, Vector2(0, boundary_y), input_id);

	Ref<VisualShaderNodeGroupOutput> output_node;
	output_node.instantiate();
	output_node->set_group(group.ptr());
	const int output_id = group->get_valid_node_id();
	group->add_node(output_node, Vector2(bounds.size.x + boundary_margin * 2, boundary_y), output_id);

	if (!add_group_ports(group, in_data)) {
		return Ref<VisualShaderGroup>();
	}

	// Copies go in, because undo puts the originals back into the graph they came from.
	HashMap<int, int> inner_id_of; // Ids of the outer graph mapped to ids in the group.
	for (const int id : in_data.node_ids) {
		inner_id_of[id] = add_copy_of_node(in_graph, group, id, offset, in_options);
	}
	for (const int id : in_data.node_ids) {
		const int frame_id = in_graph->get_node(id)->get_frame();
		if (inner_id_of.has(frame_id)) {
			group->attach_node_to_frame(inner_id_of[id], inner_id_of[frame_id]);
		}
	}

	for (const ShaderGraph::Connection &link : in_data.inner_connections) {
		group->connect_nodes_forced(inner_id_of[link.from_node], link.from_port, inner_id_of[link.to_node], link.to_port);
	}
	for (const ShaderGraph::Connection &link : in_data.incoming_connections) {
		const int input_port = find_port(in_data.input_ports, link.from_node, link.from_port);
		group->connect_nodes_forced(input_id, input_port, inner_id_of[link.to_node], link.to_port);
	}
	for (uint32_t i = 0; i < in_data.output_ports.size(); i++) {
		const Port &port = in_data.output_ports[i];
		group->connect_nodes_forced(inner_id_of[port.source_node], port.source_port, output_id, int(i));
	}
	return group;
}

} // namespace VisualShaderGroupBuilder
