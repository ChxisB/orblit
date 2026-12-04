/**************************************************************************/
/*  visual_shader_group.cpp                                               */

#include "visual_shader_group.h"

#include "visual_shader.h"
#include "vs_nodes/visual_shader_particle_nodes.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

String VisualShaderGroup::_validate_port_name(const String &in_port_name, int in_port_id, bool in_output) const {
	if (in_port_name.is_empty()) {
		return String();
	}

	// Port names are used as identifiers in the generated shader code.
	String port_name = in_port_name.validate_ascii_identifier();

	// Deduplication.
	int attempt = 1;
	while (true) {
		bool exists = false;
		for (int i = 0; i < get_input_port_count(); i++) {
			if (!in_output && i == in_port_id) {
				continue;
			}
			if (port_name == get_input_port_name(i)) {
				exists = true;
				break;
			}
		}
		if (!exists) {
			for (int i = 0; i < get_output_port_count(); i++) {
				if (in_output && i == in_port_id) {
					continue;
				}
				if (port_name == get_output_port_name(i)) {
					exists = true;
					break;
				}
			}
		}

		if (exists) {
			// Strip trailing digits, append an incremented number and try again.
			attempt++;
			while (port_name.length() && is_digit(port_name[port_name.length() - 1])) {
				port_name = port_name.substr(0, port_name.length() - 1);
			}
			RETURN_VALUE_IF(port_name.is_empty(), String());
			port_name += itos(attempt);
		} else {
			break;
		}
	}

	return port_name;
}

String VisualShaderGroup::_validate_group_name(const String &in_name_arg) const {
	String valid_name;

	for (int i = 0; i < in_name_arg.length(); i++) {
		if (is_ascii_identifier_char(in_name_arg[i])) {
			valid_name += String::chr(in_name_arg[i]);
		} else if (in_name_arg[i] == ' ') {
			valid_name += "_";
		}
	}

	return valid_name;
}

