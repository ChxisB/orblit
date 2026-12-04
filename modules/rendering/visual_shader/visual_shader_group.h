/**************************************************************************/
/*  visual_shader_group.h                                                 */

#pragma once

#include "visual_shader.h"

#include "scene/property_list_helper.h"

class VisualShaderGroup : public Resource {
	ORBLIT_CLASS(VisualShaderGroup, Resource);

public:
	struct Port {
		VisualShaderNode::PortType type = VisualShaderNode::PortType::PORT_TYPE_MAX;
		String name;
	};

private:
	String group_name;
	Vector<Port> input_ports;
	Vector<Port> output_ports;
	Ref<ShaderGraph> graph;

	mutable SafeFlag dirty;

	static inline PropertyListHelper input_port_base_property_helper;
	static inline PropertyListHelper output_port_base_property_helper;
	PropertyListHelper input_port_property_helper;
	PropertyListHelper output_port_property_helper;

	String _validate_port_name(const String &in_port_name, int in_port_id, bool in_output) const;
	String _validate_group_name(const String &in_name_arg) const;
	String _build_function_signature() const;
	void _write_body(
			Shader::Mode in_mode,
			StringBuilder &out_body,
			StringBuilder *out_global_code,
			StringBuilder *out_global_code_per_node,
			HashMap<ShaderGraph::Type, StringBuilder> *out_global_code_per_func,
			Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
			HashSet<StringName> &out_classes) const;

protected:
	static void register_members();

	void _queue_update();
	void _emit_pending_change();

public:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	Ref<ShaderGraph> get_graph() const;
	String get_unique_func_name() const;

	// Writes this group's global code and its function definition into the given builders.
	// The out_classes set makes sure each group is only written once.
	// The function body does not depend on the shader func/stage, so all stages can share it.
	void write_definition(
			Shader::Mode in_mode,
			StringBuilder *out_global_code,
			StringBuilder *out_global_code_per_node,
			HashMap<ShaderGraph::Type, StringBuilder> *out_global_code_per_func,
			Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
			HashSet<StringName> &out_classes) const;

	void set_group_name(const String &in_name_arg);
	String get_group_name() const;

	String insert_input_port(int in_id_arg, VisualShaderNode::PortType in_type_arg, const String &in_name_arg);
	void set_input_port_name(int in_id_arg, const String &in_name_arg);
	void set_input_port_type(int in_id_arg, VisualShaderNode::PortType in_type_arg);
	void set_input_port_count(int in_count);
	int get_input_port_count() const;
	String get_input_port_name(int in_id_arg) const;
	VisualShaderNode::PortType get_input_port_type(int in_id_arg) const;
	void remove_input_port(int in_id_arg);
	void move_input_port(int in_from, int in_to);

	String insert_output_port(int in_id_arg, VisualShaderNode::PortType in_type_arg, const String &in_name_arg);
	void set_output_port_name(int in_id_arg, const String &in_name_arg);
	void set_output_port_type(int in_id_arg, VisualShaderNode::PortType in_type_arg);
	void set_output_port_count(int in_count);
	int get_output_port_count() const;
	String get_output_port_name(int in_id_arg) const;
	VisualShaderNode::PortType get_output_port_type(int in_id_arg) const;
	void remove_output_port(int in_id_arg);
	void move_output_port(int in_from, int in_to);

	void add_node(const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg);
	void set_node_position(int in_id_arg, const Vector2 &in_position);
	Vector2 get_node_position(int in_id_arg) const;
	Ref<VisualShaderNode> get_node(int in_id_arg) const;

	Vector<int> get_node_ids() const;
	int get_valid_node_id() const;
	int find_node_id(const Ref<VisualShaderNode> &in_node_arg) const;
	void remove_node(int in_id_arg);
	void replace_node(int in_id_arg, const StringName &in_new_class);

	bool are_nodes_connected(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;

	bool is_node_reachable(int in_from, int in_target) const;
	bool can_connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;
	Error connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void disconnect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void connect_nodes_forced(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	bool is_port_types_compatible(int in_a_arg, int in_b_arg) const;

	void attach_node_to_frame(int in_node_arg, int in_frame_arg);
	void detach_node_from_frame(int in_node_arg);

	String get_reroute_parameter_name(int in_reroute_node) const;

	TypedArray<Dictionary> _get_node_connections() const;
	void get_node_connections(List<ShaderGraph::Connection> *out_connections) const;

	String generate_preview_shader(int in_node_arg, int in_port_arg, Vector<ShaderGraph::DefaultTextureParam> &out_default_tex_params) const;

	void create_default_nodes();

	VisualShaderGroup();
};

class VisualShaderNodeGroup : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeGroup, VisualShaderNode);

	Ref<VisualShaderGroup> group;

	void _update_default_input_values();
	void _on_group_changed();
	bool _has_incompatible_nodes(Shader::Mode in_mode, VisualShader::Type in_type_arg) const;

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

	virtual bool is_show_prop_names() const override;
	virtual Vector<StringName> get_editable_properties() const override;
	virtual bool is_use_prop_slots() const override;

	void set_group(const Ref<VisualShaderGroup> &in_group_arg);
	Ref<VisualShaderGroup> get_group() const;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual bool is_output_port_expandable(int in_port_arg) const override;

	virtual String get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	virtual Category get_category() const override { return CATEGORY_SPECIAL; }
	virtual bool is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const override;

	VisualShaderNodeGroup();
};

class VisualShaderNodeGroupInput : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeGroupInput, VisualShaderNode);

	// Raw pointer to avoid a Ref<> cycle (group owns graph which owns this node).
	VisualShaderGroup *group = nullptr;

public:
	void set_group(VisualShaderGroup *in_group_arg);
	VisualShaderGroup *get_group() const;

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

class VisualShaderNodeGroupOutput : public VisualShaderNode {
	ORBLIT_CLASS(VisualShaderNodeGroupOutput, VisualShaderNode);

	// Raw pointer to avoid a Ref cycle (group owns graph which owns this node).
	VisualShaderGroup *group = nullptr;

	void _group_changed();

public:
	void set_group(VisualShaderGroup *in_group_arg);
	VisualShaderGroup *get_group() const;

	virtual int get_input_port_count() const override;
	virtual PortType get_input_port_type(int in_port_arg) const override;
	virtual String get_input_port_name(int in_port_arg) const override;

	virtual int get_output_port_count() const override;
	virtual PortType get_output_port_type(int in_port_arg) const override;
	virtual String get_output_port_name(int in_port_arg) const override;

	virtual String get_caption() const override;

	virtual String generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview = false) const override;

	virtual Category get_category() const override { return CATEGORY_OUTPUT; }
};
