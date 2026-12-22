/**************************************************************************/
/*  visual_shader_editor_connections.cpp                                  */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_undo.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/graph_edit.h"

using VisualShaderEditorUndo::GraphTarget;

namespace {

struct DropCandidate {
	Ref<VisualShaderNode> node;
	Rect2 rect;
	int count = 0;
};

// The selected nodes that may be deleted. Only a single one can be dropped onto a link.
DropCandidate pick_drop_candidate(GraphEdit *in_graph, const Ref<ShaderGraph> &in_model) {
	DropCandidate found;
	for (Entity *child : in_graph->iterate_children()) {
		GraphNode *element = Object::cast_to<GraphNode>(child);
		if (!element || !element->is_selected()) {
			continue;
		}
		const Ref<VisualShaderNode> node = in_model->get_node(String(element->get_name()).to_int());
		if (!node->is_deletable()) {
			continue;
		}
		found.count++;
		found.node = node;
		found.rect = element->get_rect();
	}
	return found;
}

// The first input port that takes the incoming type. The default port of the node wins over earlier ones.
int pick_input_port(const Ref<ShaderGraph> &in_model, const Ref<VisualShaderNode> &in_node, VisualShaderNode::PortType in_incoming, bool in_accepts_any) {
	const int preferred = in_node->get_default_input_port(in_incoming);
	int first_fit = -1;
	for (int port = 0; port < in_node->get_input_port_count(); port++) {
		if (!in_accepts_any && !in_model->is_port_types_compatible(in_incoming, in_node->get_input_port_type(port))) {
			continue;
		}
		if (port == preferred) {
			return port;
		}
		if (first_fit == -1) {
			first_fit = port;
		}
	}
	return first_fit;
}

int pick_output_port(const Ref<ShaderGraph> &in_model, const Ref<VisualShaderNode> &in_node, VisualShaderNode::PortType in_outgoing, bool in_accepts_any) {
	for (int port = 0; port < in_node->get_output_port_count(); port++) {
		if (in_accepts_any || in_model->is_port_types_compatible(in_node->get_output_port_type(port), in_outgoing)) {
			return port;
		}
	}
	return -1;
}

// Everything that restores or removes the nodes of one delete action. The steps are written in
// the order that undo needs: nodes come back before they are attached to frames or linked.
class NodeDeletion final {
	GraphTarget target;
	Ref<ShaderGraph> model;
	const LocalVector<int> &ids;
	List<ShaderGraph::Connection> touching_links;

	static bool same_link(const ShaderGraph::Connection &in_a, const ShaderGraph::Connection &in_b) {
		return in_a.from_node == in_b.from_node && in_a.from_port == in_b.from_port && in_a.to_node == in_b.to_node && in_a.to_port == in_b.to_port;
	}

	bool touches_deleted(const ShaderGraph::Connection &in_link, int in_id) const {
		return in_link.from_node == in_id || in_link.to_node == in_id;
	}

public:
	NodeDeletion(const GraphTarget &in_target, const Ref<ShaderGraph> &in_model, const LocalVector<int> &in_ids) :
			target(in_target), model(in_model), ids(in_ids) {
		model->get_node_connections(&touching_links);
	}

	void drop_links_from_view() const {
		for (const int id : ids) {
			for (const ShaderGraph::Connection &link : touching_links) {
				if (touches_deleted(link, id)) {
					target.history->add_do_method(target.view, "disconnect_nodes", target.type, link.from_node, link.from_port, link.to_node, link.to_port);
				}
			}
		}
	}

	// A shader keeps its own nodes only while no group is open. Inside a group the group graph owns them.
	void restore_nodes(VisualShader *in_owner_shader) const {
		for (const int id : ids) {
			const Ref<VisualShaderNode> node = model->get_node(id);
			if (in_owner_shader) {
				target.history->add_undo_method(in_owner_shader, "add_node", target.type, node, model->get_node_position(id), id);
			} else {
				target.history->add_undo_method(target.model, "add_node", node, model->get_node_position(id), id);
			}
			target.history->add_undo_method(target.view, "add_node", target.type, id, false, false);
		}
	}

	void fix_frame_membership() const {
		for (const int id : ids) {
			const Ref<VisualShaderNodeFrame> as_frame = model->get_node(id);
			if (as_frame.is_valid()) {
				for (const int member : as_frame->get_attached_nodes()) {
					queue_detach(member, id);
				}
			}

			const Ref<VisualShaderNode> node = model->get_node(id);
			if (node->get_frame() != -1) {
				queue_detach(id, node->get_frame());
			}
		}
	}

	void restore_frame_sizes(Object *in_editor) const {
		for (const int id : ids) {
			const Ref<VisualShaderNodeFrame> as_frame = model->get_node(id);
			if (as_frame.is_valid()) {
				target.history->add_undo_method(in_editor, "_set_node_size", target.type, id, as_frame->get_size());
			}
		}
	}

