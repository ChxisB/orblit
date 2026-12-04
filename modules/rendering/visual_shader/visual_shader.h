/**************************************************************************/
/*  visual_shader.h                                                       */

#pragma once

#include "shader_graph.h"

#include "core/containers/rb_map.h"
#include "core/containers/span.h"
#include "core/string/string_builder.h"
#include "core/variant/typed_array.h"
#include "scene/resources/shader.h"
#include "systems/rendering/rendering_system_enums.h"

class Control;
class VisualShaderNodeParameter;
class VisualShaderNode;

class VisualShader : public Shader {
	ORBLIT_CLASS(VisualShader, Shader);

public:
	// Keep in sync with ShaderGraph::Type.
	enum Type {
		TYPE_VERTEX,
		TYPE_FRAGMENT,
		TYPE_LIGHT,
		TYPE_START,
		TYPE_PROCESS,
		TYPE_COLLIDE,
		TYPE_START_CUSTOM,
		TYPE_PROCESS_CUSTOM,
		TYPE_SKY,
		TYPE_FOG,
		TYPE_TEXTURE_BLIT,
		TYPE_MAX
	};

	enum VaryingMode {
		VARYING_MODE_VERTEX_TO_FRAG_LIGHT,
		VARYING_MODE_FRAG_TO_LIGHT,
		VARYING_MODE_MAX,
	};

	enum VaryingType {
		VARYING_TYPE_FLOAT,
		VARYING_TYPE_INT,
		VARYING_TYPE_UINT,
		VARYING_TYPE_VECTOR_2D,
		VARYING_TYPE_VECTOR_3D,
		VARYING_TYPE_VECTOR_4D,
		VARYING_TYPE_BOOLEAN,
		VARYING_TYPE_TRANSFORM,
		VARYING_TYPE_MAX,
	};

	struct Varying {
		String name;
		VaryingMode mode = VARYING_MODE_MAX;
		VaryingType type = VARYING_TYPE_MAX;

		Varying() {}

		Varying(String in_name_arg, VaryingMode in_mode, VaryingType in_type_arg) :
				name(in_name_arg), mode(in_mode), type(in_type_arg) {}

		bool from_string(const String &in_str) {
			if (in_str.get_slice_count(",") != 2) {
				return false;
			}

			mode = (VaryingMode)in_str.get_slicec(',', 0).to_int();
			type = (VaryingType)in_str.get_slicec(',', 1).to_int();

			return true;
		}

		String to_string() const {
			return vformat("%s,%s", itos((int)mode), itos((int)type));
		}
	};

	static constexpr int NODE_ID_INVALID = -1;
	static constexpr int NODE_ID_OUTPUT = 0;

private:
	Ref<ShaderGraph> graph[TYPE_MAX];

	Shader::Mode shader_mode = Shader::MODE_SPATIAL;
	mutable String previous_code;

	HashMap<String, int> render_modes;
	HashSet<StringName> render_mode_flags;

	bool stencil_enabled = false;
	HashMap<String, int> stencil_modes;
	HashSet<StringName> stencil_flags;
	int stencil_reference = 1;

	HashMap<String, Varying> varyings;

#ifdef TOOLS_ENABLED
	HashMap<String, Variant> preview_params;
#endif
	List<Varying> varyings_list;

	mutable SafeFlag dirty;
	void _queue_update();

	struct NodeUses;
	struct ShaderText;

	void _store_varying(const Varying &in_varying);
	void _relist_varying(const Varying &in_varying);
	void _retarget_graph(Type in_type);
	String _global_expressions_outside(Type in_type) const;
	bool _is_parameter_name_taken(const String &in_name, const Ref<VisualShaderNodeParameter> &in_ignored) const;

	bool _try_set_render_option(const String &in_name, const Variant &in_value);
	bool _try_set_stencil_option(const String &in_name, const Variant &in_value);
	void _set_stencil_flag(const StringName &in_flag, bool in_enabled);
	bool _try_get_shader_option(const String &in_name, Variant &out_value) const;