void VisualShaderGroup::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_group_name", "name"), &VisualShaderGroup::set_group_name);
	ClassRegistry::bind_method(D_METHOD("get_group_name"), &VisualShaderGroup::get_group_name);

	ClassRegistry::bind_method(D_METHOD("insert_input_port", "id", "type", "name"), &VisualShaderGroup::insert_input_port);
	ClassRegistry::bind_method(D_METHOD("remove_input_port", "id"), &VisualShaderGroup::remove_input_port);
	ClassRegistry::bind_method(D_METHOD("move_input_port", "from", "to"), &VisualShaderGroup::move_input_port);
	ClassRegistry::bind_method(D_METHOD("set_input_port_name", "id", "name"), &VisualShaderGroup::set_input_port_name);
	ClassRegistry::bind_method(D_METHOD("set_input_port_type", "id", "type"), &VisualShaderGroup::set_input_port_type);
	ClassRegistry::bind_method(D_METHOD("set_input_port_count", "count"), &VisualShaderGroup::set_input_port_count);
	ClassRegistry::bind_method(D_METHOD("get_input_port_count"), &VisualShaderGroup::get_input_port_count);
	ClassRegistry::bind_method(D_METHOD("get_input_port_name", "id"), &VisualShaderGroup::get_input_port_name);
	ClassRegistry::bind_method(D_METHOD("get_input_port_type", "id"), &VisualShaderGroup::get_input_port_type);

	ClassRegistry::bind_method(D_METHOD("insert_output_port", "id", "type", "name"), &VisualShaderGroup::insert_output_port);
	ClassRegistry::bind_method(D_METHOD("remove_output_port", "id"), &VisualShaderGroup::remove_output_port);
	ClassRegistry::bind_method(D_METHOD("move_output_port", "from", "to"), &VisualShaderGroup::move_output_port);
	ClassRegistry::bind_method(D_METHOD("set_output_port_name", "id", "name"), &VisualShaderGroup::set_output_port_name);
	ClassRegistry::bind_method(D_METHOD("set_output_port_type", "id", "type"), &VisualShaderGroup::set_output_port_type);
	ClassRegistry::bind_method(D_METHOD("set_output_port_count", "count"), &VisualShaderGroup::set_output_port_count);
	ClassRegistry::bind_method(D_METHOD("get_output_port_count"), &VisualShaderGroup::get_output_port_count);
	ClassRegistry::bind_method(D_METHOD("get_output_port_name", "id"), &VisualShaderGroup::get_output_port_name);
	ClassRegistry::bind_method(D_METHOD("get_output_port_type", "id"), &VisualShaderGroup::get_output_port_type);

	ClassRegistry::bind_method(D_METHOD("add_node", "node", "position", "id"), &VisualShaderGroup::add_node);
	ClassRegistry::bind_method(D_METHOD("get_node", "id"), &VisualShaderGroup::get_node);

	ClassRegistry::bind_method(D_METHOD("set_node_position", "id", "position"), &VisualShaderGroup::set_node_position);
	ClassRegistry::bind_method(D_METHOD("get_node_position", "id"), &VisualShaderGroup::get_node_position);

	ClassRegistry::bind_method(D_METHOD("get_node_list"), &VisualShaderGroup::get_node_ids);
	ClassRegistry::bind_method(D_METHOD("get_valid_node_id"), &VisualShaderGroup::get_valid_node_id);

	ClassRegistry::bind_method(D_METHOD("remove_node", "id"), &VisualShaderGroup::remove_node);
	ClassRegistry::bind_method(D_METHOD("replace_node", "id", "new_class"), &VisualShaderGroup::replace_node);

	ClassRegistry::bind_method(D_METHOD("is_node_connection", "from_node", "from_port", "to_node", "to_port"), &VisualShaderGroup::are_nodes_connected);
	ClassRegistry::bind_method(D_METHOD("can_connect_nodes", "from_node", "from_port", "to_node", "to_port"), &VisualShaderGroup::can_connect_nodes);

	ClassRegistry::bind_method(D_METHOD("connect_nodes", "from_node", "from_port", "to_node", "to_port"), &VisualShaderGroup::connect_nodes);
	ClassRegistry::bind_method(D_METHOD("disconnect_nodes", "from_node", "from_port", "to_node", "to_port"), &VisualShaderGroup::disconnect_nodes);
	ClassRegistry::bind_method(D_METHOD("connect_nodes_forced", "from_node", "from_port", "to_node", "to_port"), &VisualShaderGroup::connect_nodes_forced);

	ClassRegistry::bind_method(D_METHOD("get_node_connections"), &VisualShaderGroup::_get_node_connections);

	ClassRegistry::bind_method(D_METHOD("attach_node_to_frame", "id", "frame"), &VisualShaderGroup::attach_node_to_frame);
	ClassRegistry::bind_method(D_METHOD("detach_node_from_frame", "id"), &VisualShaderGroup::detach_node_from_frame);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "group_name"), "set_group_name", "get_group_name");
	ADD_PROPERTY_DEFAULT("group_name", "NodeGroup");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_port_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Input Ports,input_port_,swap_method=move_input_port,add_button_text=" + String(TTRC("Add Port"))), "set_input_port_count", "get_input_port_count");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "output_port_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Output Ports,output_port_,swap_method=move_output_port,add_button_text=" + String(TTRC("Add Port"))), "set_output_port_count", "get_output_port_count");

	const String port_type_hint = "Float,Int,UInt,Vector2,Vector3,Vector4,Boolean,Transform,Sampler";

	input_port_base_property_helper.set_prefix("input_port_");
	input_port_base_property_helper.set_array_length_getter(&VisualShaderGroup::get_input_port_count);
	input_port_base_property_helper.register_property(PropertyInfo(Variant::STRING, "name"), String(), &VisualShaderGroup::set_input_port_name, &VisualShaderGroup::get_input_port_name);
	input_port_base_property_helper.register_property(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, port_type_hint), VisualShaderNode::PORT_TYPE_SCALAR, &VisualShaderGroup::set_input_port_type, &VisualShaderGroup::get_input_port_type);
	PropertyListHelper::register_base_helper(get_static_class_name(), &input_port_base_property_helper);

	output_port_base_property_helper.set_prefix("output_port_");
	output_port_base_property_helper.set_array_length_getter(&VisualShaderGroup::get_output_port_count);
	output_port_base_property_helper.register_property(PropertyInfo(Variant::STRING, "name"), String(), &VisualShaderGroup::set_output_port_name, &VisualShaderGroup::get_output_port_name);
	output_port_base_property_helper.register_property(PropertyInfo(Variant::INT, "type", PROPERTY_HINT_ENUM, port_type_hint), VisualShaderNode::PORT_TYPE_SCALAR, &VisualShaderGroup::set_output_port_type, &VisualShaderGroup::get_output_port_type);
	PropertyListHelper::register_base_helper(get_static_class_name(), &output_port_base_property_helper);
}

void VisualShaderGroup::_queue_update() {
	if (dirty.is_set()) {
		return;
	}

	dirty.set();
	member_callable(this, &VisualShaderGroup::_emit_pending_change).call_deferred();
}

// Merges the many `graph_changed` signals emitted while the graph is edited (or loaded) into a
// single `changed` signal, which reaches every shader that uses this group.
void VisualShaderGroup::_emit_pending_change() {
	if (!dirty.is_set()) {
		return;
	}

	dirty.clear();

	emit_changed();
}

String VisualShaderGroup::_build_function_signature() const {
	// Inputs and outputs are prefixed with "p_" to prevent redefining builtins like UV, etc.
	String signature;

	for (int i = 0; i < input_ports.size(); i++) {
		if (i > 0) {
			signature += ", ";
		}
		signature += "in " + VisualShaderNode::get_port_type_shader_string(input_ports[i].type) + " p_" + input_ports[i].name;
	}

	for (int i = 0; i < output_ports.size(); i++) {
		if (i > 0 || !input_ports.is_empty()) {
			signature += ", ";
		}
		signature += "out " + VisualShaderNode::get_port_type_shader_string(output_ports[i].type) + " p_" + output_ports[i].name;
	}

	return signature;
}

