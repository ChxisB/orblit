/**************************************************************************/
/*  visual_shader_sdf_nodes.cpp                                           */

#include "visual_shader_sdf_nodes.h"

// VisualShaderNodeSDFToScreenUV

VisualShaderNode::Shape VisualShaderNodeSDFToScreenUV::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "sdf_pos" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "" } };
	return { "SDFToScreenUV", INPUTS, OUTPUTS };
}

String VisualShaderNodeSDFToScreenUV::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "		" + in_output_vars[0] + " = sdf_to_screen_uv(" + (in_input_vars[0].is_empty() ? "vec2(0.0)" : in_input_vars[0]) + ");\n";
}

// VisualShaderNodeScreenUVToSDF

VisualShaderNode::Shape VisualShaderNodeScreenUVToSDF::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "uv" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "" } };
	return { "ScreenUVToSDF", INPUTS, OUTPUTS };
}

bool VisualShaderNodeScreenUVToSDF::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	if (in_port_arg == 0) {
		return true;
	}
	return false;
}

String VisualShaderNodeScreenUVToSDF::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "		" + in_output_vars[0] + " = screen_uv_to_sdf(" + (in_input_vars[0].is_empty() ? "SCREEN_UV" : in_input_vars[0]) + ");\n";
}

// VisualShaderNodeTextureSDF

VisualShaderNode::Shape VisualShaderNodeTextureSDF::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "sdf_pos" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "" } };
	return { "TextureSDF", INPUTS, OUTPUTS };
}

String VisualShaderNodeTextureSDF::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "		" + in_output_vars[0] + " = texture_sdf(" + (in_input_vars[0].is_empty() ? "vec2(0.0)" : in_input_vars[0]) + ");\n";
}

// VisualShaderNodeTextureSDFNormal

VisualShaderNode::Shape VisualShaderNodeTextureSDFNormal::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "sdf_pos" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_VECTOR_2D, "" } };
	return { "TextureSDFNormal", INPUTS, OUTPUTS };
}

String VisualShaderNodeTextureSDFNormal::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "		" + in_output_vars[0] + " = texture_sdf_normal(" + (in_input_vars[0].is_empty() ? "vec2(0.0)" : in_input_vars[0]) + ");\n";
}

// VisualShaderNodeSDFRaymarch

VisualShaderNode::Shape VisualShaderNodeSDFRaymarch::get_shape() const {
	static constexpr FixedPort INPUTS[] = { { PORT_TYPE_VECTOR_2D, "from_pos" }, { PORT_TYPE_VECTOR_2D, "to_pos" } };
	static constexpr FixedPort OUTPUTS[] = { { PORT_TYPE_SCALAR, "distance" }, { PORT_TYPE_BOOLEAN, "hit" }, { PORT_TYPE_VECTOR_2D, "end_pos" } };
	return { "SDFRaymarch", INPUTS, OUTPUTS };
}

String VisualShaderNodeSDFRaymarch::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;

	code += "		{\n";

	if (in_input_vars[0].is_empty()) {
		code += "				vec2 __from_pos = vec2(0.0f);\n";
	} else {
		code += "				vec2 __from_pos = " + in_input_vars[0] + ";\n";
	}

	if (in_input_vars[1].is_empty()) {
		code += "				vec2 __to_pos = vec2(0.0f);\n";
	} else {
		code += "				vec2 __to_pos = " + in_input_vars[1] + ";\n";
	}

	code += "\n				vec2 __at = __from_pos;\n";
	code += "				float __max_dist = distance(__from_pos, __to_pos);\n";
	code += "				vec2 __dir = normalize(__to_pos - __from_pos);\n\n";

	code += "				float __accum = 0.0f;\n";
	code += "				while(__accum < __max_dist) {\n";
	code += "						float __d = texture_sdf(__at);\n";
	code += "						__accum += __d;\n";
	code += "						if (__d < 0.01f) {\n";
	code += "								break;\n";
	code += "						}\n";
	code += "						__at += __d * __dir;\n";
	code += "				}\n";

	code += "				float __dist = min(__max_dist, __accum);\n";
	code += "				" + in_output_vars[0] + " = __dist;\n";
	code += "				" + in_output_vars[1] + " = __accum < __max_dist;\n";
	code += "				" + in_output_vars[2] + " = __from_pos + __dir * __dist;\n";

	code += "		}\n";

	return code;
}

VisualShaderNodeSDFRaymarch::VisualShaderNodeSDFRaymarch() {
	simple_decl = false;
}