	bool _try_set_node_property(const String &in_name, const Variant &in_value);
	bool _try_get_node_property(const String &in_name, Variant &out_value) const;
	static bool _try_set_node_field(VisualShaderNode *in_node, const String &in_field, const Variant &in_value);
	static bool _try_get_node_field(const VisualShaderNode *in_node, const String &in_field, Variant &out_value);
	void _connect_stored_links(Type in_type, const Vector<int> &in_links);
	Vector<int> _stored_links(Type in_type) const;

	void _list_render_mode_properties(List<PropertyInfo> *out_list) const;
	void _list_stencil_properties(List<PropertyInfo> *out_list) const;
	void _list_node_properties(Type in_type, List<PropertyInfo> *out_list) const;

	bool _has_function(int in_type) const;
	String _shader_header() const;
	String _render_mode_statement() const;
	String _stencil_mode_statement() const;
	NodeUses _collect_node_uses() const;
	void _add_node_use(Type in_type, int in_id, const Ref<VisualShaderNode> &in_node, NodeUses &io_uses) const;
	void _write_referenced_parameters(const NodeUses &in_uses, StringBuilder &out_global) const;
	void _write_varyings(StringBuilder &out_global) const;
	bool _is_set_in(const Varying &in_varying, int in_type) const;
	bool _is_empty_function(int in_type) const;
	void _write_function(int in_type, const NodeUses &in_uses, ShaderText &io_text) const;
	String _default_varying_assignments(int in_type, const NodeUses &in_uses) const;
	String _with_per_function_code(ShaderText &io_text) const;
	String _assemble_code(const NodeUses &in_uses, ShaderText &io_text) const;
	void _publish_code(const String &in_code, const Vector<ShaderGraph::DefaultTextureParam> &in_default_textures) const;

protected:
	virtual void _update_shader() const override;
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	virtual void reset_state() override;

public:
	Ref<ShaderGraph> get_graph(int in_type_arg);

	void add_node(Type in_type_arg, const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg);
	void set_node_position(Type in_type_arg, int in_id_arg, const Vector2 &in_position);
	int has_node_embeds() const;

	void add_varying(const String &in_name_arg, VaryingMode in_mode, VaryingType in_type_arg);
	void remove_varying(const String &in_name_arg);
	bool has_varying(const String &in_name_arg) const;
	int get_varyings_count() const;
	const Varying *get_varying_by_index(int in_idx_arg) const;

	void set_varying_mode(const String &in_name_arg, VaryingMode in_mode);
	VaryingMode get_varying_mode(const String &in_name_arg);

	void set_varying_type(const String &in_name_arg, VaryingType in_type_arg);
	VaryingType get_varying_type(const String &in_name_arg);

	void _set_preview_shader_parameter(const String &in_name_arg, const Variant &in_value);
	Variant _get_preview_shader_parameter(const String &in_name_arg) const;
	bool _has_preview_shader_parameter(const String &in_name_arg) const;

	Vector2 get_node_position(Type in_type_arg, int in_id_arg) const;
	Ref<VisualShaderNode> get_node(Type in_type_arg, int in_id_arg) const;

	_FORCE_INLINE_ Ref<VisualShaderNode> get_node_unchecked(Type in_type_arg, int in_id_arg) const {
		return graph[in_type_arg]->get_node_unchecked(in_id_arg);
	}
	_FORCE_INLINE_ const LocalVector<int> &get_next_connected_nodes(Type in_type_arg, int in_id_arg) const {
		return graph[in_type_arg]->get_next_connected_node_ids(in_id_arg);
	}
	_FORCE_INLINE_ const LocalVector<int> &get_prev_connected_nodes(Type in_type_arg, int in_id_arg) const {
		return graph[in_type_arg]->get_prev_connected_node_ids(in_id_arg);
	}

	Vector<int> get_node_list(Type in_type_arg) const;
	int get_valid_node_id(Type in_type_arg) const;