void VisualShaderGroup::_write_body(
		Shader::Mode in_mode,
		StringBuilder &out_body,
		StringBuilder *out_global_code,
		StringBuilder *out_global_code_per_node,
		HashMap<ShaderGraph::Type, StringBuilder> *out_global_code_per_func,
		Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
		HashSet<StringName> &out_classes) const {
	String global_expressions;
	List<int> emitters;

	// Scope the identifiers of all contained nodes, since their ids are only unique within this graph.
	const String scope = get_unique_func_name();
	for (const KeyValue<int, ShaderGraph::Node> &E : graph->get_nodes()) {
		E.value.node->set_id_scope(scope);
	}

	// Preprocess nodes.
	int index = 0;
	for (const KeyValue<int, ShaderGraph::Node> &E : graph->get_nodes()) {
		Ref<VisualShaderNodeGlobalExpression> global_expression = E.value.node;
		if (global_expression.is_valid()) {
			String expr = "";
			expr += "// " + global_expression->get_caption() + ":" + itos(index++) + "\n";
			expr += global_expression->generate_global(in_mode, VisualShader::TYPE_MAX, -1);
			expr = expr.replace("\n", "\n	");
			expr += "\n";
			global_expressions += expr;
		}
		Ref<VisualShaderNodeParticleEmit> emit_particle = E.value.node;
		if (emit_particle.is_valid()) {
			emitters.push_back(E.key);
		}
	}

	if (out_global_code) {
		*out_global_code += global_expressions;
	}

	// Map the connections for fast lookups.
	HashMap<ShaderGraph::ConnectionKey, const List<ShaderGraph::Connection>::Element *> input_connections;
	HashMap<ShaderGraph::ConnectionKey, const List<ShaderGraph::Connection>::Element *> output_connections;

	for (const List<ShaderGraph::Connection>::Element *E = graph->get_connections().front(); E; E = E->next()) {
		ShaderGraph::ConnectionKey from_key;
		from_key.node = E->get().from_node;
		from_key.port = E->get().from_port;

		output_connections.insert(from_key, E);

		ShaderGraph::ConnectionKey to_key;
		to_key.node = E->get().to_node;
		to_key.port = E->get().to_port;

		input_connections.insert(to_key, E);
	}

	HashSet<int> processed;

	// TYPE_MAX keeps the body independent of the shader stage; per-stage global code still goes to the given builders.
	// Write code starting from the first output node that is active.
	// Note: Right now that is just the first one.
	for (const KeyValue<int, ShaderGraph::Node> &E : graph->get_nodes()) {
		Ref<VisualShaderNodeGroupOutput> group_output = E.value.node;
		if (group_output.is_valid()) {
			graph->write_node(out_global_code, out_global_code_per_node, out_global_code_per_func, out_body, out_def_tex_params, input_connections, output_connections, E.key, processed, false, out_classes, ShaderGraph::TYPE_MAX, in_mode);
			break;
		}
	}

	for (const int &emitter : emitters) {
		graph->write_node(out_global_code, out_global_code_per_node, out_global_code_per_func, out_body, out_def_tex_params, input_connections, output_connections, emitter, processed, false, out_classes, ShaderGraph::TYPE_MAX, in_mode);
	}
}

void VisualShaderGroup::write_definition(
		Shader::Mode in_mode,
		StringBuilder *out_global_code,
		StringBuilder *out_global_code_per_node,
		HashMap<ShaderGraph::Type, StringBuilder> *out_global_code_per_func,
		Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
		HashSet<StringName> &out_classes) const {
	RETURN_IF_NULL(out_global_code_per_node);

	const String func_name = get_unique_func_name();
	const StringName key = "GROUP_" + func_name;
	if (out_classes.has(key)) {
		return;
	}
	out_classes.insert(key);

	StringBuilder body;
	_write_body(in_mode, body, out_global_code, out_global_code_per_node, out_global_code_per_func, out_def_tex_params, out_classes);

	// Functions of nested groups were already added to out_global_code_per_node while writing the body above, so they come before this one.
	*out_global_code_per_node += String("// Group: ") + group_name + "\n";
	*out_global_code_per_node += "void " + func_name + "(" + _build_function_signature() + ") {\n";
	*out_global_code_per_node += body.as_string();
	*out_global_code_per_node += "}\n\n";
}

bool VisualShaderGroup::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (input_port_property_helper.property_set_value(in_name_arg, in_value) || output_port_property_helper.property_set_value(in_name_arg, in_value)) {
		return true;
	}

	bool result = false;
	graph->set(in_name_arg, in_value, &result);

	// Fix up group pointers for deserialized group input/output nodes.
	const String prop_name_str = in_name_arg;
	if (result && prop_name_str.begins_with("nodes/")) {
		const String index = prop_name_str.get_slicec('/', 1);
		const String node_info = prop_name_str.get_slicec('/', 2);
		if (node_info == "node") {
			const int id = index.to_int();
			Ref<VisualShaderNodeGroupInput> input = graph->get_node_unchecked(id);
			if (input.is_valid()) {
				input->set_group(this);
			}
			Ref<VisualShaderNodeGroupOutput> output = graph->get_node_unchecked(id);
			if (output.is_valid()) {
				output->set_group(this);
			}
		}
	}

	return result;
}

bool VisualShaderGroup::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (input_port_property_helper.property_get_value(in_name_arg, out_ret) || output_port_property_helper.property_get_value(in_name_arg, out_ret)) {
		return true;
	}

	bool valid = false;
	out_ret = graph->get(in_name_arg, &valid);
	return valid;
}

void VisualShaderGroup::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	// Input/output ports must be added first so that group input/output nodes
	// already know their ports before connections are loaded.
	input_port_property_helper.get_property_list(in_list_arg);
	output_port_property_helper.get_property_list(in_list_arg);
	graph->get_graph_property_list(in_list_arg);
}

Ref<ShaderGraph> VisualShaderGroup::get_graph() const {
	return graph;
}

