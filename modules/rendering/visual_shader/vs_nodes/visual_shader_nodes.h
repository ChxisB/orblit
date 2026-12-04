/**************************************************************************/
/*  visual_shader_nodes.h                                                 */

#pragma once

#include "../visual_shader.h"

#include "scene/resources/curve_texture.h"

class Cubemap;
class Texture2DArray;

class VisualShaderNodeVectorBase : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeVectorBase, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_VECTOR_3D;

protected:
	static void register_members();

public:
	virtual PortType get_input_port_type(int in_port_arg) const override;

	virtual PortType get_output_port_type(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override = 0;

	virtual void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_VECTOR; }
};

DECLARE_VARIANT_ENUM(VisualShaderNodeVectorBase::OpType)

class VisualShaderNodeConstant : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeConstant, VisualShaderNode);

public:
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override = 0;

	virtual Category get_category() const override { return CATEGORY_INPUT; }
};

class VisualShaderNodeFloatConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeFloatConstant, VisualShaderNodeConstant);
	float constant = 0.0f;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(float in_constant);
	float get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeIntConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeIntConstant, VisualShaderNodeConstant);
	int constant = 0;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(int in_constant);
	int get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeUIntConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeUIntConstant, VisualShaderNodeConstant);
	int constant = 0;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(int in_constant);
	int get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeBooleanConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeBooleanConstant, VisualShaderNodeConstant);
	bool constant = false;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(bool in_constant);
	bool get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeColorConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeColorConstant, VisualShaderNodeConstant);
	Color constant = Color(1, 1, 1, 1);

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(const Color &in_constant);
	Color get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec2Constant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeVec2Constant, VisualShaderNodeConstant);
	Vector2 constant;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(const Vector2 &in_constant);
	Vector2 get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec3Constant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeVec3Constant, VisualShaderNodeConstant);
	Vector3 constant;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(const Vector3 &in_constant);
	Vector3 get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec4Constant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeVec4Constant, VisualShaderNodeConstant);
	Quaternion constant;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(const Quaternion &in_constant);
	Quaternion get_constant() const;

	void _set_constant_v4(const Vector4 &in_constant);
	Vector4 _get_constant_v4() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeTransformConstant : public VisualShaderNodeConstant {
	ORBLIT_CLASS(VisualShaderNodeTransformConstant, VisualShaderNodeConstant);
	Transform3D constant;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_constant(const Transform3D &in_constant);
	Transform3D get_constant() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeTexture : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTexture, VisualShaderNode);
	Ref<Texture2D> texture;

public:
	enum Source {
		SOURCE_TEXTURE,
		SOURCE_SCREEN,
		SOURCE_2D_TEXTURE,
		SOURCE_2D_NORMAL,
		SOURCE_DEPTH,
		SOURCE_PORT,
		SOURCE_3D_NORMAL,
		SOURCE_ROUGHNESS,
		SOURCE_MAX,
	};

	enum TextureType {
		TYPE_DATA,
		TYPE_COLOR,
		TYPE_NORMAL_MAP,
		TYPE_MAX,
	};

private:
	Source source = SOURCE_TEXTURE;
	TextureType texture_type = TYPE_DATA;

	[[nodiscard]] bool _reads_scene_buffer() const;
	[[nodiscard]] bool _is_source_readable(Shader::Mode in_mode, VisualShader::Type in_type_arg) const;
	[[nodiscard]] String _get_uniform_hint() const;
	[[nodiscard]] String _get_sampler(VisualShader::Type in_type_arg, int in_id_arg, const String &in_port_sampler) const;
	[[nodiscard]] String _assign_scene_buffer(const String &in_output_var, const String &in_read) const;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_source(Source in_source);
	Source get_source() const;

	void set_texture(Ref<Texture2D> in_texture);
	Ref<Texture2D> get_texture() const;

	void set_texture_type(TextureType in_texture_type);
	TextureType get_texture_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
};