	int find_node_id(Type in_type_arg, const Ref<VisualShaderNode> &in_node_arg) const;
	void remove_node(Type in_type_arg, int in_id_arg);
	void replace_node(Type in_type_arg, int in_id_arg, const StringName &in_new_class);

	bool is_node_connection(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;

	bool can_connect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;
	Error connect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void disconnect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void connect_nodes_forced(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	bool is_port_types_compatible(int in_a_arg, int in_b_arg) const;

	void attach_node_to_frame(Type in_type_arg, int in_node_arg, int in_frame_arg);
	void detach_node_from_frame(Type in_type_arg, int in_node_arg);

	String get_reroute_parameter_name(Type in_type_arg, int in_reroute_node) const;

	void rebuild();

	TypedArray<Dictionary> _get_node_connections(Type in_type_arg) const;
	void get_node_connections(Type in_type_arg, List<ShaderGraph::Connection> *out_connections) const;

	void set_mode(Mode in_mode);
	virtual Mode get_mode() const override;

	virtual bool is_text_shader() const override;

	String generate_preview_shader(Type in_type_arg, int in_node_arg, int in_port_arg, Vector<ShaderGraph::DefaultTextureParam> &out_default_tex_params) const;

	String validate_port_name(const String &in_port_name, VisualShaderNode *in_node_arg, int in_port_id, bool in_output) const;
	String validate_parameter_name(const String &in_name_arg, const Ref<VisualShaderNodeParameter> &in_parameter) const;

	VisualShader();
};

DECLARE_VARIANT_ENUM(VisualShader::Type);
DECLARE_VARIANT_ENUM(VisualShader::VaryingMode);
DECLARE_VARIANT_ENUM(VisualShader::VaryingType);

class VisualShaderNode : public Resource {
	ORBLIT_CLASS(VisualShaderNode, Resource);

public:
	enum PortType {
		PORT_TYPE_SCALAR,
		PORT_TYPE_SCALAR_INT,
		PORT_TYPE_SCALAR_UINT,
		PORT_TYPE_VECTOR_2D,
		PORT_TYPE_VECTOR_3D,
		PORT_TYPE_VECTOR_4D,
		PORT_TYPE_BOOLEAN,
		PORT_TYPE_TRANSFORM,
		PORT_TYPE_SAMPLER,
		PORT_TYPE_MAX,
	};

	enum Category {
		CATEGORY_NONE,
		CATEGORY_OUTPUT,
		CATEGORY_COLOR,
		CATEGORY_CONDITIONAL,
		CATEGORY_INPUT,
		CATEGORY_SCALAR,
		CATEGORY_TEXTURES,
		CATEGORY_TRANSFORM,
		CATEGORY_UTILITY,
		CATEGORY_VECTOR,
		CATEGORY_SPECIAL,
		CATEGORY_PARTICLE,
		CATEGORY_MAX
	};

	struct FixedPort {
		PortType type;
		const char *name; // Empty when the node draws its own editor on that row.
	};

	// What the graph shows for a kind of node whose ports never change.
	struct Shape {
		const char *caption = "";
		Span<FixedPort> inputs;
		Span<FixedPort> outputs;
	};

private:
	int port_preview = -1;
	int linked_parent_graph_frame = -1;

	// Scope for the identifiers built by make_unique_id() (only set during generation).
	String id_scope;

	HashMap<int, bool> connected_input_ports;
	HashMap<int, int> connected_output_ports;
	HashMap<int, bool> expanded_output_ports;

protected:
	HashMap<int, Variant> default_input_values;
	bool simple_decl = true;
	bool disabled = false;
	bool deletable = true;

	static void register_members();

	// Nodes whose ports depend on their settings override the port queries instead.
	virtual Shape get_shape() const { return Shape(); }

public:
	static String get_port_type_shader_string(PortType in_type_arg);
	static String get_port_type_default_value_shader_string(PortType in_type_arg);
	static Variant get_port_type_default_value_variant(PortType in_type_arg);
	static const char *get_port_type_icon_name(PortType in_type_arg);

	bool is_simple_decl() const;

	virtual String get_caption() const;

	virtual int get_input_port_count() const;
	virtual PortType get_input_port_type(int in_port_arg) const;
	virtual String get_input_port_name(int in_port_arg) const;
	virtual int get_default_input_port(PortType in_type_arg) const;

	virtual void set_input_port_default_value(int in_port_arg, const Variant &in_value, const Variant &in_prev_value = Variant());
	Variant get_input_port_default_value(int in_port_arg) const; // if NIL (default if node does not set anything) is returned, it means no default value is wanted if disconnected, thus no input var must be supplied (empty string will be supplied)
	Array get_default_input_values() const;
	virtual void set_default_input_values(const Array &in_values_arg);
	virtual void remove_input_port_default_value(int in_port_arg);
	virtual void clear_default_input_values();

	virtual int get_output_port_count() const;
	virtual PortType get_output_port_type(int in_port_arg) const;
	virtual String get_output_port_name(int in_port_arg) const;

	virtual bool is_input_port_default(int in_port_arg, Shader::Mode in_mode) const;

	void set_output_port_for_preview(int in_index);
	int get_output_port_for_preview() const;

	virtual bool is_port_separator(int in_index) const;

	bool is_output_port_connected(int in_port_arg) const;
	void set_output_port_connected(int in_port_arg, bool in_connected);
	bool is_input_port_connected(int in_port_arg) const;
	void set_input_port_connected(int in_port_arg, bool in_connected);
	bool is_any_port_connected() const;
	virtual bool is_generate_input_var(int in_port_arg) const;

	virtual bool has_output_port_preview(int in_port_arg) const;

	virtual bool is_output_port_expandable(int in_port_arg) const;
	void _set_output_ports_expanded(const Array &in_data_arg);
	Array _get_output_ports_expanded() const;
	void _set_output_port_expanded(int in_port_arg, bool in_expanded);
	bool _is_output_port_expanded(int in_port_arg) const;
	int get_expanded_output_port_count() const;

	virtual bool is_code_generated() const;
	virtual bool is_show_prop_names() const;
	virtual bool is_use_prop_slots() const;

	bool is_disabled() const;
	void set_disabled(bool in_disabled = true);

	bool is_deletable() const;
	void set_deletable(bool in_deletable = true);

	void set_frame(int in_node_arg);
	int get_frame() const;

	virtual Vector<StringName> get_editable_properties() const;
	virtual HashMap<StringName, String> get_editable_properties_names() const;

	void set_id_scope(const String &in_scope);
	// Returns an identifier that is unique within the shader. Nodes inside a group are scoped by their group,
	// because node ids are only unique within a single graph.
	String make_unique_id(VisualShader::Type in_type_arg, int in_id_arg, const String &in_name_arg) const;

	virtual Vector<ShaderGraph::DefaultTextureParam> get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const;
	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const;
	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const;
	virtual String generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const;
	// If no output is connected, the output var passed will be empty. If no input is connected and input is NIL, the input var passed will be empty.
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const = 0;

	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const;
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const { return true; }

	virtual Category get_category() const;
};

DECLARE_VARIANT_ENUM(VisualShaderNode::PortType);

class VisualShaderNodeCustom : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeCustom, VisualShaderNode);

