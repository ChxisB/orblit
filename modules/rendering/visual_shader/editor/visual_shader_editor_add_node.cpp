/**************************************************************************/
/*  visual_shader_editor_add_node.cpp                                     */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "../vs_nodes/visual_shader_particle_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"

// The node that is being added and what the undo steps need to know about it.
struct VisualShaderEditor::NewNodeInfo {
	VisualShader::Type type = VisualShader::TYPE_MAX;
	int id = 0;
	Ref<VisualShaderNode> vsnode;
	VisualShaderNodeExpression *expression = nullptr;
	bool is_reroute = false;
	// Set by either connection step and read by the other one, as the old single function did.
	bool created_expression_port = false;
};

Ref<VisualShaderNode> VisualShaderEditor::_instantiate_option(const AddOption &in_option, const Vector<Variant> &in_ops) {
	if (!in_option.is_custom && !in_option.type.is_empty()) {
		return _instantiate_stock_node(in_option, in_ops);
	}

	StringName base_type = in_option.type;
	if (!in_option.is_native) {
		if (in_option.script.is_null()) {
			return Ref<VisualShaderNode>();
		}
		base_type = in_option.script->get_instance_base_type();
	}
	VisualShaderNode *created = Object::cast_to<VisualShaderNode>(ClassRegistry::instantiate(base_type));
	RETURN_VALUE_IF_NULL(created, Ref<VisualShaderNode>());
	Ref<VisualShaderNode> vsnode = Ref<VisualShaderNode>(created);
	if (!in_option.is_native) {
		vsnode->set_script(in_option.script);
	}
	VisualShaderNodeCustom *custom_node = Object::cast_to<VisualShaderNodeCustom>(created);
	RETURN_VALUE_IF_NULL(custom_node, Ref<VisualShaderNode>());
	custom_node->update_property_default_values();
	custom_node->update_input_port_default_values();
	custom_node->update_properties();
	return vsnode;
}

Ref<VisualShaderNode> VisualShaderEditor::_instantiate_stock_node(const AddOption &in_option, const Vector<Variant> &in_ops) {
	VisualShaderNode *created = Object::cast_to<VisualShaderNode>(ClassRegistry::instantiate(in_option.type));
	RETURN_VALUE_IF_NULL(created, Ref<VisualShaderNode>());
	if (!in_ops.is_empty()) {
		_setup_node(created, in_ops);
	}
	if (VisualShaderNodeParameterRef *parameter_ref = Object::cast_to<VisualShaderNodeParameterRef>(created)) {
		_pick_parameter_for_target(parameter_ref);
	}

	Ref<VisualShaderNode> vsnode = Ref<VisualShaderNode>(created);
	_attach_edited_group(vsnode);

	Ref<VisualShaderNodeGroup> group_node = vsnode;
	if (group_node.is_valid()) {
		Ref<VisualShaderGroup> new_group;
		new_group.instantiate();
		new_group->create_default_nodes();
		group_node->set_group(new_group);
	}

	// Inside a group an input node has no shader type of its own.
	Ref<VisualShaderNodeInput> input_node = vsnode;
	if (_is_editing_group() && input_node.is_valid()) {
		input_node->set_shader_mode(_get_validation_shader_mode());
		input_node->set_shader_type(VisualShader::TYPE_MAX);
	}
	return vsnode;
}

// A parameter reference dropped on an input port takes the first parameter of that port type,
// or else the first one whose type can convert to it.
void VisualShaderEditor::_pick_parameter_for_target(VisualShaderNodeParameterRef *in_parameter_ref) {
	if (to_node == -1 || to_slot == -1) {
		return;
	}
	const VisualShaderNode::PortType wanted = edited_shader_graph->get_node(to_node)->get_input_port_type(to_slot);
	const int count = in_parameter_ref->get_parameters_count();

	for (int i = 0; i < count; i++) {
		if (in_parameter_ref->get_port_type_by_index(i) == wanted) {
			in_parameter_ref->set_parameter_name(in_parameter_ref->get_parameter_name_by_index(i));
			return;
		}
	}
	for (int i = 0; i < count; i++) {
		if (visual_shader->is_port_types_compatible(in_parameter_ref->get_port_type_by_index(i), wanted)) {
			in_parameter_ref->set_parameter_name(in_parameter_ref->get_parameter_name_by_index(i));
			return;
		}
	}
}