DECLARE_VARIANT_ENUM(VisualShaderNodeTexture::TextureType)
DECLARE_VARIANT_ENUM(VisualShaderNodeTexture::Source)

class VisualShaderNodeCurveTexture : public VisualShaderNodeResizableBase {
	ORBLIT_CLASS(VisualShaderNodeCurveTexture, VisualShaderNodeResizableBase);
	Ref<CurveTexture> texture;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_texture(Ref<CurveTexture> in_texture);
	Ref<CurveTexture> get_texture() const;

	virtual Vector<StringName> get_editable_properties() const override;
	virtual bool is_use_prop_slots() const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeCurveTexture();
};

class VisualShaderNodeCurveXYZTexture : public VisualShaderNodeResizableBase {
	ORBLIT_CLASS(VisualShaderNodeCurveXYZTexture, VisualShaderNodeResizableBase);
	Ref<CurveXYZTexture> texture;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_texture(Ref<CurveXYZTexture> in_texture);
	Ref<CurveXYZTexture> get_texture() const;

	virtual Vector<StringName> get_editable_properties() const override;
	virtual bool is_use_prop_slots() const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeCurveXYZTexture();
};

class VisualShaderNodeSample3D : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeSample3D, VisualShaderNode);

public:
	enum Source {
		SOURCE_TEXTURE,
		SOURCE_PORT,
		SOURCE_MAX,
	};

protected:
	Source source = SOURCE_TEXTURE;

	static void register_members();

public:
	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_source(Source in_source);
	Source get_source() const;

	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeSample3D();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeSample3D::Source)

class VisualShaderNodeTexture2DArray : public VisualShaderNodeSample3D {
	ORBLIT_CLASS(VisualShaderNodeTexture2DArray, VisualShaderNodeSample3D);
	Ref<TextureLayered> texture_array;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual String get_input_port_name(int in_port_arg) const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;

	void set_texture_array(Ref<TextureLayered> in_texture_array);
	Ref<TextureLayered> get_texture_array() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeTexture3D : public VisualShaderNodeSample3D {
	ORBLIT_CLASS(VisualShaderNodeTexture3D, VisualShaderNodeSample3D);
	Ref<Texture3D> texture;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual String get_input_port_name(int in_port_arg) const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;

	void set_texture(Ref<Texture3D> in_texture);
	Ref<Texture3D> get_texture() const;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeCubemap : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeCubemap, VisualShaderNode);
	Ref<TextureLayered> cube_map;

public:
	enum Source {
		SOURCE_TEXTURE,
		SOURCE_PORT,
		SOURCE_MAX,
	};

	enum TextureType {
		TYPE_DATA,
		TYPE_COLOR,
		TYPE_NORMAL_MAP,
		TYPE_MAX,
	};

private:
	Source source = SOURCE_TEXTURE;
	TextureType texture_type = TYPE_DATA;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_source(Source in_source);
	Source get_source() const;

	void set_cube_map(Ref<TextureLayered> in_cube_map);
	Ref<TextureLayered> get_cube_map() const;

	void set_texture_type(TextureType in_texture_type);
	TextureType get_texture_type() const;

	virtual Vector<StringName> get_editable_properties() const override;
	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeCubemap();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeCubemap::TextureType)
DECLARE_VARIANT_ENUM(VisualShaderNodeCubemap::Source)

class VisualShaderNodeLinearSceneDepth : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeLinearSceneDepth, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeLinearSceneDepth();
};

class VisualShaderNodeWorldPositionFromDepth : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeWorldPositionFromDepth, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeWorldPositionFromDepth();
};

class VisualShaderNodeScreenNormalWorldSpace : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeScreenNormalWorldSpace, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeScreenNormalWorldSpace();
};

class VisualShaderNodeFloatOp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeFloatOp, VisualShaderNode);

public:
	enum Operator {
		OP_ADD,
		OP_SUB,
		OP_MUL,
		OP_DIV,
		OP_MOD,
		OP_POW,
		OP_MAX,
		OP_MIN,
		OP_ATAN2,
		OP_STEP,
		OP_ENUM_SIZE,
	};

