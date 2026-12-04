/**************************************************************************/
/*  blend_tree_rules.cpp                                                  */

#include "blend_tree_rules.h"

String BlendTreeRules::get_free_node_name(const Ref<AnimationNodeBlendTree> &in_tree, const String &in_wanted) {
	String name = in_wanted;
	for (int number = 2; in_tree->has_node(name); number++) {
		name = in_wanted + " " + itos(number);
	}
	return name;
}

bool BlendTreeRules::get_filter_value(FilterAction in_action, bool in_filtered, bool in_parent_filtered) {
	switch (in_action) {
		case FilterAction::FILL:
			return in_filtered || in_parent_filtered;
		case FilterAction::INVERT:
			return !in_filtered;
		case FilterAction::CLEAR:
			return false;
	}
	return in_filtered;
}

String BlendTreeRules::get_track_types_label(const RBSet<String> *in_types) {
	String label = "[";
	if (in_types && !in_types->is_empty()) {
		// The first name shows twice. The dialog has always read this way.
		label += in_types->front()->get();
		for (const String &type : *in_types) {
			label += " / " + type;
		}
	}
	return label + "]";
}

AnimationNodeBlendTree::ConnectionError BlendTreeRules::check_rewire(const Ref<AnimationNodeBlendTree> &in_tree, const AnimationNodeBlendTree::NodeConnection &in_wire, StringName &r_replaced) {
	r_replaced = StringName();
	const AnimationNodeBlendTree::ConnectionError error = in_tree->can_connect_node(in_wire.input_node, in_wire.input_index, in_wire.output_node);
	if (error != AnimationNodeBlendTree::CONNECTION_ERROR_CONNECTION_EXISTS) {
		return error;
	}

	// The tree reports the same error for a taken port and a taken source.
	LocalVector<AnimationNodeBlendTree::NodeConnection> connections;
	in_tree->get_node_connections(&connections);
	StringName in_port;
	for (const AnimationNodeBlendTree::NodeConnection &other : connections) {
		if (other.input_node == in_wire.input_node && other.input_index == in_wire.input_index) {
			in_port = other.output_node;
		} else if (other.output_node == in_wire.output_node) {
			return error;
		}
	}
	if (in_port == StringName()) {
		return error;
	}
	r_replaced = in_port;
	return AnimationNodeBlendTree::CONNECTION_OK;
}