String VisualShaderGroup::get_unique_func_name() const {
	const String valid_name = _validate_group_name(group_name);
	const String path = get_path();
	const uint64_t id = path.is_empty() ? (uint64_t)get_instance_id() : path.hash(); // Unsaved group has no path.
	const String suffix = String::num_uint64(id, 16);
	if (valid_name.is_empty()) {
		return "group_" + suffix;
	}
	return "group_" + valid_name + "_" + suffix;
}

void VisualShaderGroup::set_group_name(const String &in_name_arg) {
	if (group_name == in_name_arg) {
		return;
	}

	group_name = in_name_arg;
	emit_changed();
}

String VisualShaderGroup::get_group_name() const {
	return group_name;
}

String VisualShaderGroup::insert_input_port(int in_id_arg, VisualShaderNode::PortType in_type_arg, const String &in_name_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, input_ports.size() + 1, String());

	const String valid_name = _validate_port_name(in_name_arg, in_id_arg, false);
	if (valid_name.is_empty()) {
		return String();
	}

	input_ports.insert(in_id_arg, Port{ in_type_arg, valid_name });

	// Shift connections above upward, after the insert so that the new index is in range.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);
	for (const ShaderGraph::Connection &c : conns) {
		Ref<VisualShaderNodeGroupInput> group_input = graph->get_node(c.from_node);
		if (group_input.is_valid() && c.from_port >= in_id_arg) {
			disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
			connect_nodes_forced(c.from_node, c.from_port + 1, c.to_node, c.to_port);
		}
	}

	notify_property_list_changed();
	emit_changed();
	return valid_name;
}

void VisualShaderGroup::set_input_port_name(int in_id_arg, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, input_ports.size());

	const String valid_name = _validate_port_name(in_name_arg, in_id_arg, false);
	if (valid_name.is_empty()) {
		return;
	}

	input_ports.write[in_id_arg].name = valid_name;
	emit_changed();
}

void VisualShaderGroup::set_input_port_type(int in_id_arg, VisualShaderNode::PortType in_type_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, input_ports.size());

	if (input_ports[in_id_arg].type == in_type_arg) {
		return;
	}

	input_ports.write[in_id_arg].type = in_type_arg;
	emit_changed();
}

void VisualShaderGroup::set_input_port_count(int in_count) {
	RETURN_IF(in_count < 0);

	for (int i = input_ports.size(); i > in_count; i--) {
		remove_input_port(i - 1);
	}
	for (int i = input_ports.size(); i < in_count; i++) {
		const String port_name = insert_input_port(i, VisualShaderNode::PORT_TYPE_SCALAR, "new_in_port");
		RETURN_IF(port_name.is_empty());
	}
}

int VisualShaderGroup::get_input_port_count() const {
	return input_ports.size();
}

String VisualShaderGroup::get_input_port_name(int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, input_ports.size(), String());
	return input_ports[in_id_arg].name;
}

VisualShaderNode::PortType VisualShaderGroup::get_input_port_type(int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, input_ports.size(), VisualShaderNode::PORT_TYPE_SCALAR);
	return input_ports[in_id_arg].type;
}

void VisualShaderGroup::remove_input_port(int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, input_ports.size());

	// Shift connections above downward.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);
	for (const ShaderGraph::Connection &c : conns) {
		const Ref<VisualShaderNodeGroupInput> group_input = graph->get_node(c.from_node);
		if (group_input.is_valid()) {
			if (c.from_port == in_id_arg) {
				disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
			} else if (c.from_port > in_id_arg) {
				disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
				connect_nodes_forced(c.from_node, c.from_port - 1, c.to_node, c.to_port);
			}
		}
	}

	input_ports.remove_at(in_id_arg);
	notify_property_list_changed();
	emit_changed();
}

void VisualShaderGroup::move_input_port(int in_from, int in_to) {
	RETURN_IF_BAD_INDEX(in_from, input_ports.size());
	RETURN_IF_BAD_INDEX(in_to, input_ports.size());
	if (in_from == in_to) {
		return;
	}

	// Update connections that reference moved port indices.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);
	for (const ShaderGraph::Connection &c : conns) {
		const Ref<VisualShaderNodeGroupInput> group_input = graph->get_node(c.from_node);
		if (group_input.is_valid()) {
			int new_port = c.from_port;
			if (c.from_port == in_from) {
				new_port = in_to;
			} else if (in_from < in_to) {
				// Shifting ports in (in_from, in_to] down by one.
				if (c.from_port > in_from && c.from_port <= in_to) {
					new_port = c.from_port - 1;
				}
			} else {
				// Shifting ports in [in_to, in_from) up by one.
				if (c.from_port >= in_to && c.from_port < in_from) {
					new_port = c.from_port + 1;
				}
			}
			if (new_port != c.from_port) {
				disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
				connect_nodes_forced(c.from_node, new_port, c.to_node, c.to_port);
			}
		}
	}

	const Port port = input_ports[in_from];
	input_ports.remove_at(in_from);
	input_ports.insert(in_to, port);
	notify_property_list_changed();
	emit_changed();
}

