/**************************************************************************/
/*  test_visual_shader_nodes.cpp                                          */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_visual_shader_nodes)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_VISUAL_SHADER_ENABLED

#include "modules/rendering/visual_shader/visual_shader.h"
#include "modules/rendering/visual_shader/vs_nodes/visual_shader_nodes.h"

namespace TestVisualShaderNodes {

typedef VisualShaderNode Node;

TEST_CASE("[VisualShaderNode] Port types map to shader text, zero values and icons") {
	CHECK(Node::get_port_type_shader_string(Node::PORT_TYPE_SCALAR) == "float");
	CHECK(Node::get_port_type_shader_string(Node::PORT_TYPE_TRANSFORM) == "mat4");
	CHECK(Node::get_port_type_shader_string(Node::PORT_TYPE_SAMPLER) == "sampler2D");
	CHECK(Node::get_port_type_default_value_shader_string(Node::PORT_TYPE_SCALAR_UINT) == "0u");
	CHECK(Node::get_port_type_default_value_shader_string(Node::PORT_TYPE_VECTOR_2D) == "vec2(0.0)");
	CHECK(Node::get_port_type_default_value_shader_string(Node::PORT_TYPE_BOOLEAN) == "false");
	// A sampler has no literal, so it falls back to the scalar zero.
	CHECK(Node::get_port_type_default_value_shader_string(Node::PORT_TYPE_SAMPLER) == "0.0");
	CHECK(String(Node::get_port_type_icon_name(Node::PORT_TYPE_SAMPLER)) == "ImageTexture");

	MUTE_ERROR_PRINTING;
	CHECK(Node::get_port_type_shader_string(Node::PORT_TYPE_MAX) == "");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[VisualShaderNode] Default values follow the port type") {
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_SCALAR) == Variant(0.0));
	// A variant has no unsigned type, so uint reads as an int.
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_SCALAR_UINT) == Variant(0));
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_VECTOR_3D) == Variant(Vector3()));
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_BOOLEAN) == Variant(false));
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_TRANSFORM) == Variant(Transform3D()));
	CHECK(Node::get_port_type_default_value_variant(Node::PORT_TYPE_SAMPLER).get_type() == Variant::NIL);
}

TEST_CASE("[VisualShaderNode] A group node keeps its port ids in order as ports change") {
	Ref<VisualShaderNodeExpression> group = heap_new(VisualShaderNodeExpression);
	group->add_input_port(0, Node::PORT_TYPE_VECTOR_3D, "a");
	group->add_input_port(1, Node::PORT_TYPE_SCALAR, "b");
	CHECK(group->get_inputs() == "0,4,a;1,0,b;");

	// A new port inserted at the front pushes the others down.
	group->add_input_port(0, Node::PORT_TYPE_BOOLEAN, "c");
	CHECK(group->get_inputs() == "0,6,c;1,4,a;2,0,b;");
	CHECK(group->get_input_port_name(1) == "a");

	group->remove_input_port(1);
	CHECK(group->get_inputs() == "0,6,c;1,0,b;");

	group->set_input_port_type(1, Node::PORT_TYPE_SCALAR_INT);
	group->set_input_port_name(0, "d");
	CHECK(group->get_inputs() == "0,6,d;1,1,b;");
	CHECK(group->get_input_port_type(1) == Node::PORT_TYPE_SCALAR_INT);
	CHECK(group->get_input_port_name(0) == "d");

	group->add_output_port(0, Node::PORT_TYPE_VECTOR_4D, "out");
	CHECK(group->get_outputs() == "0,5,out;");
	group->set_output_port_name(0, "result");
	group->set_output_port_type(0, Node::PORT_TYPE_TRANSFORM);
	CHECK(group->get_outputs() == "0,7,result;");
	group->remove_output_port(0);
	CHECK(group->get_output_port_count() == 0);
}