// Group input and output nodes need to know which group they belong to.
void VisualShaderEditor::_attach_edited_group(const Ref<VisualShaderNode> &in_vsnode) {
	VisualShaderGroup *edited_group = nullptr;
	if (!group_edit_stack.is_empty()) {
		edited_group = group_edit_stack.back()->get().ptr();
	} else if (visual_shader_group.is_valid()) {
		edited_group = visual_shader_group.ptr();
	}
	if (!edited_group) {
		return;
	}
	if (Ref<VisualShaderNodeGroupInput> group_input = in_vsnode; group_input.is_valid()) {
		group_input->set_group(edited_group);
	}
	if (Ref<VisualShaderNodeGroupOutput> group_output = in_vsnode; group_output.is_valid()) {
		group_output->set_group(edited_group);
	}
}

// Where a new node lands: the click position if one was saved, else the middle of the view.
Point2 VisualShaderEditor::_new_node_position() const {
	Point2 position = graph->get_scroll_offset();
	if (saved_node_pos_dirty) {
		position += saved_node_pos;
	} else {
		position += graph->get_size() * 0.5;
		position /= EDSCALE;
	}
	return position / graph->get_zoom() / cached_theme_base_scale;
}

void VisualShaderEditor::_add_node(int in_idx_arg, const Vector<Variant> &in_ops, const String &in_resource_path, int in_node_idx) {
	RETURN_IF_BAD_INDEX(in_idx_arg, add_options.size());

	NewNodeInfo node;
	node.type = get_current_shader_type();
	node.vsnode = _instantiate_option(add_options[in_idx_arg], in_ops);
	if (node.vsnode.is_null()) {
		return;
	}
	node.expression = Object::cast_to<VisualShaderNodeExpression>(node.vsnode.ptr());
	node.is_reroute = Ref<VisualShaderNodeReroute>(node.vsnode).is_valid();

	const Point2 position = _new_node_position();
	saved_node_pos_dirty = false;

	node.id = edited_shader_graph->get_valid_node_id();
	const bool is_post_init = !in_resource_path.is_empty();
	if (is_post_init) {
		node.id += in_node_idx;
	} else {
		_vs_create_action(TTR("Add Node to Visual Shader"));
	}

	_queue_node_insert(node, position);

	if (node.expression) {
		node.expression->set_size(Size2(250 * EDSCALE, 150 * EDSCALE));
	}
	if (Ref<VisualShaderNodeFrame> frame = node.vsnode; frame.is_valid()) {
		frame->set_size(Size2(320 * EDSCALE, 180 * EDSCALE));
	}

	const bool has_source = from_node != -1 && from_slot != -1;
	const bool has_target = to_node != -1 && to_slot != -1;
	if (has_source && has_target) {
		// The node goes into a connection that already exists.
		_queue_connection(node.type, { from_node, from_slot, to_node, to_slot }, false);
	}
	if (has_source) {
		_queue_link_from_existing(node);
	}
	if (has_target) {
		_queue_link_to_existing(node);
	}

	_member_cancel();
	_queue_post_add(node, in_resource_path);
}