	struct Port {
		String name;
		int type = 0;
	};

	bool is_initialized = false;
	List<Port> input_ports;
	List<Port> output_ports;
	struct Property {
		String name;
	};
	struct DropDownListProperty : public Property {
		Vector<String> options;
	};
	HashMap<int, int> dp_selected_cache;
	HashMap<int, int> dp_default_cache;
	List<DropDownListProperty> dp_props;
	String properties;

	friend class VisualShaderEditor;
	friend class VisualShaderGraphPlugin;

protected:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	virtual int get_default_input_port(PortType in_type_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual void set_input_port_default_value(int in_port_arg, const Variant &in_value, const Variant &in_prev_value = Variant()) override;
	virtual void set_default_input_values(const Array &in_values_arg) override;
	virtual void remove_input_port_default_value(int in_port_arg) override;
	virtual void clear_default_input_values() override;

	ORBLIT_VIRTUAL0RC(String, _get_name)
	ORBLIT_VIRTUAL0RC(String, _get_description)
	ORBLIT_VIRTUAL0RC(String, _get_category)
	ORBLIT_VIRTUAL0RC(PortType, _get_return_icon_type)
	ORBLIT_VIRTUAL0RC(int, _get_input_port_count)
	ORBLIT_VIRTUAL1RC(PortType, _get_input_port_type, int)
	ORBLIT_VIRTUAL1RC(String, _get_input_port_name, int)
	ORBLIT_VIRTUAL1RC(Variant, _get_input_port_default_value, int)
	ORBLIT_VIRTUAL1RC(int, _get_default_input_port, PortType)
	ORBLIT_VIRTUAL0RC(int, _get_output_port_count)
	ORBLIT_VIRTUAL1RC(PortType, _get_output_port_type, int)
	ORBLIT_VIRTUAL1RC(String, _get_output_port_name, int)
	ORBLIT_VIRTUAL0RC(int, _get_property_count)
	ORBLIT_VIRTUAL1RC(String, _get_property_name, int)
	ORBLIT_VIRTUAL1RC(int, _get_property_default_index, int)
	ORBLIT_VIRTUAL1RC(Vector<String>, _get_property_options, int)
	ORBLIT_VIRTUAL4RC(String, _get_code, TypedArray<String>, TypedArray<String>, Shader::Mode, VisualShader::Type)
	ORBLIT_VIRTUAL2RC(String, _get_func_code, Shader::Mode, VisualShader::Type)
	ORBLIT_VIRTUAL1RC(String, _get_global_code, Shader::Mode)
	ORBLIT_VIRTUAL0RC(bool, _is_highend)
	ORBLIT_VIRTUAL2RC(bool, _is_available, Shader::Mode, VisualShader::Type)

	bool _is_valid_code(const String &in_code_arg) const;

protected:
	void _set_input_port_default_value(int in_port_arg, const Variant &in_value);

	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;
	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;
	virtual String generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const override;
	virtual String generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;

	static void register_members();

public:
	VisualShaderNodeCustom();
	void update_property_default_values();
	void update_input_port_default_values();
	void update_ports();
	void update_properties();

	bool _is_initialized();
	void _set_initialized(bool in_enabled);
	void _set_properties(const String &in_properties);
	String _get_properties() const;

	String _get_name() const;
	String _get_description() const;
	String _get_category() const;
	PortType _get_return_icon_type() const;
	bool _is_highend() const;
	void _set_option_index(int in_op, int in_index);

	int get_option_index(int in_op) const;
};

/////

class VisualShaderNodeInput : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeInput, VisualShaderNode);

	friend class VisualShader;
	VisualShader::Type shader_type = VisualShader::TYPE_MAX; // TYPE_MAX when used in groups.
	Shader::Mode shader_mode = Shader::MODE_MAX;

	struct Port {
		Shader::Mode mode = Shader::Mode::MODE_MAX;
		VisualShader::Type shader_type = VisualShader::Type::TYPE_MAX;
		PortType type = PortType::PORT_TYPE_MAX;
		const char *name;
		const char *string;
	};

	static const Port ports[];
	static const Port preview_ports[];

	static bool _is_global_built_in(Shader::Mode in_mode, const char *in_glsl_string);

	LocalVector<int> _get_filtered_port_indices() const;
	int _find_port_by_name(const String &in_name_arg, const Port *in_port_array) const;

	String input_name = "[None]";