	// Returns the names of the parameters that go away with the nodes.
	HashSet<String> queue_removal() const {
		HashSet<String> removed_parameters;
		for (const int id : ids) {
			target.history->add_do_method(target.model, "remove_node", id);

			const Ref<VisualShaderNode> node = model->get_node(id);
			const VisualShaderNodeParameter *parameter = Object::cast_to<VisualShaderNodeParameter>(node.ptr());
			if (parameter) {
				removed_parameters.insert(parameter->get_parameter_name());
			}
		}
		return removed_parameters;
	}

	void restore_links() const {
		List<ShaderGraph::Connection> restored;
		for (const int id : ids) {
			for (const ShaderGraph::Connection &link : touching_links) {
				if (!touches_deleted(link, id) || contains(restored, link)) {
					continue;
				}
				// A link between two deleted nodes is seen twice. Restoring it twice would raise an error on undo.
				target.history->add_undo_method(target.model, "connect_nodes", link.from_node, link.from_port, link.to_node, link.to_port);
				target.history->add_undo_method(target.view, "connect_nodes", target.type, link.from_node, link.from_port, link.to_node, link.to_port);
				restored.push_back(link);
			}
		}
	}

	void remove_from_view() const {
		for (const int id : ids) {
			target.history->add_do_method(target.view, "remove_node", target.type, id, false);
		}
	}

private:
	void queue_detach(int in_member, int in_frame) const {
		target.history->add_do_method(target.model, "detach_node_from_frame", in_member);
		target.history->add_do_method(target.view, "detach_node_from_frame", target.type, in_member);
		target.history->add_undo_method(target.model, "attach_node_to_frame", in_member, in_frame);
		target.history->add_undo_method(target.view, "attach_node_to_frame", target.type, in_member, in_frame);
	}

	static bool contains(const List<ShaderGraph::Connection> &in_list, const ShaderGraph::Connection &in_link) {
		for (const ShaderGraph::Connection &entry : in_list) {
			if (same_link(entry, in_link)) {
				return true;
			}
		}
		return false;
	}
};

} // namespace

void VisualShaderEditor::_node_dragged(const Vector2 &in_from, const Vector2 &in_to, int in_node_arg) {
	// Every drag is filed under the current shader type. Group graphs are not told apart here.
	drag_buffer.push_back({ get_current_shader_type(), in_node_arg, in_from / cached_theme_base_scale, in_to / cached_theme_base_scale });

	// A drag of several nodes reports once per node. One deferred call turns them into one undo step.
	if (!drag_dirty) {
		member_callable(this, &VisualShaderEditor::_nodes_dragged).call_deferred();
	}
	drag_dirty = true;
}

void VisualShaderEditor::_nodes_dragged() {
	drag_dirty = false;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(frame_node_id_to_link_to == -1 ? TTR("Move VisualShader Node(s)") : TTR("Move and Attach VisualShader Node(s) to parent frame"));

	for (const DragOp &drag : drag_buffer) {
		history->add_do_method(edited_shader_graph.ptr(), "set_node_position", drag.node, drag.to);
		history->add_undo_method(edited_shader_graph.ptr(), "set_node_position", drag.node, drag.from);
		history->add_do_method(graph_plugin.ptr(), "set_node_position", drag.type, drag.node, drag.to);
		history->add_undo_method(graph_plugin.ptr(), "set_node_position", drag.type, drag.node, drag.from);
	}

	const VisualShader::Type type = get_current_shader_type();
	for (const int node_id : nodes_link_to_frame_buffer) {
		history->add_do_method(edited_shader_graph.ptr(), "attach_node_to_frame", node_id, frame_node_id_to_link_to);
		history->add_do_method(graph_plugin.ptr(), "attach_node_to_frame", type, node_id, frame_node_id_to_link_to);
		history->add_undo_method(graph_plugin.ptr(), "detach_node_from_frame", type, node_id);
		history->add_undo_method(edited_shader_graph.ptr(), "detach_node_from_frame", node_id);
	}
	history->commit_action();

	_handle_node_drop_on_connection();

	drag_buffer.clear();
	nodes_link_to_frame_buffer.clear();
	frame_node_id_to_link_to = -1;
}