String VisualShaderGroup::insert_output_port(int in_id_arg, VisualShaderNode::PortType in_type_arg, const String &in_name_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, output_ports.size() + 1, String());

	const String valid_name = _validate_port_name(in_name_arg, in_id_arg, true);
	if (valid_name.is_empty()) {
		return String();
	}

	output_ports.insert(in_id_arg, Port{ in_type_arg, valid_name });

	// Shift connections above upward, after the insert so that the new index is in range.
	// Disconnect all first: moving them one at a time would put two connections on the same port,
	// which breaks its connected flag.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);

	LocalVector<ShaderGraph::Connection> to_shift;
	for (const ShaderGraph::Connection &c : conns) {
		Ref<VisualShaderNodeGroupOutput> group_output = graph->get_node(c.to_node);
		if (group_output.is_valid() && c.to_port >= in_id_arg) {
			disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
			to_shift.push_back(c);
		}
	}

	for (const ShaderGraph::Connection &c : to_shift) {
		connect_nodes_forced(c.from_node, c.from_port, c.to_node, c.to_port + 1);
	}

	notify_property_list_changed();
	emit_changed();
	return valid_name;
}

void VisualShaderGroup::set_output_port_name(int in_id_arg, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, output_ports.size());

	const String valid_name = _validate_port_name(in_name_arg, in_id_arg, true);
	if (valid_name.is_empty()) {
		return;
	}

	output_ports.write[in_id_arg].name = valid_name;
	emit_changed();
}

void VisualShaderGroup::set_output_port_type(int in_id_arg, VisualShaderNode::PortType in_type_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, output_ports.size());

	if (output_ports[in_id_arg].type == in_type_arg) {
		return;
	}

	output_ports.write[in_id_arg].type = in_type_arg;
	emit_changed();
}

void VisualShaderGroup::set_output_port_count(int in_count) {
	RETURN_IF(in_count < 0);

	for (int i = output_ports.size(); i > in_count; i--) {
		remove_output_port(i - 1);
	}
	for (int i = output_ports.size(); i < in_count; i++) {
		const String port_name = insert_output_port(i, VisualShaderNode::PORT_TYPE_SCALAR, "new_out_port");
		RETURN_IF(port_name.is_empty());
	}
}

int VisualShaderGroup::get_output_port_count() const {
	return output_ports.size();
}

String VisualShaderGroup::get_output_port_name(int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, output_ports.size(), String());
	return output_ports[in_id_arg].name;
}

VisualShaderNode::PortType VisualShaderGroup::get_output_port_type(int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_id_arg, output_ports.size(), VisualShaderNode::PORT_TYPE_SCALAR);
	return output_ports[in_id_arg].type;
}

void VisualShaderGroup::remove_output_port(int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, output_ports.size());

	// Shift connections above downward.
	// Disconnect all first: moving them one at a time would put two connections on the same port,
	// which breaks its connected flag.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);

	LocalVector<ShaderGraph::Connection> to_shift;
	for (const ShaderGraph::Connection &c : conns) {
		const Ref<VisualShaderNodeGroupOutput> group_output = graph->get_node(c.to_node);
		if (group_output.is_null() || c.to_port < in_id_arg) {
			continue;
		}

		disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
		if (c.to_port > in_id_arg) {
			to_shift.push_back(c);
		}
	}

	for (const ShaderGraph::Connection &c : to_shift) {
		connect_nodes_forced(c.from_node, c.from_port, c.to_node, c.to_port - 1);
	}

	output_ports.remove_at(in_id_arg);
	notify_property_list_changed();
	emit_changed();
}

void VisualShaderGroup::move_output_port(int in_from, int in_to) {
	RETURN_IF_BAD_INDEX(in_from, output_ports.size());
	RETURN_IF_BAD_INDEX(in_to, output_ports.size());
	if (in_from == in_to) {
		return;
	}

	// Update connections that reference moved port indices.
	// Disconnect all first: moving them one at a time would put
	// two connections on the same port, which breaks its connected flag.
	List<ShaderGraph::Connection> conns;
	get_node_connections(&conns);

	LocalVector<ShaderGraph::Connection> to_reconnect;
	for (const ShaderGraph::Connection &c : conns) {
		const Ref<VisualShaderNodeGroupOutput> group_output = graph->get_node(c.to_node);
		if (group_output.is_null()) {
			continue;
		}

		int new_port = c.to_port;
		if (c.to_port == in_from) {
			new_port = in_to;
		} else if (in_from < in_to) {
			// Shifting ports in (in_from, in_to] down by one.
			if (c.to_port > in_from && c.to_port <= in_to) {
				new_port = c.to_port - 1;
			}
		} else {
			// Shifting ports in [in_to, in_from) up by one.
			if (c.to_port >= in_to && c.to_port < in_from) {
				new_port = c.to_port + 1;
			}
		}

		if (new_port != c.to_port) {
			disconnect_nodes(c.from_node, c.from_port, c.to_node, c.to_port);
			ShaderGraph::Connection moved = c;
			moved.to_port = new_port;
			to_reconnect.push_back(moved);
		}
	}

	for (const ShaderGraph::Connection &c : to_reconnect) {
		connect_nodes_forced(c.from_node, c.from_port, c.to_node, c.to_port);
	}

	Port port = output_ports[in_from];
	output_ports.remove_at(in_from);
	output_ports.insert(in_to, port);
	notify_property_list_changed();
	emit_changed();
}

void VisualShaderGroup::add_node(const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg) {
	graph->add_node(in_node_arg, in_position, in_id_arg);
}

void VisualShaderGroup::set_node_position(int in_id_arg, const Vector2 &in_position) {
	graph->set_node_position(in_id_arg, in_position);
}