public:
	void set_shader_type(VisualShader::Type in_shader_type);
	void set_shader_mode(Shader::Mode in_shader_mode);

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool is_output_port_expandable(int in_port_arg) const override;

	virtual String get_caption() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	void set_input_name(String in_name_arg);
	String get_input_name() const;
	String get_input_real_name() const;

	int get_input_index_count() const;
	PortType get_input_index_type(int in_index) const;
	String get_input_index_name(int in_index) const;

	PortType get_input_type_by_name(String in_name_arg) const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual Category get_category() const override { return CATEGORY_INPUT; }
};

///

class VisualShaderNodeOutput : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeOutput, VisualShaderNode);

public:
	friend class VisualShader;
	VisualShader::Type shader_type = VisualShader::Type::TYPE_MAX;
	Shader::Mode shader_mode = Shader::Mode::MODE_MAX;

	struct Port {
		Shader::Mode mode = Shader::Mode::MODE_MAX;
		VisualShader::Type shader_type = VisualShader::Type::TYPE_MAX;
		PortType type = PortType::PORT_TYPE_MAX;
		const char *name;
		const char *string;
	};

	static const Port ports[];

public:
	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;
	Variant get_input_port_default_value(int in_port_arg) const;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual bool is_port_separator(int in_index) const override;

	virtual String get_caption() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_OUTPUT; }

	VisualShaderNodeOutput();
};