TEST_CASE("[VisualShaderNode] A group node refuses bad port names and bad types") {
	Ref<VisualShaderNodeExpression> group = heap_new(VisualShaderNodeExpression);
	group->add_input_port(0, Node::PORT_TYPE_SCALAR, "a");

	MUTE_ERROR_PRINTING;
	group->add_input_port(1, Node::PORT_TYPE_SCALAR, "1bad");
	group->add_input_port(1, Node::PORT_TYPE_SCALAR, "a");
	group->add_input_port(1, Node::PORT_TYPE_MAX, "b");
	group->set_input_port_type(0, -1);
	group->set_input_port_name(7, "z");
	UNMUTE_ERROR_PRINTING;
	CHECK(group->get_inputs() == "0,0,a;");
}

TEST_CASE("[VisualShaderNode] Port text is read back with its stored ids") {
	Ref<VisualShaderNodeExpression> group = heap_new(VisualShaderNodeExpression);
	group->set_inputs("5,1,a;2,3,b");
	CHECK(group->get_input_port_count() == 2);
	CHECK(group->get_input_port_name(5) == "a");
	CHECK(group->get_input_port_type(2) == Node::PORT_TYPE_VECTOR_2D);

	// A malformed entry stops the read. The entries before it stay.
	MUTE_ERROR_PRINTING;
	Ref<VisualShaderNodeExpression> broken = heap_new(VisualShaderNodeExpression);
	broken->set_outputs("0,1,a;1,2;");
	UNMUTE_ERROR_PRINTING;
	CHECK(broken->get_output_port_count() == 1);
	CHECK(broken->get_output_port_name(0) == "a");
}

TEST_CASE("[VisualShaderNode] An expression swaps whole port names for the generated variables") {
	Ref<VisualShaderNodeExpression> expression = heap_new(VisualShaderNodeExpression);
	expression->add_input_port(0, Node::PORT_TYPE_VECTOR_3D, "a");
	expression->add_input_port(1, Node::PORT_TYPE_SCALAR, "bb");
	expression->add_output_port(0, Node::PORT_TYPE_VECTOR_3D, "o");
	expression->add_output_port(1, Node::PORT_TYPE_SCALAR, "p");
	expression->add_output_port(2, Node::PORT_TYPE_BOOLEAN, "q");
	expression->add_output_port(3, Node::PORT_TYPE_SAMPLER, "r");
	expression->set_expression("abb = a; bb = o; xo = o + a;");

	const String inputs[2] = { "IV0", "iv_one" };
	const String outputs[4] = { "OV0", "ov_one", "ov_two", "ov_three" };
	const String code = expression->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 2, inputs, outputs, false);

	// Outputs are zeroed first. The sampler output has no zero to write.
	CHECK(code == "	OV0 = vec3(0.0, 0.0, 0.0);\n	ov_one = 0.0;\n	ov_two = false;\n	{\n		abb = IV0; iv_one = OV0; xo = OV0 + IV0;\n	}\n");
}

TEST_CASE("[VisualShaderNode] A varying node maps its type to shader text and ports") {
	Ref<VisualShaderNodeVaryingGetter> getter = heap_new(VisualShaderNodeVaryingGetter);
	getter->set_varying_type(VisualShader::VARYING_TYPE_VECTOR_3D);
	CHECK(getter->get_output_port_type(0) == Node::PORT_TYPE_VECTOR_3D);
	// The extra ports of a vector are its scalar parts.
	CHECK(getter->get_output_port_type(1) == Node::PORT_TYPE_SCALAR);

	getter->set_varying_type(VisualShader::VARYING_TYPE_UINT);
	CHECK(getter->get_output_port_type(1) == Node::PORT_TYPE_SCALAR_UINT);

	const String no_inputs[1];
	const String outputs[1] = { "out0" };
	CHECK(getter->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, false) == "	out0 = 0u;\n");
	getter->set_varying_name("glow");
	CHECK(getter->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, false) == "	out0 = var_glow;\n");
	// The preview cannot read a varying, so it shows the zero.
	CHECK(getter->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, true) == "	out0 = 0u;\n");
}

