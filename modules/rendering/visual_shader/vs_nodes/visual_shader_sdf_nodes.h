/**************************************************************************/
/*  visual_shader_sdf_nodes.h                                             */

#pragma once

#include "../visual_shader.h"

class VisualShaderNodeSDFToScreenUV : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeSDFToScreenUV, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_CANVAS_ITEM; }
};

class VisualShaderNodeScreenUVToSDF : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeScreenUVToSDF, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_CANVAS_ITEM; }
};

class VisualShaderNodeTextureSDF : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTextureSDF, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_CANVAS_ITEM; }
};

class VisualShaderNodeTextureSDFNormal : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTextureSDFNormal, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_CANVAS_ITEM; }
};

class VisualShaderNodeSDFRaymarch : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeSDFRaymarch, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_CANVAS_ITEM; }

	VisualShaderNodeSDFRaymarch();
};