class VisualShaderNodeParameter : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParameter, VisualShaderNode);

public:
	enum Qualifier {
		QUAL_NONE,
		QUAL_GLOBAL,
		QUAL_INSTANCE,
		QUAL_INSTANCE_INDEX,
		QUAL_MAX,
	};

private:
	String parameter_name = "";
	Qualifier qualifier = QUAL_NONE;
	bool global_code_generated = false;
	int instance_index = 0;

protected:
	static void register_members();
	String _get_qual_str() const;
	// "uniform <type> <name><rest>;" behind the qualifier.
	[[nodiscard]] String _declare_uniform(const char *in_type, const String &in_rest) const;
	[[nodiscard]] String _instance_index_hint(bool in_has_hints) const;

public:
	void set_parameter_name(const String &in_name_arg);
	String get_parameter_name() const;

	void set_qualifier(Qualifier in_qual);
	Qualifier get_qualifier() const;

	void set_global_code_generated(bool in_enabled);
	bool is_global_code_generated() const;

	void set_instance_index(int in_index);
	int get_instance_index() const;

	virtual bool is_qualifier_supported(Qualifier in_qual) const = 0;
	virtual bool is_convertible_to_constant() const = 0;

	virtual Vector<StringName> get_editable_properties() const override;
	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_INPUT; }
};

DECLARE_VARIANT_ENUM(VisualShaderNodeParameter::Qualifier)

class VisualShaderNodeParameterRef : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeParameterRef, VisualShaderNode);

public:
	enum ParameterType {
		PARAMETER_TYPE_FLOAT,
		PARAMETER_TYPE_INT,
		PARAMETER_TYPE_UINT,
		PARAMETER_TYPE_BOOLEAN,
		PARAMETER_TYPE_VECTOR2,
		PARAMETER_TYPE_VECTOR3,
		PARAMETER_TYPE_VECTOR4,
		PARAMETER_TYPE_TRANSFORM,
		PARAMETER_TYPE_COLOR,
		UNIFORM_TYPE_SAMPLER,
	};

	struct Parameter {
		String name;
		ParameterType type;
	};

private:
	static RBMap<RID, List<Parameter>> parameters;

	RID shader_rid;
	String parameter_name = "[None]";
	ParameterType param_type = ParameterType::PARAMETER_TYPE_FLOAT;

protected:
	static void register_members();