void VisualShaderEditor::_queue_node_insert(const NewNodeInfo &in_node, const Point2 &in_position) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (visual_shader.is_valid() && group_edit_stack.is_empty()) {
		undo_redo->add_do_method(visual_shader.ptr(), "add_node", in_node.type, in_node.vsnode, in_position, in_node.id);
		undo_redo->add_undo_method(visual_shader.ptr(), "remove_node", in_node.type, in_node.id);
	} else {
		undo_redo->add_do_method(edited_shader_graph.ptr(), "add_node", in_node.vsnode, in_position, in_node.id);
		undo_redo->add_undo_method(edited_shader_graph.ptr(), "remove_node", in_node.id);
	}
	undo_redo->add_do_method(graph_plugin.ptr(), "add_node", in_node.type, in_node.id, false, true);
	undo_redo->add_undo_method(graph_plugin.ptr(), "remove_node", in_node.type, in_node.id, false);
}

// Queues the data change and the graph widget change for one connection. Making the connection undoes
// by disconnecting, and the other way round.
void VisualShaderEditor::_queue_connection(VisualShader::Type in_type, const ShaderGraph::Connection &in_link, bool in_connect) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const char *forward = in_connect ? "connect_nodes" : "disconnect_nodes";
	const char *backward = in_connect ? "disconnect_nodes" : "connect_nodes";
	undo_redo->add_do_method(edited_shader_graph.ptr(), forward, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), backward, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
	undo_redo->add_do_method(graph_plugin.ptr(), forward, in_type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
	undo_redo->add_undo_method(graph_plugin.ptr(), backward, in_type, in_link.from_node, in_link.from_port, in_link.to_node, in_link.to_port);
}

// Connects the output port that was dragged from to the best input port of the new node.
void VisualShaderEditor::_queue_link_from_existing(NewNodeInfo &io_node) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const Ref<VisualShaderNode> &vsnode = io_node.vsnode;
	const VisualShaderNode::PortType output_type = edited_shader_graph->get_node(from_node)->get_output_port_type(from_slot);

	if (io_node.expression && io_node.expression->is_editable()) {
		io_node.expression->add_input_port(0, output_type, "input0");
		io_node.created_expression_port = true;
	}
	if (vsnode->get_input_port_count() <= 0 && !io_node.created_expression_port) {
		return;
	}

	if (io_node.created_expression_port) {
		_queue_connection(io_node.type, { from_node, from_slot, io_node.id, 0 }, true);
	} else {
		// The default input port wins, else the first port that accepts the type.
		int target_slot = -1;
		for (int i = 0; i < vsnode->get_input_port_count(); i++) {
			if (!edited_shader_graph->is_port_types_compatible(output_type, vsnode->get_input_port_type(i)) && !io_node.is_reroute) {
				continue;
			}
			if (i == vsnode->get_default_input_port(output_type)) {
				target_slot = i;
				break;
			}
			if (target_slot == -1) {
				target_slot = i;
			}
		}
		if (target_slot >= 0) {
			_queue_connection(io_node.type, { from_node, from_slot, io_node.id, target_slot }, true);
		}
	}

	if (output_type != VisualShaderNode::PORT_TYPE_SAMPLER) {
		return;
	}
	// A sampler wired in replaces the node's own texture source.
	if (Object::cast_to<VisualShaderNodeTexture>(vsnode.ptr())) {
		undo_redo->add_do_method(vsnode.ptr(), "set_source", VisualShaderNodeTexture::SOURCE_PORT);
	}
	if (Object::cast_to<VisualShaderNodeTexture3D>(vsnode.ptr()) || Object::cast_to<VisualShaderNodeTexture2DArray>(vsnode.ptr())) {
		undo_redo->add_do_method(vsnode.ptr(), "set_source", VisualShaderNodeSample3D::SOURCE_PORT);
	}
	if (Object::cast_to<VisualShaderNodeCubemap>(vsnode.ptr())) {
		undo_redo->add_do_method(vsnode.ptr(), "set_source", VisualShaderNodeCubemap::SOURCE_PORT);
	}
}