protected:
	Operator op = OP_ADD;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeFloatOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeFloatOp::Operator)

class VisualShaderNodeIntOp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeIntOp, VisualShaderNode);

public:
	enum Operator {
		OP_ADD,
		OP_SUB,
		OP_MUL,
		OP_DIV,
		OP_MOD,
		OP_MAX,
		OP_MIN,
		OP_BITWISE_AND,
		OP_BITWISE_OR,
		OP_BITWISE_XOR,
		OP_BITWISE_LEFT_SHIFT,
		OP_BITWISE_RIGHT_SHIFT,
		OP_ENUM_SIZE,
	};

protected:
	Operator op = OP_ADD;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeIntOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeIntOp::Operator)

class VisualShaderNodeUIntOp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeUIntOp, VisualShaderNode);

public:
	enum Operator {
		OP_ADD,
		OP_SUB,
		OP_MUL,
		OP_DIV,
		OP_MOD,
		OP_MAX,
		OP_MIN,
		OP_BITWISE_AND,
		OP_BITWISE_OR,
		OP_BITWISE_XOR,
		OP_BITWISE_LEFT_SHIFT,
		OP_BITWISE_RIGHT_SHIFT,
		OP_ENUM_SIZE,
	};

protected:
	Operator op = OP_ADD;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeUIntOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeUIntOp::Operator)

class VisualShaderNodeVectorOp : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorOp, VisualShaderNodeVectorBase);

public:
	enum Operator {
		OP_ADD,
		OP_SUB,
		OP_MUL,
		OP_DIV,
		OP_MOD,
		OP_POW,
		OP_MAX,
		OP_MIN,
		OP_CROSS,
		OP_ATAN2,
		OP_REFLECT,
		OP_STEP,
		OP_ENUM_SIZE,
	};

protected:
	Operator op = OP_ADD;

	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual void set_op_type(OpType in_op_type) override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;
	String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	VisualShaderNodeVectorOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeVectorOp::Operator)

class VisualShaderNodeColorOp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeColorOp, VisualShaderNode);

public:
	enum Operator {
		OP_SCREEN,
		OP_DIFFERENCE,
		OP_DARKEN,
		OP_LIGHTEN,
		OP_OVERLAY,
		OP_DODGE,
		OP_BURN,
		OP_SOFT_LIGHT,
		OP_HARD_LIGHT,
		OP_MAX,
	};

protected:
	Operator op = OP_SCREEN;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_COLOR; }

	VisualShaderNodeColorOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeColorOp::Operator)

class VisualShaderNodeTransformOp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTransformOp, VisualShaderNode);

public:
	enum Operator {
		OP_AxB,
		OP_BxA,
		OP_AxB_COMP,
		OP_BxA_COMP,
		OP_ADD,
		OP_A_MINUS_B,
		OP_B_MINUS_A,
		OP_A_DIV_B,
		OP_B_DIV_A,
		OP_MAX,
	};

protected:
	Operator op = OP_AxB;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeTransformOp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeTransformOp::Operator)

class VisualShaderNodeTransformVecMult : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTransformVecMult, VisualShaderNode);

public:
	enum Operator {
		OP_AxB,
		OP_BxA,
		OP_3x3_AxB,
		OP_3x3_BxA,
		OP_MAX,
	};

protected:
	Operator op = OP_AxB;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_operator(Operator in_op);
	Operator get_operator() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeTransformVecMult();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeTransformVecMult::Operator)

class VisualShaderNodeFloatFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeFloatFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_SIN,
		FUNC_COS,
		FUNC_TAN,
		FUNC_ASIN,
		FUNC_ACOS,
		FUNC_ATAN,
		FUNC_SINH,
		FUNC_COSH,
		FUNC_TANH,
		FUNC_LOG,
		FUNC_EXP,
		FUNC_SQRT,
		FUNC_ABS,
		FUNC_SIGN,
		FUNC_FLOOR,
		FUNC_ROUND,
		FUNC_CEIL,
		FUNC_FRACT,
		FUNC_SATURATE,
		FUNC_NEGATE,
		FUNC_ACOSH,
		FUNC_ASINH,
		FUNC_ATANH,
		FUNC_DEGREES,
		FUNC_EXP2,
		FUNC_INVERSE_SQRT,
		FUNC_LOG2,
		FUNC_RADIANS,
		FUNC_RECIPROCAL,
		FUNC_ROUNDEVEN,
		FUNC_TRUNC,
		FUNC_ONEMINUS,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_SIGN;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeFloatFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeFloatFunc::Function)

class VisualShaderNodeIntFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeIntFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_ABS,
		FUNC_NEGATE,
		FUNC_SIGN,
		FUNC_BITWISE_NOT,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_SIGN;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeIntFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeIntFunc::Function)

class VisualShaderNodeUIntFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeUIntFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_NEGATE,
		FUNC_BITWISE_NOT,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_NEGATE;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_SCALAR; }

	VisualShaderNodeUIntFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeUIntFunc::Function)

class VisualShaderNodeVectorFunc : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorFunc, VisualShaderNodeVectorBase);

	void _update_default_input_values();

public:
	enum Function {
		FUNC_NORMALIZE,
		FUNC_SATURATE,
		FUNC_NEGATE,
		FUNC_RECIPROCAL,
		FUNC_ABS,
		FUNC_ACOS,
		FUNC_ACOSH,
		FUNC_ASIN,
		FUNC_ASINH,
		FUNC_ATAN,
		FUNC_ATANH,
		FUNC_CEIL,
		FUNC_COS,
		FUNC_COSH,
		FUNC_DEGREES,
		FUNC_EXP,
		FUNC_EXP2,
		FUNC_FLOOR,
		FUNC_FRACT,
		FUNC_INVERSE_SQRT,
		FUNC_LOG,
		FUNC_LOG2,
		FUNC_RADIANS,
		FUNC_ROUND,
		FUNC_ROUNDEVEN,
		FUNC_SIGN,
		FUNC_SIN,
		FUNC_SINH,
		FUNC_SQRT,
		FUNC_TAN,
		FUNC_TANH,
		FUNC_TRUNC,
		FUNC_ONEMINUS,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_NORMALIZE;

	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual void set_op_type(OpType in_op_type) override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	VisualShaderNodeVectorFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeVectorFunc::Function)

class VisualShaderNodeColorFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeColorFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_GRAYSCALE,
		FUNC_HSV2RGB,
		FUNC_RGB2HSV,
		FUNC_SEPIA,
		FUNC_LINEAR_TO_SRGB,
		FUNC_SRGB_TO_LINEAR,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_GRAYSCALE;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_COLOR; }

	VisualShaderNodeColorFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeColorFunc::Function)

class VisualShaderNodeTransformFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTransformFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_INVERSE,
		FUNC_TRANSPOSE,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_INVERSE;

	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeTransformFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeTransformFunc::Function)

class VisualShaderNodeUVFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeUVFunc, VisualShaderNode);

public:
	enum Function {
		FUNC_PANNING,
		FUNC_SCALING,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_PANNING;

	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual bool is_show_prop_names() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeUVFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeUVFunc::Function)

class VisualShaderNodeUVPolarCoord : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeUVPolarCoord, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TEXTURES; }

	VisualShaderNodeUVPolarCoord();
};

class VisualShaderNodeDotProduct : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeDotProduct, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_VECTOR; }

	VisualShaderNodeDotProduct();
};

class VisualShaderNodeVectorLen : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorLen, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_op_type(OpType in_op_type) override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeVectorLen();
};

class VisualShaderNodeDeterminant : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeDeterminant, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_VECTOR; }

	VisualShaderNodeDeterminant();
};