public:
	static void add_parameter(RID in_shader_rid, const String &in_name_arg, ParameterType in_type_arg);
	static void clear_parameters(RID in_shader_rid);
	static bool has_parameter(RID in_shader_rid, const String &in_name_arg);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	bool is_shader_valid() const;
	void set_shader_rid(const RID &in_shader);

	void set_parameter_name(const String &in_name_arg);
	String get_parameter_name() const;

	void update_parameter_type();

	void _set_parameter_type(int in_parameter_type);
	int _get_parameter_type() const;

	int get_parameters_count() const;
	String get_parameter_name_by_index(int in_idx_arg) const;
	ParameterType get_parameter_type_by_name(const String &in_name_arg) const;
	ParameterType get_parameter_type_by_index(int in_idx_arg) const;
	PortType get_port_type_by_index(int in_idx_arg) const;

	virtual Vector<StringName> get_editable_properties() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_INPUT; }
};

class VisualShaderNodeResizableBase : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeResizableBase, VisualShaderNode);

protected:
	Size2 size = Size2(0, 0);
	bool allow_v_resize = true;

protected:
	static void register_members();

public:
	void set_size(const Size2 &in_size_arg);
	Size2 get_size() const;

	bool is_allow_v_resize() const;
	void set_allow_v_resize(bool in_enabled);

	VisualShaderNodeResizableBase();
};

class VisualShaderNodeFrame : public VisualShaderNodeResizableBase {
	ORBLIT_CLASS(VisualShaderNodeFrame, VisualShaderNodeResizableBase);

protected:
	String title = "Title";
	bool tint_color_enabled = false;
	Color tint_color = Color(0.3, 0.3, 0.3, 0.75);
	bool autoshrink = true;
	HashSet<int> attached_nodes;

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

	void set_title(const String &in_title);
	String get_title() const;

	void set_tint_color_enabled(bool in_enable);
	bool is_tint_color_enabled() const;

	void set_tint_color(const Color &in_color);
	Color get_tint_color() const;

	void set_autoshrink_enabled(bool in_enable);
	bool is_autoshrink_enabled() const;

	void add_attached_node(int in_node_arg);
	void remove_attached_node(int in_node_arg);
	void set_attached_nodes(const PackedInt32Array &in_nodes);
	PackedInt32Array get_attached_nodes() const;

	virtual Category get_category() const override { return CATEGORY_NONE; }
};

class VisualShaderNodeGroupBase : public VisualShaderNodeResizableBase {
	ORBLIT_CLASS(VisualShaderNodeGroupBase, VisualShaderNodeResizableBase);

private:
	void _apply_port_changes();

protected:
	String inputs = "";
	String outputs = "";
	bool editable = false;

	struct Port {
		PortType type = PortType::PORT_TYPE_MAX;
		String name;
	};

	HashMap<int, Port> input_ports;
	HashMap<int, Port> output_ports;
	HashMap<int, Control *> controls;

protected:
	static void register_members();

public:
	void set_inputs(const String &in_inputs);
	String get_inputs() const;

	void set_outputs(const String &in_outputs);
	String get_outputs() const;

	bool is_valid_port_name(const String &in_name_arg) const;

	void add_input_port(int in_id_arg, int in_type_arg, const String &in_name_arg);
	void remove_input_port(int in_id_arg);
	virtual int get_input_port_count() const override;
	bool has_input_port(int in_id_arg) const;
	void clear_input_ports();

	void add_output_port(int in_id_arg, int in_type_arg, const String &in_name_arg);
	void remove_output_port(int in_id_arg);
	virtual int get_output_port_count() const override;
	bool has_output_port(int in_id_arg) const;
	void clear_output_ports();

	void set_input_port_type(int in_id_arg, int in_type_arg);
	virtual PortType get_input_port_type(int in_id_arg) const override;
	void set_input_port_name(int in_id_arg, const String &in_name_arg);
	virtual String get_input_port_name(int in_id_arg) const override;

	void set_output_port_type(int in_id_arg, int in_type_arg);
	virtual PortType get_output_port_type(int in_id_arg) const override;
	void set_output_port_name(int in_id_arg, const String &in_name_arg);
	virtual String get_output_port_name(int in_id_arg) const override;

	int get_free_input_port_id() const;
	int get_free_output_port_id() const;

