/**************************************************************************/
/*  visual_shader_editor_rules.h                                          */

#pragma once

#include "../visual_shader.h"
#include "../visual_shader_group.h"

// Rules of the visual shader editor that need no widgets.
namespace VisualShaderEditorRules {

// The type selector the toolbar shows for a shader mode.
enum class TypeSelector {
	STANDARD,
	PARTICLES,
	SKY,
	FOG,
	TEXTURE_BLIT,
};

[[nodiscard]] TypeSelector selector_for_mode(int in_mode);

// The first shader type that does not belong to the mode. The standard modes own three types.
[[nodiscard]] int type_range_end(int in_mode, int in_first_type);

// Number of scalar rows a vector output splits into, or 0 for any other port type.
[[nodiscard]] int expanded_component_count(VisualShaderNode::PortType in_type);

// Starting code of an expression node that feeds an input port of the given type.
[[nodiscard]] String default_expression_for(VisualShaderNode::PortType in_type);

// Parameters, varyings and global expressions need the whole shader, so a group cannot hold them.
// The boundary nodes of a group are the other way round and only exist inside a group.
[[nodiscard]] bool is_type_disallowed_in_group(const StringName &in_type_name, bool in_inside_group);

// True when the pasted group is the target itself or holds the target somewhere in its nesting.
// Pasting it into the target would then make the target contain itself.
[[nodiscard]] bool group_would_create_cycle(const Ref<VisualShaderGroup> &in_pasted_group, const Ref<VisualShaderGroup> &in_target_group);

} // namespace VisualShaderEditorRules
