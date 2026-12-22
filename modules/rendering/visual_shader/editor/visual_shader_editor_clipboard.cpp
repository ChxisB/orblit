/**************************************************************************/
/*  visual_shader_editor_clipboard.cpp                                    */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"

#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/graph_edit.h"

bool VisualShaderEditor::_is_node_disallowed_in_context(const Ref<VisualShaderNode> &in_node_arg) const {
	const bool inside_group = _is_editing_group();
	if (VisualShaderEditorRules::is_type_disallowed_in_group(in_node_arg->get_class_name(), inside_group)) {
		return true;
	}
	if (!inside_group) {
		return false;
	}

	// A group may not contain itself, so a pasted group instance must not lead back to the group being edited.
	const Ref<VisualShaderNodeGroup> instance = in_node_arg;
	if (instance.is_null() || instance->get_group().is_null()) {
		return false;
	}
	const Ref<VisualShaderGroup> host = group_edit_stack.is_empty() ? visual_shader_group : group_edit_stack.back()->get();
	return VisualShaderEditorRules::group_would_create_cycle(instance->get_group(), host);
}

void VisualShaderEditor::_dup_copy_nodes(int in_type_arg, List<CopyItem> &out_items, List<ShaderGraph::Connection> &out_connections) {
	selection_center = Vector2();

	HashSet<int> picked_ids;
	for (Entity *child : graph->iterate_children()) {
		GraphElement *element = Object::cast_to<GraphElement>(child);
		if (!element) {
			continue;
		}

		const int id = String(element->get_name()).to_int();
		const Ref<VisualShaderNode> node = edited_shader_graph->get_node(id);
		// The output node exists once per shader, so it is never copied.
		if (Object::cast_to<VisualShaderNodeOutput>(node.ptr())) {
			continue;
		}
		if (node.is_null() || !element->is_selected()) {
			continue;
		}

		CopyItem entry;
		entry.id = id;
		entry.node = node->duplicate();
		entry.position = edited_shader_graph->get_node_position(id);
		selection_center += entry.position;

		if (const VisualShaderNodeResizableBase *resizable = Object::cast_to<VisualShaderNodeResizableBase>(node.ptr())) {
			entry.size = resizable->get_size();
		}
		if (const VisualShaderNodeGroupBase *group_base = Object::cast_to<VisualShaderNodeGroupBase>(node.ptr())) {
			entry.group_inputs = group_base->get_inputs();
			entry.group_outputs = group_base->get_outputs();
		}
		if (const VisualShaderNodeExpression *expression = Object::cast_to<VisualShaderNodeExpression>(node.ptr())) {
			entry.expression = expression->get_expression();
		}

		out_items.push_back(entry);
		picked_ids.insert(id);
	}

	// Only links between two copied nodes are copied.
	List<ShaderGraph::Connection> every_link;
	edited_shader_graph->get_node_connections(&every_link);
	for (const ShaderGraph::Connection &link : every_link) {
		if (picked_ids.has(link.from_node) && picked_ids.has(link.to_node)) {
			out_connections.push_back(link);
		}
	}

	selection_center /= (float)out_items.size();
}

// Builds the node that goes into the graph. The size and the ports are not stored as properties, so they are set by undo steps.
Ref<VisualShaderNode> VisualShaderEditor::_clone_for_paste(const CopyItem &in_item, EditorUndoRedoManager *in_history) {
	Ref<VisualShaderNode> clone = in_item.node->duplicate();
	clone->set_frame(-1); // Frame membership is not carried over.
	VisualShaderNode *raw = clone.ptr();

	if (Object::cast_to<VisualShaderNodeResizableBase>(raw)) {
		in_history->add_do_method(raw, "set_size", in_item.size);
	}
	if (Object::cast_to<VisualShaderNodeFrame>(raw)) {
		in_history->add_do_method(raw, "set_attached_nodes", PackedInt32Array());
	}
	if (Object::cast_to<VisualShaderNodeGroupBase>(raw)) {
		in_history->add_do_method(raw, "set_inputs", in_item.group_inputs);
		in_history->add_do_method(raw, "set_outputs", in_item.group_outputs);
	}
	if (Object::cast_to<VisualShaderNodeExpression>(raw)) {
		in_history->add_do_method(raw, "set_expression", in_item.expression);
	}

	// Boundary nodes belong to the group that is open now.
	if (!group_edit_stack.is_empty()) {
		VisualShaderGroup *open_group = group_edit_stack.back()->get().ptr();
		if (VisualShaderNodeGroupInput *boundary_in = Object::cast_to<VisualShaderNodeGroupInput>(raw)) {
			boundary_in->set_group(open_group);
		}
		if (VisualShaderNodeGroupOutput *boundary_out = Object::cast_to<VisualShaderNodeGroupOutput>(raw)) {
			boundary_out->set_group(open_group);
		}
	}

	if (_is_editing_group()) {
		if (VisualShaderNodeInput *input_node = Object::cast_to<VisualShaderNodeInput>(raw)) {
			input_node->set_shader_mode(_get_validation_shader_mode());
			input_node->set_shader_type(VisualShader::TYPE_MAX);
		}
	}
	return clone;
}