Vector2 VisualShaderGroup::get_node_position(int in_id_arg) const {
	return graph->get_node_position(in_id_arg);
}

Ref<VisualShaderNode> VisualShaderGroup::get_node(int in_id_arg) const {
	return graph->get_node(in_id_arg);
}

Vector<int> VisualShaderGroup::get_node_ids() const {
	return graph->get_node_ids();
}

int VisualShaderGroup::get_valid_node_id() const {
	return graph->get_valid_node_id();
}

int VisualShaderGroup::find_node_id(const Ref<VisualShaderNode> &in_node_arg) const {
	return graph->find_node_id(in_node_arg);
}

void VisualShaderGroup::remove_node(int in_id_arg) {
	graph->remove_node(in_id_arg);
}

void VisualShaderGroup::replace_node(int in_id_arg, const StringName &in_new_class) {
	graph->replace_node(in_id_arg, in_new_class);
}

bool VisualShaderGroup::are_nodes_connected(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	return graph->are_nodes_connected(in_from_node, in_from_port, in_to_node, in_to_port);
}

bool VisualShaderGroup::is_node_reachable(int in_from, int in_target) const {
	return graph->is_node_reachable(in_from, in_target);
}

bool VisualShaderGroup::can_connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	return graph->can_connect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

Error VisualShaderGroup::connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	return graph->connect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

void VisualShaderGroup::disconnect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	graph->disconnect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

void VisualShaderGroup::connect_nodes_forced(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	graph->connect_nodes_forced(in_from_node, in_from_port, in_to_node, in_to_port);
}

bool VisualShaderGroup::is_port_types_compatible(int in_a_arg, int in_b_arg) const {
	return graph->is_port_types_compatible(in_a_arg, in_b_arg);
}

void VisualShaderGroup::attach_node_to_frame(int in_node_arg, int in_frame_arg) {
	graph->attach_node_to_frame(in_node_arg, in_frame_arg);
}

void VisualShaderGroup::detach_node_from_frame(int in_node_arg) {
	graph->detach_node_from_frame(in_node_arg);
}

String VisualShaderGroup::get_reroute_parameter_name(int in_reroute_node) const {
	return graph->get_reroute_parameter_name(in_reroute_node);
}

TypedArray<Dictionary> VisualShaderGroup::_get_node_connections() const {
	TypedArray<Dictionary> ret;
	for (const ShaderGraph::Connection &E : graph->get_connections()) {
		Dictionary d;
		d["from_node"] = E.from_node;
		d["from_port"] = E.from_port;
		d["to_node"] = E.to_node;
		d["to_port"] = E.to_port;
		ret.push_back(d);
	}
	return ret;
}

void VisualShaderGroup::get_node_connections(List<ShaderGraph::Connection> *out_connections) const {
	graph->get_node_connections(out_connections);
}

String VisualShaderGroup::generate_preview_shader(int in_node_arg, int in_port_arg, Vector<ShaderGraph::DefaultTextureParam> &out_default_tex_params) const {
	return graph->generate_preview_shader(in_node_arg, in_port_arg, out_default_tex_params);
}

void VisualShaderGroup::create_default_nodes() {
	Ref<VisualShaderNodeGroupInput> input_node;
	input_node.instantiate();
	input_node->set_group(this);
	graph->add_node(input_node, Vector2(0, 150), graph->get_valid_node_id());

	Ref<VisualShaderNodeGroupOutput> output_node;
	output_node.instantiate();
	output_node->set_group(this);
	graph->add_node(output_node, Vector2(400, 150), graph->get_valid_node_id());
}

VisualShaderGroup::VisualShaderGroup() {
	graph.instantiate();
	graph->connect("graph_changed", member_callable(this, &VisualShaderGroup::_queue_update));

	group_name = "NodeGroup";

	input_port_property_helper.setup_for_instance(input_port_base_property_helper, this);
	output_port_property_helper.setup_for_instance(output_port_base_property_helper, this);
}

////////////// Group

void VisualShaderNodeGroup::_update_default_input_values() {
	for (int i = 0; i < get_input_port_count(); i++) {
		const PortType type = get_input_port_type(i);
		const Variant default_value_variant = VisualShaderNode::get_port_type_default_value_variant(type);
		if (!default_input_values.has(i) ||
				default_value_variant.get_type() != default_input_values[i].get_type()) {
			set_input_port_default_value(i, default_value_variant);
		}
	}
}

void VisualShaderNodeGroup::_on_group_changed() {
	_update_default_input_values();
	emit_changed();
}

bool VisualShaderNodeGroup::_has_incompatible_nodes(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (group.is_null()) {
		return false;
	}

	Ref<ShaderGraph> graph = group->get_graph();
	for (const int id : graph->get_node_ids()) {
		Ref<VisualShaderNode> node = graph->get_node(id);
		if (node.is_null()) {
			continue;
		}

		if (!node->is_available(in_mode, in_type_arg)) {
			return true;
		}
	}

	return false;
}

void VisualShaderNodeGroup::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_group", "group"), &VisualShaderNodeGroup::set_group);
	ClassRegistry::bind_method(D_METHOD("get_group"), &VisualShaderNodeGroup::get_group);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "group", PROPERTY_HINT_RESOURCE_TYPE, VisualShaderGroup::get_static_class_name()), "set_group", "get_group");
}

