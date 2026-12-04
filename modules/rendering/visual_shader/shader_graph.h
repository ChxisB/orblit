/**************************************************************************/
/*  shader_graph.h                                                        */

#pragma once

#include "core/containers/rb_map.h"
#include "core/string/string_builder.h"
#include "scene/resources/shader.h"

class VisualShaderNodeParameter;
class VisualShaderNode;

class ShaderGraph : public RefCounted {
	ORBLIT_CLASS(ShaderGraph, RefCounted);

public:
	// Keep in sync with VisualShader::Type.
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

	struct Node {
		Ref<VisualShaderNode> node;
		Vector2 position;
		LocalVector<int> prev_connected_nodes;
		LocalVector<int> next_connected_nodes;
	};

	struct Connection {
		int from_node = 0;
		int from_port = 0;
		int to_node = 0;
		int to_port = 0;
	};

	union ConnectionKey {
		struct {
			uint64_t node : 32;
			uint64_t port : 32;
		};

		uint64_t key = 0;

		bool operator<(const ConnectionKey &in_key) const {
			return key < in_key.key;
		}
		uint32_t hash() const { return HashMapHasherDefault::hash(key); }
		bool is_same(const ConnectionKey &in_key) const { return HashMapComparatorDefault<uint64_t>::compare(key, in_key.key); }
	};

	struct DefaultTextureParam {
		StringName name;
		List<Ref<Texture>> params;
	};

	static constexpr int NODE_ID_INVALID = -1;
	static constexpr int NODE_ID_OUTPUT = 0;

private:
	RBMap<int, Node> nodes;
	List<Connection> connections;

	void _node_changed();

	bool _check_reroute_subgraph(int in_target_port_type, int in_reroute_node, List<int> *out_visited_reroute_nodes = nullptr) const;
	bool _depends_on_instance_parameter(int in_node_arg, HashSet<int> &out_visited) const;

protected:
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	// Collects only the graph's own node properties, unlike Object::get_property_list().
	void get_graph_property_list(List<PropertyInfo> *in_list_arg) const;

	_FORCE_INLINE_ const RBMap<int, Node> &get_nodes() const { return nodes; }
	_FORCE_INLINE_ const List<Connection> &get_connections() const { return connections; }

	_FORCE_INLINE_ bool is_empty() const { return nodes.is_empty(); }

	void add_node(const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg);
	void set_node_position(int in_id_arg, const Vector2 &in_position);
	Vector2 get_node_position(int in_id_arg) const;
	Ref<VisualShaderNode> get_node(int in_id_arg) const;
	_FORCE_INLINE_ const Ref<VisualShaderNode> &get_node_unchecked(int in_id_arg) const {
		return nodes[in_id_arg].node;
	}
	_FORCE_INLINE_ const LocalVector<int> &get_next_connected_node_ids(int in_id_arg) const {
		return nodes[in_id_arg].next_connected_nodes;
	}
	_FORCE_INLINE_ const LocalVector<int> &get_prev_connected_node_ids(int in_id_arg) const {
		return nodes[in_id_arg].prev_connected_nodes;
	}

	Vector<int> get_node_ids() const;
	int get_valid_node_id() const;
	int find_node_id(const Ref<VisualShaderNode> &in_node_arg) const;
	void remove_node(int in_id_arg);
	void replace_node(int in_id_arg, const StringName &in_new_class);

	bool are_nodes_connected(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;
	bool is_node_reachable(int in_from, int in_target) const;
	bool _makes_loop(int in_from_node, int in_to_node) const;
	bool can_connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const;
	Error connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void disconnect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	void connect_nodes_forced(int in_from_node, int in_from_port, int in_to_node, int in_to_port);
	bool is_port_types_compatible(int in_a_arg, int in_b_arg) const;

	void attach_node_to_frame(int in_node_arg, int in_frame_arg);
	void detach_node_from_frame(int in_node_arg);

	String get_reroute_parameter_name(int in_reroute_node) const;

	void get_node_connections(List<ShaderGraph::Connection> *out_connections) const;

	bool depends_on_instance_parameter(int in_node_arg) const;

	String generate_preview_shader(int in_node_arg, int in_port_arg, Vector<DefaultTextureParam> &out_default_tex_params, const String &in_additional_global_code = String()) const;

	// Recursively writes the code for in_node_arg and everything it depends on.
	void write_node(
			StringBuilder *in_global_code,
			StringBuilder *in_global_code_per_node,
			HashMap<Type, StringBuilder> *in_global_code_per_func,
			StringBuilder &out_code_arg,
			Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
			const HashMap<ConnectionKey, const List<ShaderGraph::Connection>::Element *> &in_input_connections,
			const HashMap<ConnectionKey, const List<ShaderGraph::Connection>::Element *> &in_output_connections,
			int in_node_arg,
			HashSet<int> &out_processed,
			bool in_for_preview,
			HashSet<StringName> &out_classes,
			Type in_type_arg = TYPE_MAX, // Only used for VisualShader.
			Shader::Mode in_mode = Shader::MODE_MAX // Only used for VisualShader.
	) const;

	String validate_port_name(const String &in_port_name, VisualShaderNode *in_node_arg, int in_port_id, bool in_output) const;
};
