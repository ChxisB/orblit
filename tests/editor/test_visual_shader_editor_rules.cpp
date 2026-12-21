/**************************************************************************/
/*  test_visual_shader_editor_rules.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_visual_shader_editor_rules)

#ifdef TOOLS_ENABLED

#include "modules/rendering/visual_shader/editor/visual_shader_editor_rules.h"

namespace TestVisualShaderEditorRules {

using namespace VisualShaderEditorRules;

TEST_CASE("[Editor][VisualShader] Each shader mode picks its type selector") {
	CHECK(selector_for_mode(VisualShader::MODE_SKY) == TypeSelector::SKY);
	CHECK(selector_for_mode(VisualShader::MODE_FOG) == TypeSelector::FOG);
	CHECK(selector_for_mode(VisualShader::MODE_PARTICLES) == TypeSelector::PARTICLES);
	CHECK(selector_for_mode(VisualShader::MODE_TEXTURE_BLIT) == TypeSelector::TEXTURE_BLIT);
	CHECK(selector_for_mode(VisualShader::MODE_SPATIAL) == TypeSelector::STANDARD);
	CHECK(selector_for_mode(VisualShader::MODE_CANVAS_ITEM) == TypeSelector::STANDARD);
}

TEST_CASE("[Editor][VisualShader] The type range ends where the next mode starts") {
	CHECK(type_range_end(VisualShader::MODE_PARTICLES, VisualShader::TYPE_START) == VisualShader::TYPE_SKY);
	CHECK(type_range_end(VisualShader::MODE_SKY, VisualShader::TYPE_SKY) == VisualShader::TYPE_FOG);
	CHECK(type_range_end(VisualShader::MODE_FOG, VisualShader::TYPE_FOG) == VisualShader::TYPE_TEXTURE_BLIT);
	CHECK(type_range_end(VisualShader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT) == VisualShader::TYPE_MAX);
	CHECK(type_range_end(VisualShader::MODE_SPATIAL, VisualShader::TYPE_VERTEX) == VisualShader::TYPE_VERTEX + 3);
}

TEST_CASE("[Editor][VisualShader] Only vector outputs split into scalar rows") {
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_VECTOR_2D) == 2);
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_VECTOR_3D) == 3);
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_VECTOR_4D) == 4);
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_SCALAR) == 0);
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_TRANSFORM) == 0);
	CHECK(expanded_component_count(VisualShaderNode::PORT_TYPE_SAMPLER) == 0);
}

TEST_CASE("[Editor][VisualShader] A new expression starts with code that matches its output") {
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_SCALAR) == "output0 = 1.0;");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_SCALAR_INT) == "output0 = 1;");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_SCALAR_UINT) == "output0 = 1u;");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_VECTOR_3D) == "output0 = vec3(1.0, 1.0, 1.0);");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_BOOLEAN) == "output0 = true;");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_TRANSFORM) == "output0 = mat4(1.0);");
	CHECK(default_expression_for(VisualShaderNode::PORT_TYPE_SAMPLER).is_empty());
}

} // namespace TestVisualShaderEditorRules

#endif // TOOLS_ENABLED
