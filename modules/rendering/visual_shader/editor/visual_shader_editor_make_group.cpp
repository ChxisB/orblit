/**************************************************************************/
/*  visual_shader_editor_make_group.cpp                                   */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_undo.h"
#include "visual_shader_group_builder.h"

#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/graph_edit.h"

using VisualShaderEditorUndo::GraphTarget;
using VisualShaderGroupBuilder::BuildData;

namespace {

LocalVector<int> selected_element_ids(GraphEdit *in_graph) {
	LocalVector<int> ids;
	for (Entity *child : in_graph->iterate_children()) {
		GraphElement *element = Object::cast_to<GraphElement>(child);
		if (element && element->is_selected()) {
			ids.push_back(element->get_name().string().to_int());
		}
	}
	return ids;
}

// Undo has to remove the group node and its links before the deleted nodes come back,
// because both sets of links end at the same outer ports.
void queue_group_undo(const GraphTarget &in_target, const BuildData &in_data, int in_group_node_id) {
	for (uint32_t i = 0; i < in_data.input_ports.size(); i++) {
		const VisualShaderGroupBuilder::Port &port = in_data.input_ports[i];
		in_target.history->add_undo_method(in_target.view, "disconnect_nodes", in_target.type, port.source_node, port.source_port, in_group_node_id, int(i));
	}
	for (const ShaderGraph::Connection &link : in_data.outgoing_connections) {
		const int port = VisualShaderGroupBuilder::find_port(in_data.output_ports, link.from_node, link.from_port);
		in_target.history->add_undo_method(in_target.view, "disconnect_nodes", in_target.type, in_group_node_id, port, link.to_node, link.to_port);
	}
	in_target.history->add_undo_method(in_target.model, "remove_node", in_group_node_id);
	in_target.history->add_undo_method(in_target.view, "remove_node", in_target.type, in_group_node_id, false);
}

void queue_group_links(const GraphTarget &in_target, const BuildData &in_data, int in_group_node_id) {
	for (uint32_t i = 0; i < in_data.input_ports.size(); i++) {
		const VisualShaderGroupBuilder::Port &port = in_data.input_ports[i];
		in_target.history->add_do_method(in_target.model, "connect_nodes", port.source_node, port.source_port, in_group_node_id, int(i));
		in_target.history->add_do_method(in_target.view, "connect_nodes", in_target.type, port.source_node, port.source_port, in_group_node_id, int(i));
	}
	for (const ShaderGraph::Connection &link : in_data.outgoing_connections) {
		const int port = VisualShaderGroupBuilder::find_port(in_data.output_ports, link.from_node, link.from_port);
		in_target.history->add_do_method(in_target.model, "connect_nodes", in_group_node_id, port, link.to_node, link.to_port);
		in_target.history->add_do_method(in_target.view, "connect_nodes", in_target.type, in_group_node_id, port, link.to_node, link.to_port);
	}
}

} // namespace

void VisualShaderEditor::_make_group_from_selection() {
	BuildData build_data;
	const String problem = VisualShaderGroupBuilder::gather(edited_shader_graph, selected_element_ids(graph), build_data);
	if (!problem.is_empty()) {
		alert->set_text(problem);
		alert->popup_centered();
		return;
	}
	if (build_data.node_ids.is_empty()) {
		return;
	}

	VisualShaderGroupBuilder::BuildOptions options;
	options.ui_scale = cached_theme_base_scale;
	options.shader_mode = _get_validation_shader_mode();
	const Ref<VisualShaderGroup> group = VisualShaderGroupBuilder::build(edited_shader_graph, build_data, options);
	if (group.is_null()) {
		return;
	}

	Ref<VisualShaderNodeGroup> instance;
	instance.instantiate();
	instance->set_group(group);

	// The group node takes the place of the selection. Its final size is not known yet, so the center is a guess.
	Vector2 center;
	for (const int id : build_data.node_ids) {
		center += VisualShaderGroupBuilder::node_rect(edited_shader_graph, id, cached_theme_base_scale).get_center();
	}
	center /= (real_t)build_data.node_ids.size();

	const VisualShader::Type type = get_current_shader_type();
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Make Group"));
	const GraphTarget target{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };

	const int instance_id = edited_shader_graph->get_valid_node_id();
	queue_group_undo(target, build_data, instance_id);

	// The selection is deleted first, because its links and the group's links end at the same outer ports.
	_delete_nodes(type, build_data.node_ids);

	if (visual_shader.is_valid() && group_edit_stack.is_empty()) {
		history->add_do_method(visual_shader.ptr(), "add_node", type, instance, center, instance_id);
	} else {
		history->add_do_method(edited_shader_graph.ptr(), "add_node", instance, center, instance_id);
	}
	history->add_do_method(graph_plugin.ptr(), "add_node", type, instance_id, false, false);
	queue_group_links(target, build_data, instance_id);
	history->commit_action();

	graph->set_selected(graph->get_entity_or_null(itos(instance_id)));
}
