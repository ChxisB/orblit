/**************************************************************************/
/*  visual_shader_editor_rules.h                                          */

#pragma once

#include "../visual_shader.h"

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

} // namespace VisualShaderEditorRules
