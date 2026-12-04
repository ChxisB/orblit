/**************************************************************************/
/*  test_visual_shader.h                                                  */

#pragma once

#include "../visual_shader.h"
#include "../vs_nodes/visual_shader_nodes.h"

#include "tests/test_macros.h"

namespace TestVisualShader {

TEST_CASE("[Stage][VisualShader] Object creation and parameter") {
	Ref<VisualShader> vs = heap_new(VisualShader);
	CHECK(vs.is_valid());

	CHECK(vs->get_mode() == Shader::MODE_SPATIAL);

	for (int i = 1; i < Shader::MODE_MAX; i++) {
		vs->set_mode((Shader::Mode)i);
		CHECK(vs->get_mode() == i);
	}
}

TEST_CASE("[Stage][VisualShader] Testing VisualShaderNodes") {
	SUBCASE("Testing Entity Creation") {
		Ref<VisualShader> vs = heap_new(VisualShader);
		CHECK(vs.is_valid());

		for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
			Ref<VisualShaderNode> vsn = heap_new(VisualShaderNodeInput);
			CHECK(vsn.is_valid());
			vs->add_node(VisualShader::Type(i), vsn, Vector2(1, 10), i + 2);
			CHECK(vs->get_node(VisualShader::Type(i), i + 2) == vsn);
		}

		MUTE_ERROR_PRINTING;

		// Testing for Invalid entries.
		Ref<VisualShaderNode> vsn5 = heap_new(VisualShaderNodeInput);
		Ref<VisualShaderNode> vsn6 = heap_new(VisualShaderNodeInput);
		CHECK(vsn6.is_valid());
		CHECK(vsn5.is_valid());

		vs->add_node(VisualShader::TYPE_SKY, vsn5, Vector2(1, 10), 0);
		CHECK_FALSE(vs->get_node(VisualShader::TYPE_SKY, 0) == vsn6);
		vs->add_node(VisualShader::TYPE_MAX, vsn6, Vector2(1, 10), 7);
		CHECK_FALSE(vs->get_node(VisualShader::TYPE_SKY, 7) == vsn6);

		UNMUTE_ERROR_PRINTING;
	}

	SUBCASE("Testing VisualShaderNode position getter and setter") {
		Ref<VisualShader> vs = heap_new(VisualShader);
		CHECK(vs.is_valid());

		Ref<VisualShaderNode> vsn1 = heap_new(VisualShaderNodeInput);
		CHECK(vsn1.is_valid());
		vs->add_node(VisualShader::TYPE_COLLIDE, vsn1, Vector2(0, 0), 3);
		CHECK(vs->get_node_position(VisualShader::TYPE_COLLIDE, 3) == Vector2(0, 0));
		vs->set_node_position(VisualShader::TYPE_COLLIDE, 3, Vector2(1, 1));
		CHECK(vs->get_node_position(VisualShader::TYPE_COLLIDE, 3) == Vector2(1, 1));

		Ref<VisualShaderNode> vsn2 = heap_new(VisualShaderNodeInput);
		CHECK(vsn2.is_valid());
		vs->add_node(VisualShader::TYPE_FOG, vsn2, Vector2(1, 2), 4);
		CHECK(vs->get_node_position(VisualShader::TYPE_FOG, 4) == Vector2(1, 2));
		vs->set_node_position(VisualShader::TYPE_FOG, 4, Vector2(2, 2));
		CHECK(vs->get_node_position(VisualShader::TYPE_FOG, 4) == Vector2(2, 2));
	}

	SUBCASE("Testing VisualShaderNode ID") {
		Ref<VisualShader> vs = heap_new(VisualShader);
		CHECK(vs.is_valid());

		for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
			Ref<VisualShaderNode> vsn = heap_new(VisualShaderNodeInput);
			CHECK(vsn.is_valid());
			vs->add_node(VisualShader::Type(i), vsn, Vector2(1, 10), i + 2);
			CHECK(vs->get_valid_node_id(VisualShader::Type(i)) - 1 == i + 2);
		}
	}

	SUBCASE("Testing remove and replace VisualShaderNode") {
		Ref<VisualShader> vs = heap_new(VisualShader);
		CHECK(vs.is_valid());

		MUTE_ERROR_PRINTING;

		for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
			Ref<VisualShaderNode> vsn = heap_new(VisualShaderNodeInput);
			CHECK(vsn.is_valid());
			vs->add_node(VisualShader::Type(i), vsn, Vector2(1, 10), i + 2);
			CHECK(vs->get_node(VisualShader::Type(i), i + 2) == vsn);
			vs->remove_node(VisualShader::Type(i), i + 2);
			CHECK_FALSE(vs->get_node(VisualShader::Type(i), i + 2) == vsn);
		}

		UNMUTE_ERROR_PRINTING;
	}
}

