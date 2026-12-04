/**************************************************************************/
/*  shader_compiler.h                                                     */

#pragma once

#include "core/containers/pair.h"
#include "core/containers/span.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/shader_language.h"

class ShaderCompiler {
public:
	enum Stage {
		STAGE_VERTEX,
		STAGE_FRAGMENT,
		STAGE_COMPUTE,
		STAGE_RAYGEN,
		STAGE_ANY_HIT,
		STAGE_CLOSEST_HIT,
		STAGE_MISS,
		STAGE_INTERSECTION,
		STAGE_MAX
	};

	struct IdentifierActions {
		HashMap<StringName, Stage> entry_point_stages;

		HashMap<StringName, Pair<int *, int>> render_mode_values;
		HashMap<StringName, bool *> render_mode_flags;
		HashMap<StringName, bool *> usage_flag_pointers;
		HashMap<StringName, bool *> write_flag_pointers;
		HashMap<StringName, Pair<int *, int>> stencil_mode_values;
		int *stencil_reference = nullptr;

		HashMap<StringName, ShaderLanguage::ShaderNode::Uniform> *uniforms = nullptr;
	};

	struct GeneratedCode {
		Vector<String> defines;
		struct Texture {
			StringName name;
			ShaderLanguage::DataType type = ShaderLanguage::DataType::TYPE_VOID;
			ShaderLanguage::ShaderNode::Uniform::Hint hint = ShaderLanguage::ShaderNode::Uniform::Hint::HINT_NONE;
			bool use_color = false;
			ShaderLanguage::TextureFilter filter = ShaderLanguage::TextureFilter::FILTER_DEFAULT;
			ShaderLanguage::TextureRepeat repeat = ShaderLanguage::TextureRepeat::REPEAT_DEFAULT;
			bool global = false;
			int array_size = 0;
		};

		Vector<Texture> texture_uniforms;

		Vector<uint32_t> uniform_offsets;
		uint32_t uniform_total_size = 0;
		String uniforms;
		String stage_globals[STAGE_MAX];

		HashMap<String, String> code;

		bool uses_global_textures = false;
		bool uses_fragment_time = false;
		bool uses_vertex_time = false;
		bool uses_screen_texture_mipmaps = false;
		bool uses_screen_texture = false;
		bool uses_depth_texture = false;
		bool uses_normal_roughness_texture = false;
	};

	struct DefaultIdentifierActions {
		HashMap<StringName, String> renames;
		HashMap<StringName, String> render_mode_defines;
		HashMap<StringName, String> stencil_mode_defines;
		HashMap<StringName, String> usage_defines;
		HashMap<StringName, String> custom_samplers;
		ShaderLanguage::TextureFilter default_filter = ShaderLanguage::TextureFilter::FILTER_NEAREST;
		ShaderLanguage::TextureRepeat default_repeat = ShaderLanguage::TextureRepeat::REPEAT_DISABLE;
		int base_texture_binding_index = 0;
		int texture_layout_set = 0;
		String base_uniform_string;
		String global_buffer_array_variable;
		bool global_buffer_array_is_texture = false;
		String instance_uniform_index_variable;
		uint32_t base_varying_index = 0;
		bool apply_luminance_multiplier = false;
		bool check_multiview_samplers = false;
	};

private:
	// What a texture function samples, which decides how the rest of its call is written.
	struct TextureSample {
		bool screen = false;
		bool normal_roughness = false;
		bool radiance = false;
		bool multiview_uv = false;
	};

	// The sampler state to read a texture with, and the hint that texture carries.
	struct SamplerBinding {
		String sampler;
		ShaderLanguage::ShaderNode::Uniform::Hint hint = ShaderLanguage::ShaderNode::Uniform::HINT_NONE;
	};

	ShaderLanguage parser;
	DefaultIdentifierActions actions;
	HashSet<StringName> internal_functions;
	HashSet<StringName> texture_functions;

	// State of the compile in progress.
	const ShaderLanguage::ShaderNode *shader = nullptr;
	const ShaderLanguage::FunctionNode *function = nullptr;
	StringName current_func_name;
	IdentifierActions *requests = nullptr;
	GeneratedCode *output = nullptr;
	HashSet<StringName> used_name_defines;
	HashSet<StringName> fragment_varyings;

