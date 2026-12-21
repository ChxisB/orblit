/**************************************************************************/
/*  visual_shader_editor_rules.cpp                                        */

#include "visual_shader_editor_rules.h"

namespace VisualShaderEditorRules {

TypeSelector selector_for_mode(int in_mode) {
	switch (in_mode) {
		case VisualShader::MODE_SKY:
			return TypeSelector::SKY;
		case VisualShader::MODE_FOG:
			return TypeSelector::FOG;
		case VisualShader::MODE_PARTICLES:
			return TypeSelector::PARTICLES;
		case VisualShader::MODE_TEXTURE_BLIT:
			return TypeSelector::TEXTURE_BLIT;
		default:
			return TypeSelector::STANDARD;
	}
}

int type_range_end(int in_mode, int in_first_type) {
	switch (selector_for_mode(in_mode)) {
		case TypeSelector::PARTICLES:
			return VisualShader::TYPE_SKY; // Includes the custom particle types.
		case TypeSelector::SKY:
			return VisualShader::TYPE_FOG;
		case TypeSelector::FOG:
			return VisualShader::TYPE_TEXTURE_BLIT;
		case TypeSelector::TEXTURE_BLIT:
			return VisualShader::TYPE_MAX;
		case TypeSelector::STANDARD:
			break;
	}
	return in_first_type + 3; // Vertex, fragment and light.
}

int expanded_component_count(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return 2;
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return 3;
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return 4;
		default:
			return 0;
	}
}

String default_expression_for(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_SCALAR:
			return "output0 = 1.0;";
		case VisualShaderNode::PORT_TYPE_SCALAR_INT:
			return "output0 = 1;";
		case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
			return "output0 = 1u;";
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return "output0 = vec2(1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return "output0 = vec3(1.0, 1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return "output0 = vec4(1.0, 1.0, 1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_BOOLEAN:
			return "output0 = true;";
		case VisualShaderNode::PORT_TYPE_TRANSFORM:
			return "output0 = mat4(1.0);";
		default:
			return String();
	}
}

} // namespace VisualShaderEditorRules
