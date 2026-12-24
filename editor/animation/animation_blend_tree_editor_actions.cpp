/**************************************************************************/
/*  animation_blend_tree_editor_actions.cpp                               */

#include "editor/animation/animation_blend_tree_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/progress_bar.h"

void AnimationNodeBlendTreeEditor::_commit_with_redraw(EditorUndoRedoManager *in_undo_redo) {
	in_undo_redo->add_do_method(this, "update_graph");
	in_undo_redo->add_undo_method(this, "update_graph");
	in_undo_redo->commit_action();
}

void AnimationNodeBlendTreeEditor::_property_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing) {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Parameter Changed: %s"), in_property), UndoRedo::MERGE_ENDS);
	undo_redo->add_do_property(tree, in_property, in_value);
	undo_redo->add_undo_property(tree, in_property, tree->get(in_property));
	_commit_with_redraw(undo_redo);
	updating = false;
}

void AnimationNodeBlendTreeEditor::_node_dragged(const Vector2 &in_from, const Vector2 &in_to, const StringName &in_which) {
	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Node Moved"));
	undo_redo->add_do_method(blend_tree.ptr(), "set_node_position", in_which, in_to / EDSCALE);
	undo_redo->add_undo_method(blend_tree.ptr(), "set_node_position", in_which, in_from / EDSCALE);
	_commit_with_redraw(undo_redo);
	updating = false;
}

void AnimationNodeBlendTreeEditor::_connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	if (read_only) {
		return;
	}

	StringName replaced;
	if (BlendTreeRules::check_rewire(blend_tree, { in_to, in_to_index, in_from }, replaced) != AnimationNodeBlendTree::CONNECTION_OK) {
		EditorNode::get_singleton()->show_warning(TTR("Unable to connect, port may be in use or connection may be invalid."));
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Nodes Connected"));
	// The wire this one replaces goes and comes back with the same action.
	if (replaced != StringName()) {
		undo_redo->add_do_method(blend_tree.ptr(), "disconnect_node", in_to, in_to_index);
	}
	undo_redo->add_do_method(blend_tree.ptr(), "connect_node", in_to, in_to_index, in_from);
	undo_redo->add_undo_method(blend_tree.ptr(), "disconnect_node", in_to, in_to_index);
	if (replaced != StringName()) {
		undo_redo->add_undo_method(blend_tree.ptr(), "connect_node", in_to, in_to_index, replaced);
	}
	_commit_with_redraw(undo_redo);
}

void AnimationNodeBlendTreeEditor::_disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index) {
	if (read_only) {
		return;
	}

	graph->disconnect_node(in_from, in_from_index, in_to, in_to_index);

	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Nodes Disconnected"));
	undo_redo->add_do_method(blend_tree.ptr(), "disconnect_node", in_to, in_to_index);
	undo_redo->add_undo_method(blend_tree.ptr(), "connect_node", in_to, in_to_index, in_from);
	_commit_with_redraw(undo_redo);
	updating = false;
}

void AnimationNodeBlendTreeEditor::_anim_selected(int in_index, const Array &in_options, const String &in_node_arg) {
	const String option = in_options[in_index];
	const Ref<AnimationNodeAnimation> anim = blend_tree->get_node(in_node_arg);
	RETURN_IF(anim.is_null());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Animation"));
	undo_redo->add_do_method(anim.ptr(), "set_animation", option);
	undo_redo->add_undo_method(anim.ptr(), "set_animation", anim->get_animation());
	_commit_with_redraw(undo_redo);
}

void AnimationNodeBlendTreeEditor::_delete_node_request(const String &in_which) {
	if (read_only) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Delete Node"));
	undo_redo->add_do_method(blend_tree.ptr(), "remove_node", in_which);
	undo_redo->add_undo_method(blend_tree.ptr(), "add_node", in_which, blend_tree->get_node(in_which), blend_tree->get_node_position(in_which));

	// Removing a node drops its wires, so undo has to make them again.
	LocalVector<AnimationNodeBlendTree::NodeConnection> connections;
	blend_tree->get_node_connections(&connections);
	for (const AnimationNodeBlendTree::NodeConnection &wire : connections) {
		if (wire.output_node == in_which || wire.input_node == in_which) {
			undo_redo->add_undo_method(blend_tree.ptr(), "connect_node", wire.input_node, wire.input_index, wire.output_node);
		}
	}
	_commit_with_redraw(undo_redo);

	// The inspector goes back to the blend tree.
	EditorNode::get_singleton()->push_item(blend_tree.ptr(), "", true);
}