void VisualShaderEditor::_dup_paste_nodes(int in_type_arg, List<CopyItem> &out_items, const List<ShaderGraph::Connection> &in_connections, const Vector2 &in_offset_arg, bool in_duplicate) {
	if (in_duplicate) {
		_vs_create_action(TTR("Duplicate VisualShader Node(s)"));
	} else {
		bool anything_to_paste = false;
		for (const CopyItem &entry : copy_items_buffer) {
			anything_to_paste = anything_to_paste || !entry.disabled;
		}
		if (!anything_to_paste) {
			return;
		}
		_vs_create_action(TTR("Paste VisualShader Node(s)"));
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const VisualShader::Type type = (VisualShader::Type)in_type_arg;
	const bool into_shader = visual_shader.is_valid() && group_edit_stack.is_empty();

	const int first_new_id = edited_shader_graph->get_valid_node_id();
	int next_id = first_new_id;
	HashMap<int, int> new_id_of; // Old ids to new ids. Used for links and for frame attachments.
	HashSet<int> skipped_ids;
	HashSet<int> added_ids;

	for (const CopyItem &entry : out_items) {
		if (entry.disabled || _is_node_disallowed_in_context(entry.node)) {
			skipped_ids.insert(entry.id);
			continue;
		}
		new_id_of[entry.id] = next_id;
		const Ref<VisualShaderNode> clone = _clone_for_paste(entry, history);

		if (into_shader) {
			history->add_do_method(visual_shader.ptr(), "add_node", type, clone, entry.position + in_offset_arg, next_id);
		} else {
			history->add_do_method(edited_shader_graph.ptr(), "add_node", clone, entry.position + in_offset_arg, next_id);
		}
		history->add_do_method(graph_plugin.ptr(), "add_node", type, next_id, false, false);
		added_ids.insert(next_id);
		next_id++;
	}

	// A node joins the copy of its frame when the frame was copied too. Otherwise it keeps the old frame id.
	for (const CopyItem &entry : out_items) {
		const int old_frame_id = entry.node->get_frame();
		if (old_frame_id == -1) {
			continue;
		}
		const int new_frame_id = new_id_of.has(old_frame_id) ? new_id_of[old_frame_id] : old_frame_id;
		history->add_do_method(edited_shader_graph.ptr(), "attach_node_to_frame", new_id_of[entry.id], new_frame_id);
		history->add_do_method(graph_plugin.ptr(), "attach_node_to_frame", type, new_id_of[entry.id], new_frame_id);
	}

	for (const ShaderGraph::Connection &link : in_connections) {
		if (skipped_ids.has(link.from_node) || skipped_ids.has(link.to_node)) {
			continue;
		}
		const int from_id = new_id_of[link.from_node];
		const int to_id = new_id_of[link.to_node];
		history->add_do_method(edited_shader_graph.ptr(), "connect_nodes", from_id, link.from_port, to_id, link.to_port);
		history->add_do_method(graph_plugin.ptr(), "connect_nodes", type, from_id, link.from_port, to_id, link.to_port);
		history->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, from_id, link.from_port, to_id, link.to_port);
	}

	next_id = first_new_id;
	for (const CopyItem &entry : out_items) {
		if (entry.disabled) {
			continue;
		}
		history->add_undo_method(edited_shader_graph.ptr(), "remove_node", next_id);
		history->add_undo_method(graph_plugin.ptr(), "remove_node", type, next_id, false);
		next_id++;
	}
	history->commit_action();

	// Only the new nodes stay selected.
	for (Entity *child : graph->iterate_children()) {
		GraphElement *element = Object::cast_to<GraphElement>(child);
		if (element) {
			element->set_selected(added_ids.has(String(element->get_name()).to_int()));
		}
	}
}

void VisualShaderEditor::_clear_copy_buffer() {
	copy_items_buffer.clear();
	copy_connections_buffer.clear();
}

void VisualShaderEditor::_duplicate_nodes() {
	const int type = get_current_shader_type();

	List<CopyItem> items;
	List<ShaderGraph::Connection> links;
	_dup_copy_nodes(type, items, links);
	if (items.is_empty()) {
		return;
	}
	_dup_paste_nodes(type, items, links, Vector2(10, 10) * EDSCALE, true);
}

void VisualShaderEditor::_copy_nodes(bool in_cut) {
	_clear_copy_buffer();
	_dup_copy_nodes(get_current_shader_type(), copy_items_buffer, copy_connections_buffer);
	if (!in_cut) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Cut VisualShader Node(s)"));

	LocalVector<int> cut_ids;
	for (const CopyItem &entry : copy_items_buffer) {
		cut_ids.push_back(entry.id);
	}
	_delete_nodes(get_current_shader_type(), cut_ids);
	history->commit_action();
}

void VisualShaderEditor::_paste_nodes(bool in_use_custom_position, const Vector2 &in_custom_position) {
	if (copy_items_buffer.is_empty()) {
		return;
	}

	const float zoom = graph->get_zoom();
	const Vector2 pointer = in_use_custom_position ? in_custom_position : graph->get_local_mouse_position();
	const Vector2 offset = graph->get_scroll_offset() / zoom + pointer / zoom - selection_center;
	_dup_paste_nodes(get_current_shader_type(), copy_items_buffer, copy_connections_buffer, offset, false);
}