TEST_CASE("[VisualShaderNode] A parameter reference follows the type of the parameter it names") {
	const RID shader_rid = RID::from_uint64(0x7357);
	VisualShaderNodeParameterRef::clear_parameters(shader_rid);
	VisualShaderNodeParameterRef::add_parameter(shader_rid, "flag", VisualShaderNodeParameterRef::PARAMETER_TYPE_BOOLEAN);
	VisualShaderNodeParameterRef::add_parameter(shader_rid, "tint", VisualShaderNodeParameterRef::PARAMETER_TYPE_COLOR);

	Ref<VisualShaderNodeParameterRef> reference = heap_new(VisualShaderNodeParameterRef);
	reference->set_shader_rid(shader_rid);
	CHECK(VisualShaderNodeParameterRef::has_parameter(shader_rid, "tint"));
	// The picker lists a boolean as a scalar.
	CHECK(reference->get_port_type_by_index(0) == Node::PORT_TYPE_SCALAR);
	CHECK(reference->get_port_type_by_index(1) == Node::PORT_TYPE_VECTOR_3D);
	CHECK(reference->get_port_type_by_index(2) == Node::PORT_TYPE_SCALAR);

	reference->set_parameter_name("flag");
	CHECK(reference->get_output_port_count() == 1);
	CHECK(reference->get_output_port_type(0) == Node::PORT_TYPE_BOOLEAN);

	reference->set_parameter_name("tint");
	CHECK(reference->get_output_port_count() == 2);
	CHECK(reference->get_output_port_name(0) == "rgb");
	CHECK(reference->get_output_port_name(1) == "alpha");
	CHECK(reference->get_output_port_type(1) == Node::PORT_TYPE_SCALAR);

	const String no_inputs[1];
	const String outputs[2] = { "o0", "o1" };
	CHECK(reference->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, false) == "	o0 = tint.rgb;\n	o1 = tint.a;\n");
}

TEST_CASE("[VisualShaderNode] The output node lists the ports of its function and groups them") {
	Ref<VisualShader> shader = heap_new(VisualShader);
	Ref<VisualShaderNodeOutput> output = shader->get_node(VisualShader::TYPE_FRAGMENT, ShaderGraph::NODE_ID_OUTPUT);
	REQUIRE(output.is_valid());
	CHECK(output->get_input_port_count() == 26);
	CHECK(output->get_input_port_name(0) == "Albedo");
	CHECK(output->get_input_port_type(0) == Node::PORT_TYPE_VECTOR_3D);
	CHECK(output->get_input_port_name(99) == "");
	CHECK(output->is_port_separator(6));
	CHECK_FALSE(output->is_port_separator(7));

	const String inputs[26] = { "", "col", "", "met" };
	const String no_outputs[1];
	CHECK(output->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 0, inputs, no_outputs, false) == "	ALPHA = col;\n	ROUGHNESS = met;\n");
}

TEST_CASE("[VisualShaderNode] An input node answers by name, and groups see only global built-ins") {
	Ref<VisualShaderNodeInput> input = heap_new(VisualShaderNodeInput);
	input->set_shader_mode(Shader::MODE_SPATIAL);
	input->set_shader_type(VisualShader::TYPE_FRAGMENT);
	input->set_input_name("uv");
	CHECK(input->get_input_real_name() == "UV");
	CHECK(input->get_output_port_type(0) == Node::PORT_TYPE_VECTOR_2D);
	CHECK(input->is_output_port_expandable(0));
	CHECK_FALSE(input->is_output_port_expandable(1));

	const String no_inputs[1];
	const String outputs[1] = { "out0" };
	CHECK(input->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, false) == "	out0 = UV;\n");

	// A name that is not in the table reads as a scalar zero.
	input->set_input_name("nothing");
	CHECK(input->get_input_real_name() == "");
	CHECK(input->get_output_port_type(0) == Node::PORT_TYPE_SCALAR);
	CHECK(input->generate_code(Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, 1, no_inputs, outputs, false) == "	out0 = 0.0;\n");

	input->set_shader_type(VisualShader::TYPE_MAX);
	CHECK(input->get_input_index_count() == 3);
	CHECK(input->get_input_index_name(2) == "time");
}

} // namespace TestVisualShaderNodes

#endif // MODULE_VISUAL_SHADER_ENABLED