class VisualShaderNodeClamp : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeClamp, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_FLOAT,
		OP_TYPE_INT,
		OP_TYPE_UINT,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_FLOAT;
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_FLOAT || op_type == OP_TYPE_INT || op_type == OP_TYPE_UINT) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeClamp();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeClamp::OpType)

class VisualShaderNodeDerivativeFunc : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeDerivativeFunc, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_MAX,
	};

	enum Function {
		FUNC_SUM,
		FUNC_X,
		FUNC_Y,
		FUNC_MAX,
	};

	enum Precision {
		PRECISION_NONE,
		PRECISION_COARSE,
		PRECISION_FINE,
		PRECISION_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;
	Function func = FUNC_SUM;
	Precision precision = PRECISION_NONE;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;
	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	void set_function(Function in_func_arg);
	Function get_function() const;

	void set_precision(Precision in_precision);
	Precision get_precision() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }

	VisualShaderNodeDerivativeFunc();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeDerivativeFunc::OpType)
DECLARE_VARIANT_ENUM(VisualShaderNodeDerivativeFunc::Function)
DECLARE_VARIANT_ENUM(VisualShaderNodeDerivativeFunc::Precision)

class VisualShaderNodeFaceForward : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeFaceForward, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_op_type(OpType in_op_type) override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeFaceForward();
};

class VisualShaderNodeOuterProduct : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeOuterProduct, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeOuterProduct();
};

class VisualShaderNodeStep : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeStep, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_2D_SCALAR,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_3D_SCALAR,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_VECTOR_4D_SCALAR,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual int get_default_input_port(PortType in_type_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_SCALAR) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeStep();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeStep::OpType)

class VisualShaderNodeSmoothStep : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeSmoothStep, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_2D_SCALAR,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_3D_SCALAR,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_VECTOR_4D_SCALAR,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual int get_default_input_port(PortType in_type_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_SCALAR) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeSmoothStep();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeSmoothStep::OpType)

class VisualShaderNodeVectorDistance : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorDistance, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_op_type(OpType in_op_type) override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeVectorDistance();
};

class VisualShaderNodeVectorRefract : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorRefract, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;
	virtual void set_op_type(OpType in_op_type) override;

	VisualShaderNodeVectorRefract();
};

class VisualShaderNodeMix : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeMix, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_2D_SCALAR,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_3D_SCALAR,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_VECTOR_4D_SCALAR,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_SCALAR) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeMix();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeMix::OpType)

class VisualShaderNodeVectorCompose : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorCompose, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_op_type(OpType in_op_type) override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeVectorCompose();
};

class VisualShaderNodeTransformCompose : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTransformCompose, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeTransformCompose();
};

class VisualShaderNodeVectorDecompose : public VisualShaderNodeVectorBase {
	ORBLIT_CLASS(VisualShaderNodeVectorDecompose, VisualShaderNodeVectorBase);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_op_type(OpType in_op_type) override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeVectorDecompose();
};

class VisualShaderNodeTransformDecompose : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeTransformDecompose, VisualShaderNode);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_TRANSFORM; }

	VisualShaderNodeTransformDecompose();
};

class VisualShaderNodeFloatParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeFloatParameter, VisualShaderNodeParameter);

public:
	enum Hint {
		HINT_NONE,
		HINT_RANGE,
		HINT_RANGE_STEP,
		HINT_MAX,
	};

private:
	Hint hint = HINT_NONE;
	float hint_range_min = 0.0f;
	float hint_range_max = 1.0f;
	float hint_range_step = 0.1f;
	bool default_value_enabled = false;
	float default_value = 0.0f;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_hint(Hint in_hint);
	Hint get_hint() const;

	void set_min(float in_value);
	float get_min() const;

	void set_max(float in_value);
	float get_max() const;

	void set_step(float in_value);
	float get_step() const;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(float in_value);
	float get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

DECLARE_VARIANT_ENUM(VisualShaderNodeFloatParameter::Hint)

class VisualShaderNodeIntParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeIntParameter, VisualShaderNodeParameter);

public:
	enum Hint {
		HINT_NONE,
		HINT_RANGE,
		HINT_RANGE_STEP,
		HINT_ENUM,
		HINT_MAX,
	};

private:
	Hint hint = HINT_NONE;
	int hint_range_min = 0;
	int hint_range_max = 100;
	int hint_range_step = 1;
	PackedStringArray hint_enum_names;
	bool default_value_enabled = false;
	int default_value = 0;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_hint(Hint in_hint);
	Hint get_hint() const;

	void set_min(int in_value);
	int get_min() const;

	void set_max(int in_value);
	int get_max() const;

	void set_step(int in_value);
	int get_step() const;

	void set_enum_names(const PackedStringArray &in_names);
	PackedStringArray get_enum_names() const;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(int in_value);
	int get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

DECLARE_VARIANT_ENUM(VisualShaderNodeIntParameter::Hint)

class VisualShaderNodeUIntParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeUIntParameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	int default_value = 0;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(int in_value);
	int get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeBooleanParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeBooleanParameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	bool default_value = false;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(bool in_value);
	bool get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeColorParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeColorParameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	Color default_value = Color(1.0, 1.0, 1.0, 1.0);

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(const Color &in_value);
	Color get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec2Parameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeVec2Parameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	Vector2 default_value;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(const Vector2 &in_value);
	Vector2 get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec3Parameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeVec3Parameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	Vector3 default_value;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(const Vector3 &in_value);
	Vector3 get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeVec4Parameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeVec4Parameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	Vector4 default_value;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(const Vector4 &in_value);
	Vector4 get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeTransformParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeTransformParameter, VisualShaderNodeParameter);

private:
	bool default_value_enabled = false;
	Transform3D default_value = Transform3D(1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0);

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;
	virtual bool is_use_prop_slots() const override;

	void set_default_value_enabled(bool in_enabled);
	bool is_default_value_enabled() const;

	void set_default_value(const Transform3D &in_value);
	Transform3D get_default_value() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;

	virtual Vector<StringName> get_editable_properties() const override;
};

class VisualShaderNodeTextureParameter : public VisualShaderNodeParameter {
	ORBLIT_CLASS(VisualShaderNodeTextureParameter, VisualShaderNodeParameter);

public:
	enum TextureType {
		TYPE_DATA,
		TYPE_COLOR,
		TYPE_NORMAL_MAP,
		TYPE_ANISOTROPY,
		TYPE_MAX,
	};

	enum ColorDefault {
		COLOR_DEFAULT_WHITE,
		COLOR_DEFAULT_BLACK,
		COLOR_DEFAULT_TRANSPARENT,
		COLOR_DEFAULT_MAX,
	};

	enum TextureFilter {
		FILTER_DEFAULT,
		FILTER_NEAREST,
		FILTER_LINEAR,
		FILTER_NEAREST_MIPMAP,
		FILTER_LINEAR_MIPMAP,
		FILTER_NEAREST_MIPMAP_ANISOTROPIC,
		FILTER_LINEAR_MIPMAP_ANISOTROPIC,
		FILTER_MAX,
	};

	enum TextureRepeat {
		REPEAT_DEFAULT,
		REPEAT_ENABLED,
		REPEAT_DISABLED,
		REPEAT_MAX,
	};

	enum TextureSource {
		SOURCE_NONE,
		SOURCE_SCREEN,
		SOURCE_DEPTH,
		SOURCE_NORMAL_ROUGHNESS,
		SOURCE_MAX,
	};

protected:
	TextureType texture_type = TYPE_DATA;
	ColorDefault color_default = COLOR_DEFAULT_WHITE;
	TextureFilter texture_filter = FILTER_DEFAULT;
	TextureRepeat texture_repeat = REPEAT_DEFAULT;
	TextureSource texture_source = SOURCE_NONE;

protected:
	static void register_members();
	[[nodiscard]] String _get_sampler_hints() const;

private:
	[[nodiscard]] String _get_source_clash() const;

public:
	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual HashMap<StringName, String> get_editable_properties_names() const override;
	virtual bool is_show_prop_names() const override;
	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	Vector<StringName> get_editable_properties() const override;