String VisualShaderNodeGroup::get_caption() const {
	if (group.is_null()) {
		return "NodeGroup";
	}
	return group->get_group_name();
}

int VisualShaderNodeGroup::get_input_port_count() const {
	if (group.is_null()) {
		return 0;
	}
	return group->get_input_port_count();
}

VisualShaderNode::PortType VisualShaderNodeGroup::get_input_port_type(int in_port_arg) const {
	if (group.is_null() || in_port_arg < 0 || in_port_arg >= group->get_input_port_count()) {
		return PortType();
	}
	return group->get_input_port_type(in_port_arg);
}

String VisualShaderNodeGroup::get_input_port_name(int in_port_arg) const {
	if (group.is_null() || in_port_arg < 0 || in_port_arg >= group->get_input_port_count()) {
		return String();
	}
	return group->get_input_port_name(in_port_arg);
}

int VisualShaderNodeGroup::get_output_port_count() const {
	if (group.is_null()) {
		return 0;
	}
	return group->get_output_port_count();
}

VisualShaderNode::PortType VisualShaderNodeGroup::get_output_port_type(int in_port_arg) const {
	if (group.is_null() || in_port_arg < 0 || in_port_arg >= group->get_output_port_count()) {
		return PortType();
	}
	return group->get_output_port_type(in_port_arg);
}

String VisualShaderNodeGroup::get_output_port_name(int in_port_arg) const {
	if (group.is_null() || in_port_arg < 0 || in_port_arg >= group->get_output_port_count()) {
		return String();
	}
	return group->get_output_port_name(in_port_arg);
}

bool VisualShaderNodeGroup::is_show_prop_names() const {
	return true;
}

Vector<StringName> VisualShaderNodeGroup::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("group");
	return props;
}

bool VisualShaderNodeGroup::is_use_prop_slots() const {
	return true;
}

void VisualShaderNodeGroup::set_group(const Ref<VisualShaderGroup> &in_group_arg) {
	if (group == in_group_arg) {
		return;
	}

	if (group.is_valid()) {
		group->disconnect_changed(member_callable(this, &VisualShaderNodeGroup::_on_group_changed));
	}
	group = in_group_arg;
	if (group.is_valid()) {
		group->connect_changed(member_callable(this, &VisualShaderNodeGroup::_on_group_changed));
	}
	_on_group_changed();
}

Ref<VisualShaderGroup> VisualShaderNodeGroup::get_group() const {
	return group;
}

String VisualShaderNodeGroup::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (group.is_null()) {
		return String();
	}

	// If the group cannot be used in the current shader context,
	// output default values instead of calling the group function.
	if (!is_available(in_mode, in_type_arg)) {
		String code = String("/* Group: ") + group->get_group_name() + " */\n";
		for (int i = 0; i < group->get_output_port_count(); i++) {
			if (!in_output_vars[i].is_empty()) {
				code += "	" + in_output_vars[i] + " = " +
						get_port_type_default_value_shader_string(group->get_output_port_type(i)) + ";\n";
			}
		}
		return code;
	}

	// Generate the code for the group.
	String code = String("/* Group: ") + group->get_group_name() + " */\n";

	const String func_name = group->get_unique_func_name();
	code += "	" + func_name + "(";

	int param_idx = 0;
	for (int i = 0; i < group->get_input_port_count(); i++) {
		if (i > 0) {
			code += ", ";
		}
		if (group->get_input_port_type(i) == PORT_TYPE_SAMPLER && in_input_vars[i].is_empty()) {
			// Use the default sampler uniform when nothing is connected.
			code += make_unique_id(in_type_arg, in_id_arg, "sampler_" + itos(i));
		} else {
			code += in_input_vars[i];
		}
		param_idx++;
	}

	for (int i = 0; i < group->get_output_port_count(); i++) {
		if (param_idx > 0) {
			code += ", ";
		}
		code += in_output_vars[i];
		param_idx++;
	}

	code += ");\n";

	return code;
}

bool VisualShaderNodeGroup::is_output_port_expandable(int in_port_arg) const {
	return false;
}

String VisualShaderNodeGroup::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	if (group.is_null()) {
		return RTR("No group resource assigned.");
	}

	Vector<String> warnings;

	// Check for missing output node.
	Ref<ShaderGraph> sgraph = group->get_graph();
	int output_node_count = 0;
	Vector<int> node_ids = sgraph->get_node_ids();
	for (int id : node_ids) {
		Ref<VisualShaderNodeGroupOutput> output_node = sgraph->get_node(id);
		if (output_node.is_valid()) {
			output_node_count++;
		}
	}
	if (output_node_count == 0) {
		warnings.push_back(RTR("Group is missing an output node."));
	} else if (output_node_count > 1) {
		warnings.push_back(RTR("Group has multiple output nodes. Only one is allowed."));
	}

	// Check for parameters and varyings.
	// Note: For now they are just forbidden due to the additional complexity of supporting them.
	for (const int id : node_ids) {
		Ref<VisualShaderNodeParameter> param_node = sgraph->get_node(id);
		if (param_node.is_valid()) {
			warnings.push_back(RTR("Parameters are not supported inside groups."));
			break;
		}
	}
	for (const int id : node_ids) {
		Ref<VisualShaderNodeVarying> varying_node = sgraph->get_node(id);
		if (varying_node.is_valid()) {
			warnings.push_back(RTR("Varyings are not supported inside groups."));
			break;
		}
	}

	// Check for nodes incompatible with the current shader mode/type.
	if (_has_incompatible_nodes(in_mode, in_type_arg)) {
		warnings.push_back(RTR("Group contains nodes incompatible with the current shader. Outputs will use default values."));
	}

	return String("\n").join(warnings);
}