void VisualShaderEditor::_connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	const int from = in_from.to_int();
	const int to = in_to.to_int();
	if (!edited_shader_graph->can_connect_nodes(from, in_from_index, to, in_to_index)) {
		return;
	}

	// With the swap key held, the source that this input had before is moved to the port that was
	// disconnected last.
	const bool swap = last_to_node != -1 && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	const VisualShader::Type type = get_current_shader_type();

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Nodes Connected"));
	const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };

	// An input takes one link, so the link it already has is replaced.
	List<ShaderGraph::Connection> existing;
	edited_shader_graph->get_node_connections(&existing);
	for (const ShaderGraph::Connection &old_link : existing) {
		if (old_link.to_node != to || old_link.to_port != in_to_index) {
			continue;
		}
		links.unlink(old_link, "connect_nodes");
		if (swap) {
			history->add_do_method(visual_shader.ptr(), "connect_nodes", type, old_link.from_node, old_link.from_port, last_to_node, last_to_port);
			history->add_undo_method(visual_shader.ptr(), "disconnect_nodes", type, old_link.from_node, old_link.from_port, last_to_node, last_to_port);
			history->add_do_method(graph_plugin.ptr(), "connect_nodes", type, old_link.from_node, old_link.from_port, last_to_node, last_to_port);
			history->add_undo_method(graph_plugin.ptr(), "disconnect_nodes", type, old_link.from_node, old_link.from_port, last_to_node, last_to_port);
		}
		break;
	}

	links.link({ from, in_from_index, to, in_to_index }, "connect_nodes");
	links.refresh_view(from);
	links.refresh_view(to);
	history->commit_action();

	last_to_node = -1;
	last_to_port = -1;
}

void VisualShaderEditor::_disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	graph->disconnect_node(in_from, in_from_index, in_to, in_to_index);

	const int from = in_from.to_int();
	const int to = in_to.to_int();

	// The input is remembered so that the next link can take its place.
	last_to_node = to;
	last_to_port = in_to_index;
	info_label->show();

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Nodes Disconnected"));
	const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), get_current_shader_type() };
	links.unlink({ from, in_from_index, to, in_to_index }, "connect_nodes");
	links.refresh_view(to);
	history->commit_action();
}

void VisualShaderEditor::_connection_drag_ended() {
	info_label->hide();
}

void VisualShaderEditor::_connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position) {
	from_node = in_from.to_int();
	from_slot = in_from_slot;

	VisualShaderNode::PortType dragged_type = VisualShaderNode::PORT_TYPE_MAX;
	const Ref<VisualShaderNode> source = edited_shader_graph->get_node(from_node);
	if (source.is_valid()) {
		dragged_type = source->get_output_port_type(from_slot);
	}
	_show_members_dialog(true, VisualShaderNode::PORT_TYPE_MAX, dragged_type);
}

void VisualShaderEditor::_connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position) {
	to_node = in_to.to_int();
	to_slot = in_to_slot;

	VisualShaderNode::PortType dragged_type = VisualShaderNode::PORT_TYPE_MAX;
	const Ref<VisualShaderNode> target = edited_shader_graph->get_node(to_node);
	if (target.is_valid()) {
		dragged_type = target->get_input_port_type(to_slot);
	}
	_show_members_dialog(true, dragged_type, VisualShaderNode::PORT_TYPE_MAX);
}

bool VisualShaderEditor::_check_node_drop_on_connection(const Vector2 &in_position, Ref<GraphEdit::Connection> *out_closest_connection, int *out_from_port, int *out_to_port) {
	// Only a single node that has inputs and outputs but no links yet can be inserted into a link.
	const DropCandidate candidate = pick_drop_candidate(graph, edited_shader_graph);
	if (candidate.count != 1 || candidate.node.is_null()) {
		return false;
	}

	const List<Ref<GraphEdit::Connection>> crossed = graph->get_connections_intersecting_with_rect(candidate.rect);
	if (crossed.is_empty()) {
		return false;
	}
	const Ref<GraphEdit::Connection> hit = crossed.front()->get();

	const Ref<VisualShaderNode> inserted = candidate.node;
	if (inserted->is_any_port_connected() || inserted->get_input_port_count() == 0 || inserted->get_output_port_count() == 0) {
		return false;
	}

	const Ref<VisualShaderNode> upstream = edited_shader_graph->get_node(String(hit->from_node).to_int());
	const Ref<VisualShaderNode> downstream = edited_shader_graph->get_node(String(hit->to_node).to_int());
	const VisualShaderNode::PortType incoming_type = upstream->get_output_port_type(hit->from_port);
	const VisualShaderNode::PortType outgoing_type = downstream->get_input_port_type(hit->to_port);

	// A reroute node takes any type.
	const bool is_reroute = Object::cast_to<VisualShaderNodeReroute>(inserted.ptr()) != nullptr;
	const int entry_port = pick_input_port(edited_shader_graph, inserted, incoming_type, is_reroute);
	const int exit_port = pick_output_port(edited_shader_graph, inserted, outgoing_type, is_reroute);
	if (entry_port == -1 || exit_port == -1) {
		return false;
	}

	if (out_closest_connection) {
		*out_closest_connection = hit;
	}
	if (out_from_port) {
		*out_from_port = exit_port;
	}
	if (out_to_port) {
		*out_to_port = entry_port;
	}
	return true;
}

