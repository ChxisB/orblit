/**************************************************************************/
/*  test_blend_tree_rules.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_blend_tree_rules);

#ifdef TOOLS_ENABLED

#include "editor/animation/blend_tree_rules.h"

namespace TestBlendTreeRules {

Ref<AnimationNodeAnimation> _add_blend_source(const Ref<AnimationNodeBlendTree> &in_tree, const StringName &in_name) {
	Ref<AnimationNodeAnimation> node;
	node.instantiate();
	in_tree->add_node(in_name, node);
	return node;
}

TEST_CASE("[Editor][BlendTreeRules] A taken node name gets the next free number") {
	Ref<AnimationNodeBlendTree> tree;
	tree.instantiate();
	CHECK(BlendTreeRules::get_free_node_name(tree, "Walk") == "Walk");
	_add_blend_source(tree, "Walk");
	CHECK(BlendTreeRules::get_free_node_name(tree, "Walk") == "Walk 2");
	_add_blend_source(tree, "Walk 2");
	CHECK(BlendTreeRules::get_free_node_name(tree, "Walk") == "Walk 3");
}

TEST_CASE("[Editor][BlendTreeRules] Bulk filter actions") {
	using BlendTreeRules::FilterAction;
	CHECK(BlendTreeRules::get_filter_value(FilterAction::FILL, false, true));
	CHECK(BlendTreeRules::get_filter_value(FilterAction::FILL, true, false));
	CHECK_FALSE(BlendTreeRules::get_filter_value(FilterAction::FILL, false, false));
	CHECK(BlendTreeRules::get_filter_value(FilterAction::INVERT, false, false));
	CHECK_FALSE(BlendTreeRules::get_filter_value(FilterAction::INVERT, true, true));
	CHECK_FALSE(BlendTreeRules::get_filter_value(FilterAction::CLEAR, true, true));
}

TEST_CASE("[Editor][BlendTreeRules] The track kind label repeats the first kind") {
	CHECK(BlendTreeRules::get_track_types_label(nullptr) == "[]");
	RBSet<String> types;
	types.insert("Functions");
	types.insert("Audio Clips");
	CHECK(BlendTreeRules::get_track_types_label(&types) == "[Audio Clips / Audio Clips / Functions]");
}

TEST_CASE("[Editor][BlendTreeRules] A new wire replaces the one in its port") {
	Ref<AnimationNodeBlendTree> tree;
	tree.instantiate();
	Ref<AnimationNodeAdd2> mix;
	mix.instantiate();
	tree->add_node("Mix", mix);
	_add_blend_source(tree, "A");
	_add_blend_source(tree, "B");
	_add_blend_source(tree, "C");
	tree->connect_node("Mix", 0, "A");
	tree->connect_node("Mix", 1, "C");

	StringName replaced;
	CHECK(BlendTreeRules::check_rewire(tree, { "Mix", 0, "B" }, replaced) == AnimationNodeBlendTree::CONNECTION_OK);
	CHECK(replaced == StringName("A"));

	// A source that already feeds another port is refused.
	CHECK(BlendTreeRules::check_rewire(tree, { "Mix", 0, "C" }, replaced) == AnimationNodeBlendTree::CONNECTION_ERROR_CONNECTION_EXISTS);
	CHECK(replaced == StringName());

	// Asking leaves the tree as it was.
	LocalVector<AnimationNodeBlendTree::NodeConnection> wires;
	tree->get_node_connections(&wires);
	CHECK(wires.size() == 2);
}

} // namespace TestBlendTreeRules

#endif // TOOLS_ENABLED