TEST_CASE("[Stage][VisualShader] Testing Varyings") {
	Ref<VisualShader> vs = heap_new(VisualShader);

	vs->add_varying("Test1", VisualShader::VARYING_MODE_FRAG_TO_LIGHT, VisualShader::VARYING_TYPE_TRANSFORM);
	CHECK(vs->has_varying("Test1") == true);

	vs->add_varying("Test2", VisualShader::VARYING_MODE_VERTEX_TO_FRAG_LIGHT, VisualShader::VARYING_TYPE_VECTOR_2D);
	CHECK(vs->has_varying("Test2"));

	CHECK_FALSE(vs->has_varying("Does_not_exits"));
	MUTE_ERROR_PRINTING;
	vs->add_varying("Test3", VisualShader::VARYING_MODE_MAX, VisualShader::VARYING_TYPE_INT);
	CHECK_FALSE(vs->has_varying("Test3"));

	vs->add_varying("Test4", VisualShader::VARYING_MODE_FRAG_TO_LIGHT, VisualShader::VARYING_TYPE_MAX);
	CHECK_FALSE(vs->has_varying("Test4"));
	UNMUTE_ERROR_PRINTING;
}

// The base class answers for a node with no shape, so a node type that forgets one shows nothing.
TEST_CASE("[Stage][VisualShader] Every kind of node has a caption") {
	LocalVector<StringName> kinds;
	ClassRegistry::get_inheriters_from_class("VisualShaderNode", kinds);
	for (const StringName &kind : kinds) {
		// The particle output names itself after the stage it sits in. A custom node takes its
		// name from a script.
		if (!ClassRegistry::can_instantiate(kind) || kind == "VisualShaderNodeParticleOutput" || kind == "VisualShaderNodeCustom") {
			continue;
		}
		const Ref<VisualShaderNode> node(Object::cast_to<VisualShaderNode>(ClassRegistry::instantiate(kind)));
		CHECK_MESSAGE(!node->get_caption().is_empty(), String(kind));
	}
}

TEST_CASE("[Stage][VisualShader] Ports follow the node's settings") {
	// The parts of an expanded vector output are scalars.
	const Ref<VisualShaderNodeColorConstant> color = heap_new(VisualShaderNodeColorConstant);
	CHECK(color->get_output_port_type(0) == VisualShaderNode::PORT_TYPE_VECTOR_4D);
	CHECK(color->get_output_port_type(1) == VisualShaderNode::PORT_TYPE_SCALAR);

	const Ref<VisualShaderNodeStep> step = heap_new(VisualShaderNodeStep);
	step->set_op_type(VisualShaderNodeStep::OP_TYPE_VECTOR_2D_SCALAR);
	CHECK(step->get_input_port_type(0) == VisualShaderNode::PORT_TYPE_SCALAR);
	CHECK(step->get_input_port_type(1) == VisualShaderNode::PORT_TYPE_VECTOR_2D);
	CHECK(step->get_input_port_default_value(0) == Variant(0.0));
	CHECK(step->get_input_port_default_value(1) == Variant(Vector2()));
}

TEST_CASE("[Stage][VisualShader] Loops, missing frames and changed varyings stay safe") {
	Ref<VisualShader> vs = heap_new(VisualShader);
	const VisualShader::Type type = VisualShader::TYPE_FRAGMENT;
	vs->add_node(type, heap_new(VisualShaderNodeFloatOp), Vector2(), 2);
	vs->add_node(type, heap_new(VisualShaderNodeFloatOp), Vector2(), 3);
	CHECK(vs->connect_nodes(type, 2, 0, 3, 0) == OK);

	MUTE_ERROR_PRINTING;
	CHECK(vs->connect_nodes(type, 3, 0, 2, 0) == ERR_INVALID_PARAMETER);
	CHECK(vs->connect_nodes(type, 2, 0, 2, 1) == ERR_INVALID_PARAMETER);
	vs->connect_nodes_forced(type, 3, 0, 2, 0);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(vs->is_node_connection(type, 3, 0, 2, 0));

	const int node_count = vs->get_node_list(type).size();
	vs->detach_node_from_frame(type, 2);
	CHECK(vs->get_node_list(type).size() == node_count);

	vs->add_varying("Level", VisualShader::VARYING_MODE_VERTEX_TO_FRAG_LIGHT, VisualShader::VARYING_TYPE_FLOAT);
	vs->set_varying_type("Level", VisualShader::VARYING_TYPE_INT);
	vs->set_varying_mode("Level", VisualShader::VARYING_MODE_FRAG_TO_LIGHT);
	CHECK(vs->get_varying_by_index(0)->type == VisualShader::VARYING_TYPE_INT);
	CHECK(vs->get_varying_by_index(0)->mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT);
}

} // namespace TestVisualShader