void VisualShaderEditor::_handle_node_drop_on_connection() {
	Ref<GraphEdit::Connection> hit;
	int exit_port = -1;
	int entry_port = -1;
	if (!_check_node_drop_on_connection(graph->get_local_mouse_position(), &hit, &exit_port, &entry_port)) {
		return;
	}

	const int dropped_id = drag_buffer.front()->get().node;
	const int upstream_id = String(hit->from_node).to_int();
	const int downstream_id = String(hit->to_node).to_int();

	_vs_create_action(TTR("Insert node"));
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const GraphTarget links{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), get_current_shader_type() };

	// The old link is cut and two new ones run through the dropped node.
	links.unlink({ upstream_id, hit->from_port, downstream_id, hit->to_port }, "connect_nodes");
	links.link({ upstream_id, hit->from_port, dropped_id, entry_port }, "connect_nodes");
	links.link({ dropped_id, exit_port, downstream_id, hit->to_port }, "connect_nodes");
	history->commit_action();

	call_deferred(CACHED_NAME("_update_graph"));
}

void VisualShaderEditor::_delete_nodes(int in_type_arg, const LocalVector<int> &in_nodes) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const GraphTarget target{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), VisualShader::Type(in_type_arg) };
	const NodeDeletion deletion(target, edited_shader_graph, in_nodes);

	deletion.drop_links_from_view();
	deletion.restore_nodes(visual_shader.is_valid() && group_edit_stack.is_empty() ? visual_shader.ptr() : nullptr);
	deletion.fix_frame_membership();
	deletion.restore_frame_sizes(this);

	HashSet<String> parameter_names = deletion.queue_removal();
	deletion.restore_links();
	deletion.remove_from_view();

	// References to a deleted parameter have to be cleared as well.
	if (parameter_names.size() > 0) {
		history->add_do_method(this, "_update_parameters", true);
		history->add_undo_method(this, "_update_parameters", true);
		_update_parameter_refs(parameter_names);
	}
}

void VisualShaderEditor::_detach_nodes_from_frame(int in_type_arg, const List<int> &in_nodes) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (const int node_id : in_nodes) {
		const Ref<VisualShaderNode> node = edited_shader_graph->get_node(node_id);
		if (node.is_null() || node->get_frame() == -1) {
			continue;
		}
		const int frame_id = node->get_frame();
		history->add_do_method(graph_plugin.ptr(), "detach_node_from_frame", in_type_arg, node_id);
		history->add_do_method(edited_shader_graph.ptr(), "detach_node_from_frame", node_id);
		history->add_undo_method(edited_shader_graph.ptr(), "attach_node_to_frame", node_id, frame_id);
		history->add_undo_method(graph_plugin.ptr(), "attach_node_to_frame", in_type_arg, node_id, frame_id);
	}
}

void VisualShaderEditor::_detach_nodes_from_frame_request() {
	List<int> selected_ids;
	for (Entity *child : graph->iterate_children()) {
		GraphElement *element = Object::cast_to<GraphElement>(child);
		if (element && element->is_selected()) {
			selected_ids.push_back(String(element->get_name()).to_int());
		}
	}
	if (selected_ids.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Detach VisualShader Node(s) from Frame"));
	_detach_nodes_from_frame(get_current_shader_type(), selected_ids);
	history->commit_action();
}

void VisualShaderEditor::_delete_node_request(int in_type_arg, int in_node_arg) {
	const Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_arg);
	if (!node->is_deletable()) {
		return;
	}

	LocalVector<int> doomed;
	doomed.push_back(in_node_arg);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Delete VisualShader Node"));
	_delete_nodes(in_type_arg, doomed);
	history->commit_action();
}

void VisualShaderEditor::_delete_nodes_request(const TypedArray<StringName> &in_nodes) {
	LocalVector<int> doomed;

	if (in_nodes.is_empty()) {
		// The context menu gives no list, so the selection in the graph is used.
		for (Entity *child : graph->iterate_children()) {
			GraphElement *element = Object::cast_to<GraphElement>(child);
			if (!element) {
				continue;
			}
			const int id = String(element->get_name()).to_int();
			const Ref<VisualShaderNode> node = edited_shader_graph->get_node(id);
			if (node->is_deletable() && element->is_selected()) {
				doomed.push_back(element->get_name().string().to_int());
			}
		}
	} else {
		for (int i = 0; i < in_nodes.size(); i++) {
			const int id = in_nodes[i].operator String().to_int();
			if (edited_shader_graph->get_node(id)->is_deletable()) {
				doomed.push_back(id);
			}
		}
	}

	if (doomed.is_empty()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(TTR("Delete VisualShader Node(s)"));
	_delete_nodes(get_current_shader_type(), doomed);
	history->commit_action();
}