	void set_texture_type(TextureType in_type_arg);
	TextureType get_texture_type() const;

	void set_color_default(ColorDefault in_default);
	ColorDefault get_color_default() const;

	void set_texture_filter(TextureFilter in_filter);
	TextureFilter get_texture_filter() const;

	void set_texture_repeat(TextureRepeat in_repeat);
	TextureRepeat get_texture_repeat() const;

	void set_texture_source(TextureSource in_source);
	TextureSource get_texture_source() const;

	bool is_qualifier_supported(Qualifier in_qual) const override;
	bool is_convertible_to_constant() const override;
};

DECLARE_VARIANT_ENUM(VisualShaderNodeTextureParameter::TextureType)
DECLARE_VARIANT_ENUM(VisualShaderNodeTextureParameter::ColorDefault)
DECLARE_VARIANT_ENUM(VisualShaderNodeTextureParameter::TextureFilter)
DECLARE_VARIANT_ENUM(VisualShaderNodeTextureParameter::TextureRepeat)
DECLARE_VARIANT_ENUM(VisualShaderNodeTextureParameter::TextureSource)

class VisualShaderNodeTexture2DParameter : public VisualShaderNodeTextureParameter {
	ORBLIT_CLASS(VisualShaderNodeTexture2DParameter, VisualShaderNodeTextureParameter);

public:
	virtual String get_caption() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
};

class VisualShaderNodeTextureParameterTriplanar : public VisualShaderNodeTextureParameter {
	ORBLIT_CLASS(VisualShaderNodeTextureParameterTriplanar, VisualShaderNodeTextureParameter);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }
};

class VisualShaderNodeTexture2DArrayParameter : public VisualShaderNodeTextureParameter {
	ORBLIT_CLASS(VisualShaderNodeTexture2DArrayParameter, VisualShaderNodeTextureParameter);

public:
	virtual String get_caption() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
};

class VisualShaderNodeTexture3DParameter : public VisualShaderNodeTextureParameter {
	ORBLIT_CLASS(VisualShaderNodeTexture3DParameter, VisualShaderNodeTextureParameter);

public:
	virtual String get_caption() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
};

class VisualShaderNodeCubemapParameter : public VisualShaderNodeTextureParameter {
	ORBLIT_CLASS(VisualShaderNodeCubemapParameter, VisualShaderNodeTextureParameter);

public:
	virtual String get_caption() const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
};

class VisualShaderNodeIf : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeIf, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_CONDITIONAL; }

	VisualShaderNodeIf();
};

class VisualShaderNodeSwitch : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeSwitch, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_FLOAT,
		OP_TYPE_INT,
		OP_TYPE_UINT,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_BOOLEAN,
		OP_TYPE_TRANSFORM,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_FLOAT;

	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_CONDITIONAL; }

	VisualShaderNodeSwitch();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeSwitch::OpType)

class VisualShaderNodeFresnel : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeFresnel, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;
	virtual bool is_generate_input_var(int in_port_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }

	VisualShaderNodeFresnel();
};

class VisualShaderNodeIs : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeIs, VisualShaderNode);

public:
	enum Function {
		FUNC_IS_INF,
		FUNC_IS_NAN,
		FUNC_MAX,
	};

protected:
	Function func = FUNC_IS_INF;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_function(Function in_func_arg);
	Function get_function() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_CONDITIONAL; }

	VisualShaderNodeIs();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeIs::Function)

class VisualShaderNodeCompare : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeCompare, VisualShaderNode);