// Connects the first output port of the new node that fits the input port that was dragged from.
void VisualShaderEditor::_queue_link_to_existing(NewNodeInfo &io_node) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const Ref<VisualShaderNode> &vsnode = io_node.vsnode;
	VisualShaderNodeExpression *expression = io_node.expression;
	const VisualShaderNode::PortType input_type = edited_shader_graph->get_node(to_node)->get_input_port_type(to_slot);

	if (expression && expression->is_editable() && input_type != VisualShaderNode::PORT_TYPE_SAMPLER) {
		expression->add_output_port(0, input_type, "output0");
		expression->set_expression(VisualShaderEditorRules::default_expression_for(input_type));
		expression->set_size(Size2(500 * EDSCALE, 200 * EDSCALE));
		io_node.created_expression_port = true;
	}
	if (vsnode->get_output_port_count() <= 0 && !io_node.created_expression_port) {
		return;
	}

	if (io_node.created_expression_port) {
		_queue_connection(io_node.type, { io_node.id, 0, to_node, to_slot }, true);
		return;
	}

	// Port fitting below asks the input node for its mode and type, so they are set first.
	if (VisualShaderNodeInput *input = Object::cast_to<VisualShaderNodeInput>(vsnode.ptr())) {
		input->set_shader_mode(visual_shader->get_mode());
		input->set_shader_type(get_current_shader_type());
	}
	for (int i = 0; i < vsnode->get_output_port_count(); i++) {
		if (edited_shader_graph->is_port_types_compatible(vsnode->get_output_port_type(i), input_type) || io_node.is_reroute) {
			undo_redo->add_do_method(edited_shader_graph.ptr(), "connect_nodes", io_node.id, i, to_node, to_slot);
			undo_redo->add_undo_method(visual_shader.ptr(), "disconnect_nodes", io_node.type, io_node.id, i, to_node, to_slot);
			undo_redo->add_do_method(graph_plugin.ptr(), "connect_nodes", io_node.type, io_node.id, i, to_node, to_slot);
			undo_redo->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", io_node.type, io_node.id, i, to_node, to_slot);
			break;
		}
	}
}

void VisualShaderEditor::_queue_post_add(const NewNodeInfo &in_node, const String &in_resource_path) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	VisualShaderNode *raw_node = in_node.vsnode.ptr();

	if (Object::cast_to<VisualShaderNodeParameter>(raw_node)) {
		undo_redo->add_do_method(this, "_update_parameters", true);
		undo_redo->add_undo_method(this, "_update_parameters", true);
	}

	const bool is_curve = Object::cast_to<VisualShaderNodeCurveTexture>(raw_node) != nullptr;
	const bool is_curve_xyz = Object::cast_to<VisualShaderNodeCurveXYZTexture>(raw_node) != nullptr;
	if (is_curve) {
		member_callable(graph_plugin.ptr(), &VisualShaderGraphPlugin::update_curve).call_deferred(in_node.id);
	}
	if (is_curve_xyz) {
		member_callable(graph_plugin.ptr(), &VisualShaderGraphPlugin::update_curve_xyz).call_deferred(in_node.id);
	}

	if (in_resource_path.is_empty()) {
		undo_redo->commit_action();
		return;
	}

	// A node made from a dropped resource gets that resource right away. The caller commits the action.
	const char *setter = nullptr;
	if (Object::cast_to<VisualShaderNodeTexture>(raw_node) || Object::cast_to<VisualShaderNodeTexture3D>(raw_node) || is_curve || is_curve_xyz) {
		setter = "set_texture";
	} else if (Object::cast_to<VisualShaderNodeCubemap>(raw_node)) {
		setter = "set_cube_map";
	} else if (Object::cast_to<VisualShaderNodeTexture2DArray>(raw_node)) {
		setter = "set_texture_array";
	} else if (Object::cast_to<VisualShaderNodeParticleMeshEmitter>(raw_node)) {
		setter = "set_mesh";
	}
	if (setter) {
		undo_redo->add_do_method(raw_node, setter, ResourceLoader::load(in_resource_path));
	}
}
