/**************************************************************************/
/*  test_visual_shader_editor_rules.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_visual_shader_editor_rules)

#ifdef TOOLS_ENABLED

#include "modules/rendering/visual_shader/editor/visual_shader_editor_rules.h"
#include "modules/rendering/visual_shader/vs_nodes/visual_shader_nodes.h"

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

TEST_CASE("[Editor][VisualShader] Group boundary nodes belong inside a group only") {
	const StringName group_input = VisualShaderNodeGroupInput::get_static_class_name();
	const StringName group_output = VisualShaderNodeGroupOutput::get_static_class_name();

	CHECK(is_type_disallowed_in_group(group_input, false));
	CHECK(is_type_disallowed_in_group(group_output, false));
	CHECK_FALSE(is_type_disallowed_in_group(group_input, true));
	CHECK_FALSE(is_type_disallowed_in_group(group_output, true));
	CHECK_FALSE(is_type_disallowed_in_group(VisualShaderNodeFloatOp::get_static_class_name(), false));
}

TEST_CASE("[Editor][VisualShader] Nodes that need the whole shader stay out of a group") {
	CHECK(is_type_disallowed_in_group(VisualShaderNodeFloatParameter::get_static_class_name(), true));
	CHECK(is_type_disallowed_in_group(VisualShaderNodeParameterRef::get_static_class_name(), true));
	CHECK(is_type_disallowed_in_group(VisualShaderNodeVaryingGetter::get_static_class_name(), true));
	CHECK(is_type_disallowed_in_group(VisualShaderNodeVaryingSetter::get_static_class_name(), true));
	CHECK(is_type_disallowed_in_group(VisualShaderNodeGlobalExpression::get_static_class_name(), true));
	CHECK_FALSE(is_type_disallowed_in_group(VisualShaderNodeFloatOp::get_static_class_name(), true));
	CHECK_FALSE(is_type_disallowed_in_group(VisualShaderNodeFloatConstant::get_static_class_name(), true));
	// Outside a group the same nodes are fine.
	CHECK_FALSE(is_type_disallowed_in_group(VisualShaderNodeFloatParameter::get_static_class_name(), false));
}

// Makes the outer group use the inner one as a node.
static void nest(const Ref<VisualShaderGroup> &in_outer, const Ref<VisualShaderGroup> &in_inner) {
	Ref<VisualShaderNodeGroup> use;
	use.instantiate();
	use->set_group(in_inner);
	in_outer->add_node(use, Vector2(), in_outer->get_valid_node_id());
}

TEST_CASE("[Editor][VisualShader] Pasting a group into itself or its own contents makes a cycle") {
	Ref<VisualShaderGroup> outer;
	outer.instantiate();
	Ref<VisualShaderGroup> middle;
	middle.instantiate();
	Ref<VisualShaderGroup> inner;
	inner.instantiate();
	Ref<VisualShaderGroup> unrelated;
	unrelated.instantiate();
	nest(outer, middle);
	nest(middle, inner);

	CHECK(group_would_create_cycle(outer, outer));
	CHECK(group_would_create_cycle(outer, middle));
	// The walk follows nested groups, not only the first level.
	CHECK(group_would_create_cycle(outer, inner));
	CHECK_FALSE(group_would_create_cycle(inner, outer));
	CHECK_FALSE(group_would_create_cycle(middle, outer));
	CHECK_FALSE(group_would_create_cycle(outer, unrelated));
	CHECK_FALSE(group_would_create_cycle(unrelated, outer));
}

TEST_CASE("[Editor][VisualShader] A missing group never makes a cycle") {
	Ref<VisualShaderGroup> group;
	group.instantiate();

	CHECK_FALSE(group_would_create_cycle(Ref<VisualShaderGroup>(), group));
	CHECK_FALSE(group_would_create_cycle(group, Ref<VisualShaderGroup>()));
	CHECK_FALSE(group_would_create_cycle(Ref<VisualShaderGroup>(), Ref<VisualShaderGroup>()));
}

} // namespace TestVisualShaderEditorRules

#endif // TOOLS_ENABLED