void AnimationNodeBlendTreeEditor::_delete_nodes_request(const TypedArray<StringName> &in_nodes) {
	if (read_only) {
		return;
	}

	LocalVector<StringName> asked;
	if (in_nodes.is_empty()) {
		asked = _get_selected_node_names();
	} else {
		for (int i = 0; i < in_nodes.size(); i++) {
			asked.push_back(in_nodes[i]);
		}
	}
	LocalVector<StringName> to_erase;
	for (const StringName &name : asked) {
		if (blend_tree->get_node(name)->is_deletable()) {
			to_erase.push_back(name);
		}
	}
	if (to_erase.is_empty()) {
		return;
	}

	// One outer action, so a single undo brings every node back.
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Delete Node(s)"));
	for (const StringName &name : to_erase) {
		_delete_node_request(name);
	}
	undo_redo->commit_action();
}

void AnimationNodeBlendTreeEditor::_node_selected(Object *in_node_arg) {
	if (read_only) {
		return;
	}

	GraphNode *gn = Object::cast_to<GraphNode>(in_node_arg);
	RETURN_IF_NULL(gn);
	const Ref<AnimationNode> anode = blend_tree->get_node(gn->get_name());
	RETURN_IF(anode.is_null());

	EditorNode::get_singleton()->push_item(anode.ptr(), "", true);
}

void AnimationNodeBlendTreeEditor::_node_deselected(Object *in_node_arg) {
	if (_get_selected_node_names().is_empty()) {
		EditorNode::get_singleton()->push_item(blend_tree.ptr(), "", true);
	}
}

void AnimationNodeBlendTreeEditor::_open_in_editor(const String &in_which) {
	RETURN_IF(blend_tree->get_node(in_which).is_null());
	AnimationTreeEditor::get_singleton()->enter_editor(in_which);
}

void AnimationNodeBlendTreeEditor::_scroll_changed(const Vector2 &in_scroll) {
	if (read_only || updating || blend_tree.is_null()) {
		return;
	}
	updating = true;
	blend_tree->set_graph_offset(in_scroll / EDSCALE);
	updating = false;
}

// Fired while an undo action commits, so nothing can be recorded here. The
// blend tree drops the extra wires itself and the redraw shows the result.
void AnimationNodeBlendTreeEditor::_node_changed(const StringName &in_node_name) {
	update_graph();
}

void AnimationNodeBlendTreeEditor::_node_renamed(const String &in_text, const StringName &in_name_arg) {
	if (blend_tree.is_null() || !AnimationTreeEditor::get_singleton()->get_animation_tree()) {
		return;
	}

	const String prev_name = in_name_arg;
	RETURN_IF(prev_name.is_empty());
	GraphNode *gn = Object::cast_to<GraphNode>(graph->get_entity(prev_name));
	RETURN_IF_NULL(gn);

	const String &new_name = in_text;
	RETURN_IF_MSG(String(in_name_arg).validate_node_name() != in_name_arg, "Invalid AnimationNode name, ignoring rename.");
	RETURN_IF(new_name.is_empty() || new_name.contains_char('.') || new_name.contains_char('/'));
	if (new_name == prev_name) {
		return;
	}

	const String name = BlendTreeRules::get_free_node_name(blend_tree, new_name);
	const String base_path = AnimationTreeEditor::get_singleton()->get_base_path();

	updating = true;
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Node Renamed"));
	undo_redo->add_do_method(blend_tree.ptr(), "rename_node", prev_name, name);
	undo_redo->add_undo_method(blend_tree.ptr(), "rename_node", name, prev_name);
	_commit_with_redraw(undo_redo);
	updating = false;

	// Until the queued redraw runs, the graph on screen has to match.
	gn->set_name(new_name);
	gn->set_meta(animation_node_name_meta, new_name);
	gn->set_size(gn->get_minimum_size());
	_repath_property_editors(base_path + prev_name, base_path + name);
	graph->clear_connections();
	_connect_graph_nodes();
	if (animations.has(prev_name)) {
		ProgressBar *progress = animations[prev_name];
		animations.erase(prev_name);
		animations[new_name] = progress;
	}

	update_graph(); // Signals bound to the old name are made again.
	current_node_rename_text = String();
}

void AnimationNodeBlendTreeEditor::_repath_property_editors(const String &in_old_prefix, const String &in_new_prefix) {
	for (EditorProperty *editor : visible_properties) {
		const String path = editor->get_edited_property().string();
		if (path.begins_with(in_old_prefix)) {
			editor->set_object_and_property(editor->get_edited_object(), path.replace_first(in_old_prefix, in_new_prefix));
		}
	}
}

void AnimationNodeBlendTreeEditor::_node_renamed_focus_out(const StringName &in_name_arg) {
	// Empty when Enter already renamed, which redraws and frees the LineEdit.
	if (!current_node_rename_text.is_empty()) {
		_node_renamed(current_node_rename_text, in_name_arg);
	}
}

void AnimationNodeBlendTreeEditor::_node_rename_lineedit_changed(const String &in_text) {
	current_node_rename_text = in_text;
}
