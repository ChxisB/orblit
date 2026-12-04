/**************************************************************************/
/*  blend_tree_rules.h                                                    */

#pragma once

#include "core/containers/rb_set.h"
#include "scene/animation/animation_blend_tree.h"

// Choices the blend tree editor makes that need no widgets.
namespace BlendTreeRules {

enum class FilterAction {
	FILL,
	INVERT,
	CLEAR,
};

// The first of "name", "name 2", "name 3" that the tree does not hold.
[[nodiscard]] String get_free_node_name(const Ref<AnimationNodeBlendTree> &in_tree, const String &in_wanted);

// What a track filter becomes under a bulk action. `in_parent_filtered` is
// the new value of the row above.
[[nodiscard]] bool get_filter_value(FilterAction in_action, bool in_filtered, bool in_parent_filtered);

// The row label for a node's own tracks. Takes null for a node with none.
[[nodiscard]] String get_track_types_label(const RBSet<String> *in_types);

// Whether `in_wire` can be made. A wire already in its port does not block it.
// That wire's source is reported in `r_replaced`, empty when there is none.
[[nodiscard]] AnimationNodeBlendTree::ConnectionError check_rewire(const Ref<AnimationNodeBlendTree> &in_tree, const AnimationNodeBlendTree::NodeConnection &in_wire, StringName &r_replaced);

} // namespace BlendTreeRules