	static ShaderLanguage::DataType _get_global_shader_uniform_type(const StringName &in_name);

	void _write_shader();
	void _write_modes();
	void _write_structs();
	void _write_uniforms();
	void _write_texture_uniform(const StringName &in_name, const ShaderLanguage::ShaderNode::Uniform &in_uniform);
	void _write_varyings();
	void _write_vertex_varying(const StringName &in_name, const ShaderLanguage::ShaderNode::Varying &in_varying, uint32_t in_location);
	void _write_constants();
	void _write_functions();
	void _write_to_every_stage(const String &in_code);
	const ShaderLanguage::ShaderNode::Function *_find_function(const StringName &in_name) const;
	void _write_function_deps(const StringName &in_caller, const HashMap<StringName, String> &in_bodies, String &r_code, HashSet<StringName> &r_added) const;

	// Each of these returns the GLSL for one kind of node, and notes what the node uses.
	String _dump_node_code(const ShaderLanguage::Node *in_node, int in_level, bool in_assigning, bool in_scoped = true);
	String _dump_block(const ShaderLanguage::BlockNode &in_block, int in_level, bool in_assigning);
	String _dump_declaration(const ShaderLanguage::VariableDeclarationNode &in_node, int in_level, bool in_assigning);
	String _dump_variable(const ShaderLanguage::VariableNode &in_node, bool in_assigning);
	String _dump_array(const ShaderLanguage::ArrayNode &in_node, int in_level, bool in_assigning);
	String _dump_constant(const ShaderLanguage::ConstantNode &in_node, int in_level, bool in_assigning);
	String _dump_list(Span<ShaderLanguage::Node *> in_nodes, const char *in_separator, int in_level, bool in_assigning);
	String _dump_operator(const ShaderLanguage::OperatorNode &in_node, int in_level, bool in_assigning, bool in_scoped);
	String _dump_control_flow(const ShaderLanguage::ControlFlowNode &in_node, int in_level, bool in_assigning);
	String _dump_jump(const ShaderLanguage::ControlFlowNode &in_node, int in_level, bool in_assigning);
	String _dump_member(const ShaderLanguage::MemberNode &in_node, int in_level, bool in_assigning);
	String _dump_call(const ShaderLanguage::OperatorNode &in_call, int in_level, bool in_assigning);
	String _dump_callee(ShaderLanguage::Operator in_op, const ShaderLanguage::VariableNode &in_callee);
	String _dump_sampled_texture(const ShaderLanguage::Node &in_argument, const String &in_code, TextureSample &r_sample) const;
	String _dump_coordinates(const String &in_code, const TextureSample &in_sample, bool in_needs_level) const;
	String _dump_name(const StringName &in_name, bool in_from_fragment);
	String _dump_uniform_name(const StringName &in_name, const ShaderLanguage::ShaderNode::Uniform &in_uniform);
	String _global_table_value(const String &in_index, ShaderLanguage::DataType in_type) const;

	bool _is_out_parameter(const ShaderLanguage::VariableNode &in_callee, int in_parameter) const;
	void _note_written_argument(const ShaderLanguage::Node *in_argument);
	SamplerBinding _find_sampler(const StringName &in_texture) const;
	String _get_sampler_name(ShaderLanguage::TextureFilter in_filter, ShaderLanguage::TextureRepeat in_repeat) const;
	String _adapt_sample(const String &in_code, const TextureSample &in_sample) const;

	bool _is_in_stage(Stage in_stage) const;
	bool _is_parameter(const StringName &in_name) const;
	bool _is_fragment_varying(const StringName &in_name) const;
	void _note_write(const StringName &in_name);
	void _note_use_flag(const StringName &in_name);
	void _note_use(const StringName &in_name);
	void _note_reference(const StringName &in_name, bool in_assigning);

public:
	Error compile(RenderingSystemEnums::ShaderMode in_mode, const String &in_code_arg, IdentifierActions *in_actions, const String &in_path, GeneratedCode &out_gen_code);

	void initialize(DefaultIdentifierActions in_actions);
	ShaderCompiler();
};