	void set_ctrl_pressed(Control *in_control, int in_index);
	Control *is_ctrl_pressed(int in_index);

	void set_editable(bool in_enabled);
	bool is_editable() const;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_SPECIAL; }

	VisualShaderNodeGroupBase();
};

class VisualShaderNodeExpression : public VisualShaderNodeGroupBase {
	ORBLIT_CLASS(VisualShaderNodeExpression, VisualShaderNodeGroupBase);

private:
	bool _is_valid_identifier_char(char32_t in_c) const;
	String _replace_port_names(const Vector<Pair<String, String>> &in_pairs, const String &in_expression) const;

protected:
	String expression = "";

	static void register_members();

public:
	virtual String get_caption() const override;

	void set_expression(const String &in_expression);
	String get_expression() const;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;
	virtual bool is_output_port_expandable(int in_port_arg) const override;

	VisualShaderNodeExpression();
};

class VisualShaderNodeGlobalExpression : public VisualShaderNodeExpression {
	ORBLIT_CLASS(VisualShaderNodeGlobalExpression, VisualShaderNodeExpression);

public:
	virtual String get_caption() const override;

	virtual String generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const override;

	VisualShaderNodeGlobalExpression();
};

class VisualShaderNodeVarying : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeVarying, VisualShaderNode);

public:
	struct Varying {
		String name;
		VisualShader::VaryingMode mode;
		VisualShader::VaryingType type;
		bool assigned = false;
	};

protected:
	RID shader_rid;
	VisualShader::VaryingType varying_type = VisualShader::VARYING_TYPE_FLOAT;
	String varying_name = "[None]";

public: // internal
	static void add_varying(RID in_shader_rid, const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg);
	static void clear_varyings(RID in_shader_rid);
	static bool has_varying(RID in_shader_rid, const String &in_name_arg);

	void set_shader_rid(const RID &in_shader);

	int get_varyings_count() const;
	String get_varying_name_by_index(int in_idx_arg) const;
	VisualShader::VaryingMode get_varying_mode_by_name(const String &in_name_arg) const;
	VisualShader::VaryingMode get_varying_mode_by_index(int in_idx_arg) const;
	VisualShader::VaryingType get_varying_type_by_name(const String &in_name_arg) const;
	VisualShader::VaryingType get_varying_type_by_index(int in_idx_arg) const;
	PortType get_port_type_by_index(int in_idx_arg) const;

protected:
	static void register_members();

protected:
	String get_type_str() const;
	PortType get_port_type(VisualShader::VaryingType in_type_arg, int in_port_arg) const;

public:
	virtual String get_caption() const override = 0;

	virtual int get_input_port_count() const override = 0;
	virtual PortType get_input_port_type(int in_port_arg) const override = 0;
	virtual String get_input_port_name(int in_port_arg) const override = 0;

	virtual int get_output_port_count() const override = 0;
	virtual PortType get_output_port_type(int in_port_arg) const override = 0;
	virtual String get_output_port_name(int in_port_arg) const override = 0;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override = 0;

	void set_varying_name(String in_varying_name);
	String get_varying_name() const;

	void set_varying_type(VisualShader::VaryingType in_varying_type);
	VisualShader::VaryingType get_varying_type() const;

	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override { return in_mode == Shader::MODE_SPATIAL || in_mode == Shader::MODE_CANVAS_ITEM; }
};

class VisualShaderNodeVaryingSetter : public VisualShaderNodeVarying {
	ORBLIT_CLASS(VisualShaderNodeVaryingSetter, VisualShaderNodeVarying);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_OUTPUT; }
};

class VisualShaderNodeVaryingGetter : public VisualShaderNodeVarying {
	ORBLIT_CLASS(VisualShaderNodeVaryingGetter, VisualShaderNodeVarying);

public:
	virtual String get_caption() const override;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;
	virtual bool has_output_port_preview(int in_port_arg) const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_INPUT; }

	VisualShaderNodeVaryingGetter();
};
