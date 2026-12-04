/**************************************************************************/
/*  animation_node_defaults.h                                             */

#pragma once

#include "scene/animation/animation_tree.h"

// The base class answers for the parameters it owns, so it gets the first say.
[[nodiscard]] inline Variant animation_node_default_or(const AnimationNode &in_node, const StringName &in_parameter, const Variant &in_fallback) {
	const Variant own = in_node.AnimationNode::get_parameter_default_value(in_parameter);
	return own != Variant() ? own : in_fallback;
}
