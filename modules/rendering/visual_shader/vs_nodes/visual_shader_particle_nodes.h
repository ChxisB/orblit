/**************************************************************************/
/*  visual_shader_particle_nodes.h                                        */

#pragma once

#include "../visual_shader.h"

class ImageTexture;
class Mesh;

// Emit nodes

class VisualShaderNodeParticleEmitter : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleEmitter, VisualShaderNode);

protected:
	bool mode_2d = false;
	static void register_members();

public:
	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual void set_mode_2d(bool in_enabled);
	bool is_mode_2d() const;

	Vector<StringName> get_editable_properties() const override;
	virtual HashMap<StringName, String> get_editable_properties_names() const override;
	bool is_show_prop_names() const override;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }
};

class VisualShaderNodeParticleSphereEmitter : public VisualShaderNodeParticleEmitter {
	ORBLIT_CLASS(VisualShaderNodeParticleSphereEmitter, VisualShaderNodeParticleEmitter);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeParticleSphereEmitter();
};

class VisualShaderNodeParticleBoxEmitter : public VisualShaderNodeParticleEmitter {
	ORBLIT_CLASS(VisualShaderNodeParticleBoxEmitter, VisualShaderNodeParticleEmitter);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual void set_mode_2d(bool in_enabled) override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeParticleBoxEmitter();
};

class VisualShaderNodeParticleRingEmitter : public VisualShaderNodeParticleEmitter {
	ORBLIT_CLASS(VisualShaderNodeParticleRingEmitter, VisualShaderNodeParticleEmitter);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	VisualShaderNodeParticleRingEmitter();
};

class VisualShaderNodeParticleMeshEmitter : public VisualShaderNodeParticleEmitter {
	ORBLIT_CLASS(VisualShaderNodeParticleMeshEmitter, VisualShaderNodeParticleEmitter);
	Ref<Mesh> mesh;
	bool use_all_surfaces = true;
	int surface_index = 0;

	Ref<ImageTexture> position_texture;
	Ref<ImageTexture> normal_texture;
	Ref<ImageTexture> color_texture;
	Ref<ImageTexture> uv_texture;
	Ref<ImageTexture> uv2_texture;

	String _generate_code(VisualShader::Type in_type_arg, int in_id_arg, const String *in_output_vars, int in_index, const String &in_texture_name, PortType in_port_type) const;

	void _update_texture(const Vector<Vector2> &in_array, Ref<ImageTexture> &out_texture);
	void _update_texture(const Vector<Vector3> &in_array, Ref<ImageTexture> &out_texture);
	void _update_texture(const Vector<Color> &in_array, Ref<ImageTexture> &out_texture);
	void _update_textures();

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_mesh(Ref<Mesh> in_mesh);
	Ref<Mesh> get_mesh() const;

	void set_use_all_surfaces(bool in_enabled);
	bool is_use_all_surfaces() const;

	void set_surface_index(int in_surface_index);
	int get_surface_index() const;

	Vector<StringName> get_editable_properties() const override;
	HashMap<StringName, String> get_editable_properties_names() const override;
	Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const override;

	VisualShaderNodeParticleMeshEmitter();
};

class VisualShaderNodeParticleMultiplyByAxisAngle : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleMultiplyByAxisAngle, VisualShaderNode);
	bool degrees_mode = true;

protected:
	static void register_members();

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual bool is_show_prop_names() const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_degrees_mode(bool in_enabled);
	bool is_degrees_mode() const;
	Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleMultiplyByAxisAngle();
};

class VisualShaderNodeParticleConeVelocity : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleConeVelocity, VisualShaderNode);

public:
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleConeVelocity();
};

class VisualShaderNodeParticleRandomness : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleRandomness, VisualShaderNode);

public:
	enum OpType {
		OP_TYPE_SCALAR,
		OP_TYPE_VECTOR_2D,
		OP_TYPE_VECTOR_3D,
		OP_TYPE_VECTOR_4D,
		OP_TYPE_MAX,
	};

private:
	OpType op_type = OP_TYPE_SCALAR;

protected:
	static void register_members();

public:
	Vector<StringName> get_editable_properties() const override;
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_op_type(OpType in_type_arg);
	OpType get_op_type() const;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleRandomness();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeParticleRandomness::OpType)

// Process nodes

class VisualShaderNodeParticleAccelerator : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleAccelerator, VisualShaderNode);

public:
	enum Mode {
		MODE_LINEAR,
		MODE_RADIAL,
		MODE_TANGENTIAL,
		MODE_MAX,
	};

private:
	Mode mode = MODE_LINEAR;

protected:
	static void register_members();

public:
	Vector<StringName> get_editable_properties() const override;
	Shape get_shape() const override;

	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_mode(Mode in_mode);
	Mode get_mode() const;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleAccelerator();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeParticleAccelerator::Mode)

// Common nodes

class VisualShaderNodeParticleOutput : public VisualShaderNodeOutput {
	ORBLIT_CLASS(VisualShaderNodeParticleOutput, VisualShaderNodeOutput);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual bool is_port_separator(int in_index) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;
};

class VisualShaderNodeParticleEmit : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParticleEmit, VisualShaderNode);

public:
	enum EmitFlags {
		EMIT_FLAG_POSITION = 1,
		EMIT_FLAG_ROT_SCALE = 2,
		EMIT_FLAG_VELOCITY = 4,
		EMIT_FLAG_COLOR = 8,
		EMIT_FLAG_CUSTOM = 16,
	};

protected:
	int flags = EMIT_FLAG_POSITION | EMIT_FLAG_ROT_SCALE | EMIT_FLAG_VELOCITY | EMIT_FLAG_COLOR | EMIT_FLAG_CUSTOM;
	static void register_members();

public:
	Vector<StringName> get_editable_properties() const override;
	Shape get_shape() const override;

	void add_flag(EmitFlags p_flag);
	bool has_flag(EmitFlags p_flag) const;

	void set_flags(EmitFlags in_flags_arg);
	EmitFlags get_flags() const;

	virtual bool is_show_prop_names() const override;
	virtual bool is_generate_input_var(int in_port_arg) const override;
	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_PARTICLE; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_PARTICLES; }

	VisualShaderNodeParticleEmit();
};

DECLARE_VARIANT_ENUM(VisualShaderNodeParticleEmit::EmitFlags)