bool VisualShaderNodeGroup::is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	return !_has_incompatible_nodes(in_mode, in_type_arg);
}

VisualShaderNodeGroup::VisualShaderNodeGroup() {
	simple_decl = false;
}

void VisualShaderNodeGroupInput::set_group(VisualShaderGroup *in_group_arg) {
	group = in_group_arg;
}

VisualShaderGroup *VisualShaderNodeGroupInput::get_group() const {
	return group;
}

int VisualShaderNodeGroupInput::get_input_port_count() const {
	return 0;
}

VisualShaderNode::PortType VisualShaderNodeGroupInput::get_input_port_type(int in_port_arg) const {
	return PortType();
}

String VisualShaderNodeGroupInput::get_input_port_name(int in_port_arg) const {
	return String();
}

int VisualShaderNodeGroupInput::get_output_port_count() const {
	if (!group) {
		return 0;
	}
	return group->get_input_port_count();
}

VisualShaderNode::PortType VisualShaderNodeGroupInput::get_output_port_type(int in_port_arg) const {
	if (!group) {
		return PortType();
	}
	return group->get_input_port_type(in_port_arg);
}

String VisualShaderNodeGroupInput::get_output_port_name(int in_port_arg) const {
	if (!group) {
		return String();
	}
	return group->get_input_port_name(in_port_arg);
}

bool VisualShaderNodeGroupInput::is_output_port_expandable(int in_port_arg) const {
	return false;
}

String VisualShaderNodeGroupInput::get_caption() const {
	return "Group Input";
}

String VisualShaderNodeGroupInput::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	RETURN_VALUE_IF_NULL(group, "");

	String code;
	for (int i = 0; i < group->get_input_port_count(); i++) {
		if (group->get_input_port_type(i) == PORT_TYPE_SAMPLER) {
			continue;
		}
		if (in_for_preview) {
			// When generating preview shaders, we use default values instead of the group input port names
			// since the port names are not valid identifiers in the preview context.
			// TODO: Consider using the inputs of the VisualShaderNodeGroup the user clicked to edit the group? (essentially merging inner and outer preview shaders)
			code += "	" + in_output_vars[i] + " = " + VisualShaderNode::get_port_type_default_value_shader_string(group->get_input_port_type(i)) + ";\n";
		} else {
			code += "	" + in_output_vars[i] + " = " + "p_" + group->get_input_port_name(i) + ";\n";
		}
	}
	return code;
}

Vector<StringName> VisualShaderNodeGroupInput::get_editable_properties() const {
	return Vector<StringName>();
}

void VisualShaderNodeGroupOutput::_group_changed() {
	// Set default values if they don't exist or if the type doesn't match the port type anymore.
	for (int i = 0; i < get_input_port_count(); i++) {
		const PortType type = get_input_port_type(i);
		const Variant default_value_variant = VisualShaderNode::get_port_type_default_value_variant(type);
		if (!default_input_values.has(i) ||
				default_value_variant.get_type() != default_input_values[i].get_type()) {
			set_input_port_default_value(i, default_value_variant);
		}
	}
}

void VisualShaderNodeGroupOutput::set_group(VisualShaderGroup *in_group_arg) {
	if (group == in_group_arg) {
		return;
	}

	if (group) {
		group->disconnect_changed(member_callable(this, &VisualShaderNodeGroupOutput::_group_changed));
	}

	group = in_group_arg;

	if (group) {
		group->connect_changed(member_callable(this, &VisualShaderNodeGroupOutput::_group_changed));
	}
	emit_changed();
}

VisualShaderGroup *VisualShaderNodeGroupOutput::get_group() const {
	return group;
}

int VisualShaderNodeGroupOutput::get_input_port_count() const {
	if (!group) {
		return 0;
	}
	return group->get_output_port_count();
}

VisualShaderNode::PortType VisualShaderNodeGroupOutput::get_input_port_type(int in_port_arg) const {
	if (!group) {
		return PortType();
	}
	return group->get_output_port_type(in_port_arg);
}

String VisualShaderNodeGroupOutput::get_input_port_name(int in_port_arg) const {
	if (!group) {
		return String();
	}
	return group->get_output_port_name(in_port_arg);
}

int VisualShaderNodeGroupOutput::get_output_port_count() const {
	return 0;
}

VisualShaderNode::PortType VisualShaderNodeGroupOutput::get_output_port_type(int in_port_arg) const {
	return PortType();
}

String VisualShaderNodeGroupOutput::get_output_port_name(int in_port_arg) const {
	return String();
}

String VisualShaderNodeGroupOutput::get_caption() const {
	return "Group Output";
}

String VisualShaderNodeGroupOutput::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	RETURN_VALUE_IF_NULL(group, String());

	String code;
	for (int i = 0; i < group->get_output_port_count(); i++) {
		if (in_input_vars[i].is_empty()) {
			continue;
		}
		code += "	p_" + group->get_output_port_name(i) + " = " + in_input_vars[i] + ";\n";
	}
	return code;
}