public:
	enum ComparisonType {
		CTYPE_SCALAR,
		CTYPE_SCALAR_INT,
		CTYPE_SCALAR_UINT,
		CTYPE_VECTOR_2D,
		CTYPE_VECTOR_3D,
		CTYPE_VECTOR_4D,
		CTYPE_BOOLEAN,
		CTYPE_TRANSFORM,
		CTYPE_MAX,
	};

	enum Function {
		FUNC_EQUAL,
		FUNC_NOT_EQUAL,
		FUNC_GREATER_THAN,
		FUNC_GREATER_THAN_EQUAL,
		FUNC_LESS_THAN,
		FUNC_LESS_THAN_EQUAL,
		FUNC_MAX,
	};

	enum Condition {
		COND_ALL,
		COND_ANY,
		COND_MAX,
	};

protected:
	ComparisonType comparison_type = CTYPE_SCALAR;
	Function func = FUNC_EQUAL;
	Condition condition = COND_ALL;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_comparison_type(ComparisonType in_type_arg);
	ComparisonType get_comparison_type() const;

	void set_function(Function in_func_arg);
	Function get_function() const;

	void set_condition(Condition in_cond);
	Condition get_condition() const;

	virtual Vector<StringName> get_editable_properties() const override;
	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_CONDITIONAL; }

	VisualShaderNodeCompare();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeCompare::ComparisonType)
DECLARE_VARIANT_ENUM(VisualShaderNodeCompare::Function)
DECLARE_VARIANT_ENUM(VisualShaderNodeCompare::Condition)

class VisualShaderNodeMultiplyAdd : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeMultiplyAdd, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_SCALAR) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeMultiplyAdd();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeMultiplyAdd::OpType)

class VisualShaderNodeBillboard : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeBillboard, VisualShaderNode);

public:
	enum BillboardType {
		BILLBOARD_TYPE_DISABLED,
		BILLBOARD_TYPE_ENABLED,
		BILLBOARD_TYPE_FIXED_Y,
		BILLBOARD_TYPE_PARTICLES,
		BILLBOARD_TYPE_MAX,
	};

protected:
	BillboardType billboard_type = BILLBOARD_TYPE_ENABLED;
	bool keep_scale = false;

protected:
	static void register_members();

public:
	Shape get_shape() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_show_prop_names() const override;

	void set_billboard_type(BillboardType in_billboard_type);
	BillboardType get_billboard_type() const;

	void set_keep_scale_enabled(bool in_enabled);
	bool is_keep_scale_enabled() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeBillboard();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeBillboard::BillboardType)

class VisualShaderNodeDistanceFade : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeDistanceFade, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeDistanceFade();
};

class VisualShaderNodeProximityFade : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeProximityFade, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL; }

	VisualShaderNodeProximityFade();
};

class VisualShaderNodeRandomRange : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeRandomRange, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }

	VisualShaderNodeRandomRange();
};

class VisualShaderNodeRemap : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeRemap, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_2D_SCALAR,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_3D_SCALAR,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_VECTOR_4D_SCALAR,
		OP_TYPE_MAX,
	};

protected:
	OpType op_type = OP_TYPE_SCALAR;
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	void set_op_type(OpType in_op_type);
	OpType get_op_type() const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override {
		if (op_type == OP_TYPE_SCALAR) {
			return CATEGORY_SCALAR;
		} else {
			return CATEGORY_VECTOR;
		}
	}

	VisualShaderNodeRemap();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeRemap::OpType)

class VisualShaderNodeRotationByAxis : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeRotationByAxis, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_UTILITY; }

	VisualShaderNodeRotationByAxis();
};

class VisualShaderNodeReroute : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeReroute, VisualShaderNode);

	PortType input_port_type = PORT_TYPE_SCALAR;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool has_output_port_preview(int in_port_arg) const override { return false; }
	virtual bool is_output_port_expandable(int in_port_arg) const override { return false; }

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_SPECIAL; }

	void _set_port_type(PortType in_type_arg);
	PortType get_port_type() const { return input_port_type; }

	VisualShaderNodeReroute();
};
