/**************************************************************************/
/*  shader_graph.cpp                                                      */

#include "shader_graph.h"

#include "visual_shader.h"
#include "visual_shader_group.h"
#include "vs_nodes/visual_shader_nodes.h"

#include "core/containers/rb_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"

void ShaderGraph::_node_changed() {
	emit_signal(CACHED_NAME("graph_changed"));
}

void ShaderGraph::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_node", "node", "position", "id"), &ShaderGraph::add_node);

	ClassRegistry::bind_method(D_METHOD("set_node_position", "id", "position"), &ShaderGraph::set_node_position);

	ClassRegistry::bind_method(D_METHOD("remove_node", "id"), &ShaderGraph::remove_node);
	ClassRegistry::bind_method(D_METHOD("replace_node", "id", "new_class"), &ShaderGraph::replace_node);

	ClassRegistry::bind_method(D_METHOD("connect_nodes", "from_node", "from_port", "to_node", "to_port"), &ShaderGraph::connect_nodes);
	ClassRegistry::bind_method(D_METHOD("disconnect_nodes", "from_node", "from_port", "to_node", "to_port"), &ShaderGraph::disconnect_nodes);
	ClassRegistry::bind_method(D_METHOD("connect_nodes_forced", "from_node", "from_port", "to_node", "to_port"), &ShaderGraph::connect_nodes_forced);

	ClassRegistry::bind_method(D_METHOD("attach_node_to_frame", "id", "frame"), &ShaderGraph::attach_node_to_frame);
	ClassRegistry::bind_method(D_METHOD("detach_node_from_frame", "id"), &ShaderGraph::detach_node_from_frame);

	ADD_SIGNAL(MethodInfo("graph_changed"));
}

void ShaderGraph::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	get_graph_property_list(in_list_arg);
}

bool ShaderGraph::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String prop_name_str = in_name_arg;
	if (prop_name_str.begins_with("nodes/")) {
		String index = prop_name_str.get_slicec('/', 1);

		if (index == "connections") {
			Vector<int> conns = in_value;
			if (conns.size() % 4 == 0) {
				for (int i = 0; i < conns.size(); i += 4) {
					connect_nodes_forced(conns[i + 0], conns[i + 1], conns[i + 2], conns[i + 3]);
				}
			}
			return true;
		}

		const int id = index.to_int();
		const String node_info = prop_name_str.get_slicec('/', 2);

		if (node_info == "node") {
			add_node(in_value, Vector2(), id);
			return true;
		} else if (node_info == "position") {
			set_node_position(id, in_value);
			return true;
		} else if (node_info == "size") {
			VisualShaderNodeResizableBase *resizable_vn = Object::cast_to<VisualShaderNodeResizableBase>(get_node(id).ptr());
			if (resizable_vn) {
				resizable_vn->set_size(in_value);
				return true;
			}
		} else if (node_info == "input_ports") {
			VisualShaderNodeGroupBase *group_vn = Object::cast_to<VisualShaderNodeGroupBase>(get_node(id).ptr());
			if (group_vn) {
				group_vn->set_inputs(in_value);
				return true;
			}
		} else if (node_info == "output_ports") {
			VisualShaderNodeGroupBase *group_vn = Object::cast_to<VisualShaderNodeGroupBase>(get_node(id).ptr());
			if (group_vn) {
				group_vn->set_outputs(in_value);
				return true;
			}
		} else if (node_info == "expression") {
			VisualShaderNodeExpression *expression_vn = Object::cast_to<VisualShaderNodeExpression>(get_node(id).ptr());
			if (expression_vn) {
				expression_vn->set_expression(in_value);
				return true;
			}
		}
	}
	return false;
}

bool ShaderGraph::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String prop_name = in_name_arg;
	if (prop_name.begins_with("nodes/")) {
		const String index = prop_name.get_slicec('/', 1);
		if (index == "connections") {
			Vector<int> conns;
			for (const ShaderGraph::Connection &E : connections) {
				conns.push_back(E.from_node);
				conns.push_back(E.from_port);
				conns.push_back(E.to_node);
				conns.push_back(E.to_port);
			}

			out_ret = conns;
			return true;
		}

		const int id = index.to_int();
		const String node_info = prop_name.get_slicec('/', 2);

		if (node_info == "node") {
			out_ret = get_node(id);
			return true;
		} else if (node_info == "position") {
			out_ret = get_node_position(id);
			return true;
		} else if (node_info == "size") {
			VisualShaderNodeResizableBase *resizable_vn = Object::cast_to<VisualShaderNodeResizableBase>(get_node(id).ptr());
			if (resizable_vn) {
				out_ret = resizable_vn->get_size();
				return true;
			}
		} else if (node_info == "input_ports") {
			VisualShaderNodeGroupBase *group_vn = Object::cast_to<VisualShaderNodeGroupBase>(get_node(id).ptr());
			if (group_vn) {
				out_ret = group_vn->get_inputs();
				return true;
			}
		} else if (node_info == "output_ports") {
			VisualShaderNodeGroupBase *group_vn = Object::cast_to<VisualShaderNodeGroupBase>(get_node(id).ptr());
			if (group_vn) {
				out_ret = group_vn->get_outputs();
				return true;
			}
		} else if (node_info == "expression") {
			VisualShaderNodeExpression *expression_vn = Object::cast_to<VisualShaderNodeExpression>(get_node(id).ptr());
			if (expression_vn) {
				out_ret = expression_vn->get_expression();
				return true;
			}
		}
	}
	return false;
}

void ShaderGraph::get_graph_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<int, ShaderGraph::Node> &E : nodes) {
		String prop_name = "nodes/";
		prop_name += itos(E.key);

		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, prop_name + "/node", PROPERTY_HINT_RESOURCE_TYPE, VisualShaderNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_ALWAYS_DUPLICATE));
		in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, prop_name + "/position", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));

		if (Object::cast_to<VisualShaderNodeGroupBase>(E.value.node.ptr()) != nullptr) {
			in_list_arg->push_back(PropertyInfo(Variant::VECTOR2, prop_name + "/size", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
			in_list_arg->push_back(PropertyInfo(Variant::STRING, prop_name + "/input_ports", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
			in_list_arg->push_back(PropertyInfo(Variant::STRING, prop_name + "/output_ports", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		}
		if (Object::cast_to<VisualShaderNodeExpression>(E.value.node.ptr()) != nullptr) {
			in_list_arg->push_back(PropertyInfo(Variant::STRING, prop_name + "/expression", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		}
	}
	in_list_arg->push_back(PropertyInfo(Variant::PACKED_INT32_ARRAY, "nodes/connections", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
}

void ShaderGraph::write_node(
		StringBuilder *in_global_code,
		StringBuilder *in_global_code_per_node,
		HashMap<Type, StringBuilder> *in_global_code_per_func,
		StringBuilder &out_code_arg, Vector<ShaderGraph::DefaultTextureParam> &out_def_tex_params,
		const HashMap<ConnectionKey, const List<ShaderGraph::Connection>::Element *> &in_input_connections,
		const HashMap<ConnectionKey, const List<ShaderGraph::Connection>::Element *> &in_output_connections,
		int in_node_arg,
		HashSet<int> &out_processed,
		bool in_for_preview,
		HashSet<StringName> &out_classes,
		Type in_type_arg,
		Shader::Mode in_mode) const {
	const Ref<VisualShaderNode> vsnode = nodes[in_node_arg].node;

	if (vsnode->is_disabled()) {
		out_code_arg += "// " + vsnode->get_caption() + ":" + itos(in_node_arg) + "\n";
		out_code_arg += "// Node is disabled and code is not generated.\n";
		return;
	}

	// Check inputs recursively first.
	int input_count = vsnode->get_input_port_count();
	for (int i = 0; i < input_count; i++) {
		ConnectionKey ck;
		ck.node = in_node_arg;
		ck.port = i;

		if (in_input_connections.has(ck)) {
			int from_node = in_input_connections[ck]->get().from_node;
			if (out_processed.has(from_node)) {
				continue;
			}

			write_node(in_global_code, in_global_code_per_node, in_global_code_per_func, out_code_arg, out_def_tex_params, in_input_connections, in_output_connections, from_node, out_processed, in_for_preview, out_classes, in_type_arg, in_mode);
		}
	}

	// Then this node.

	Vector<ShaderGraph::DefaultTextureParam> params = vsnode->get_default_texture_parameters((VisualShader::Type)in_type_arg, in_node_arg);
	for (int i = 0; i < params.size(); i++) {
		out_def_tex_params.push_back(params[i]);
	}

	Ref<VisualShaderNodeInput> input = vsnode;
	bool skip_global = input.is_valid() && in_for_preview;

	if (!skip_global) {
		Ref<VisualShaderNodeParameter> parameter = vsnode;
		if (!parameter.is_valid() || !parameter->is_global_code_generated()) {
			if (in_global_code) {
				*in_global_code += vsnode->generate_global(in_mode, (VisualShader::Type)in_type_arg, in_node_arg);
			}
		}

		String class_name = vsnode->get_class_name();
		if (class_name == "VisualShaderNodeCustom") {
			class_name = vsnode->get_script_instance()->get_script()->get_path();
		}
		if (!out_classes.has(class_name)) {
			if (in_global_code_per_node) {
				*in_global_code_per_node += vsnode->generate_global_per_node(in_mode, in_node_arg);
			}
			for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
				if (in_global_code_per_func) {
					(*in_global_code_per_func)[Type(i)] += vsnode->generate_global_per_func(in_mode, VisualShader::Type(i), in_node_arg);
				}
			}
			out_classes.insert(class_name);
		}

		// Write node group definitions (global code and function) only once globally.
		Ref<VisualShaderNodeGroup> group_node = vsnode;
		if (group_node.is_valid() && group_node->get_group().is_valid() && in_global_code_per_node) {
			// Groups containing incompatible nodes output default values instead of a function call,
			// so they need no definition. Keep in sync with VisualShaderNodeGroup::generate_code().
			if (group_node->is_available(in_mode, (VisualShader::Type)in_type_arg)) {
				group_node->get_group()->write_definition(in_mode, in_global_code, in_global_code_per_node, in_global_code_per_func, out_def_tex_params, out_classes);
			}
		}
	}

	if (!vsnode->is_code_generated()) { // Just generate globals and ignore locals.
		out_processed.insert(in_node_arg);
		return;
	}

	String node_name = "// " + vsnode->get_caption() + ":" + itos(in_node_arg) + "\n";
	String node_code;
	Vector<String> input_vars;

	input_vars.resize(vsnode->get_input_port_count());
	String *inputs = input_vars.ptrw();

	for (int i = 0; i < input_count; i++) {
		ConnectionKey ck;
		ck.node = in_node_arg;
		ck.port = i;

		if (in_input_connections.has(ck)) {
			// Connected to something, use that output.
			int from_node = in_input_connections[ck]->get().from_node;

			if (nodes[from_node].node->is_disabled()) {
				continue;
			}

			int from_port = in_input_connections[ck]->get().from_port;

			VisualShaderNode::PortType in_type = vsnode->get_input_port_type(i);
			VisualShaderNode::PortType out_type = nodes[from_node].node->get_output_port_type(from_port);

			String src_var = "n_out" + itos(from_node) + "p" + itos(from_port);

			if (in_type == VisualShaderNode::PORT_TYPE_SAMPLER && out_type == VisualShaderNode::PORT_TYPE_SAMPLER) {
				VisualShaderNode *ptr = const_cast<VisualShaderNode *>(nodes[from_node].node.ptr());
				// In preview mode, GroupInput sampler parameters don't exist (no group function).
				Ref<VisualShaderNodeGroupInput> group_input = nodes[from_node].node;
				if (group_input.is_valid() && !in_for_preview) {
					inputs[i] = "p_" + ptr->get_output_port_name(from_port);
				} else if (ptr->has_method("get_input_real_name")) {
					inputs[i] = ptr->call("get_input_real_name");
				} else if (ptr->has_method("get_parameter_name")) {
					inputs[i] = ptr->call("get_parameter_name");
				} else {
					Ref<VisualShaderNodeReroute> reroute = nodes[from_node].node;
					if (reroute.is_valid()) {
						inputs[i] = get_reroute_parameter_name(from_node);
					} else {
						inputs[i] = "";
					}
				}
			} else if (in_type == out_type) {
				inputs[i] = src_var;
			} else {
				switch (in_type) {
					case VisualShaderNode::PORT_TYPE_SCALAR: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = "float(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = "float(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "(" + src_var + " ? 1.0 : 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = src_var + ".x";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
								inputs[i] = src_var + ".x";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = src_var + ".x";
							} break;
							default:
								break;
						}
					} break;
					case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = "int(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = "int(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "(" + src_var + " ? 1 : 0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = "int(" + src_var + ".x)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
								inputs[i] = "int(" + src_var + ".x)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = "int(" + src_var + ".x)";
							} break;
							default:
								break;
						}
					} break;
					case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = "uint(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = "uint(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "(" + src_var + " ? 1u : 0u)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = "uint(" + src_var + ".x)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
								inputs[i] = "uint(" + src_var + ".x)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = "uint(" + src_var + ".x)";
							} break;
							default:
								break;
						}
					} break;
					case VisualShaderNode::PORT_TYPE_BOOLEAN: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = src_var + " > 0.0 ? true : false";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = src_var + " > 0 ? true : false";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = src_var + " > 0u ? true : false";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = "all(bvec2(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
								inputs[i] = "all(bvec3(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = "all(bvec4(" + src_var + "))";
							} break;
							default:
								break;
						}
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = "vec2(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = "vec2(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = "vec2(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "vec2(" + src_var + " ? 1.0 : 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D:
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = "vec2(" + src_var + ".xy)";
							} break;
							default:
								break;
						}
					} break;

					case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = "vec3(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = "vec3(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = "vec3(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "vec3(" + src_var + " ? 1.0 : 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = "vec3(" + src_var + ", 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
								inputs[i] = "vec3(" + src_var + ".xyz)";
							} break;
							default:
								break;
						}
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
						switch (out_type) {
							case VisualShaderNode::PORT_TYPE_SCALAR: {
								inputs[i] = "vec4(" + src_var + ")";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
								inputs[i] = "vec4(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
								inputs[i] = "vec4(float(" + src_var + "))";
							} break;
							case VisualShaderNode::PORT_TYPE_BOOLEAN: {
								inputs[i] = "vec4(" + src_var + " ? 1.0 : 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
								inputs[i] = "vec4(" + src_var + ", 0.0, 0.0)";
							} break;
							case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
								inputs[i] = "vec4(" + src_var + ", 0.0)";
							} break;
							default:
								break;
						}
					} break;
					default:
						break;
				}
			}
		} else {
			if (!vsnode->is_generate_input_var(i)) {
				continue;
			}

			Variant defval = vsnode->get_input_port_default_value(i);
			if (defval.get_type() == Variant::FLOAT) {
				float val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	float " + inputs[i] + " = " + vformat("%.5f", val) + ";\n";
			} else if (defval.get_type() == Variant::INT) {
				int val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				if (vsnode->get_input_port_type(i) == VisualShaderNode::PORT_TYPE_SCALAR_UINT) {
					node_code += "	uint " + inputs[i] + " = " + itos(val) + "u;\n";
				} else {
					node_code += "	int " + inputs[i] + " = " + itos(val) + ";\n";
				}
			} else if (defval.get_type() == Variant::BOOL) {
				bool val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	bool " + inputs[i] + " = " + (val ? "true" : "false") + ";\n";
			} else if (defval.get_type() == Variant::VECTOR2) {
				Vector2 val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	vec2 " + inputs[i] + " = " + vformat("vec2(%.5f, %.5f);\n", val.x, val.y);
			} else if (defval.get_type() == Variant::VECTOR3) {
				Vector3 val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	vec3 " + inputs[i] + " = " + vformat("vec3(%.5f, %.5f, %.5f);\n", val.x, val.y, val.z);
			} else if (defval.get_type() == Variant::VECTOR4) {
				Vector4 val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	vec4 " + inputs[i] + " = " + vformat("vec4(%.5f, %.5f, %.5f, %.5f);\n", val.x, val.y, val.z, val.w);
			} else if (defval.get_type() == Variant::QUATERNION) {
				Quaternion val = defval;
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				node_code += "	vec4 " + inputs[i] + " = " + vformat("vec4(%.5f, %.5f, %.5f, %.5f);\n", val.x, val.y, val.z, val.w);
			} else if (defval.get_type() == Variant::TRANSFORM3D) {
				Transform3D val = defval;
				val.basis.transpose();
				inputs[i] = "n_in" + itos(in_node_arg) + "p" + itos(i);
				Array values;
				for (int j = 0; j < 3; j++) {
					values.push_back(val.basis[j].x);
					values.push_back(val.basis[j].y);
					values.push_back(val.basis[j].z);
				}
				values.push_back(val.origin.x);
				values.push_back(val.origin.y);
				values.push_back(val.origin.z);
				bool err = false;
				node_code += "	mat4 " + inputs[i] + " = " + String("mat4(vec4(%.5f, %.5f, %.5f, 0.0), vec4(%.5f, %.5f, %.5f, 0.0), vec4(%.5f, %.5f, %.5f, 0.0), vec4(%.5f, %.5f, %.5f, 1.0));\n").sprintf(values, &err);
			} else {
				// Will go empty, node is expected to know what it is doing at this point and handle it.
			}
		}
	}

	int output_count = vsnode->get_output_port_count();
	int initial_output_count = output_count;

	HashMap<int, bool> expanded_output_ports;

	for (int i = 0; i < initial_output_count; i++) {
		bool expanded = false;

		if (vsnode->is_output_port_expandable(i) && vsnode->_is_output_port_expanded(i)) {
			expanded = true;

			switch (vsnode->get_output_port_type(i)) {
				case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
					output_count += 2;
				} break;
				case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
					output_count += 3;
				} break;
				case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
					output_count += 4;
				} break;
				default:
					break;
			}
		}
		expanded_output_ports.insert(i, expanded);
	}

	Vector<String> output_vars;
	output_vars.resize(output_count);
	String *outputs = output_vars.ptrw();

	if (vsnode->is_simple_decl()) { // Less code to generate for some simple_decl nodes.
		for (int i = 0, j = 0; i < initial_output_count; i++, j++) {
			String var_name = "n_out" + itos(in_node_arg) + "p" + itos(j);
			switch (vsnode->get_output_port_type(i)) {
				case VisualShaderNode::PORT_TYPE_SCALAR:
					outputs[i] = "float " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_SCALAR_INT:
					outputs[i] = "int " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
					outputs[i] = "uint " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_2D:
					outputs[i] = "vec2 " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_3D:
					outputs[i] = "vec3 " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_4D:
					outputs[i] = "vec4 " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_BOOLEAN:
					outputs[i] = "bool " + var_name;
					break;
				case VisualShaderNode::PORT_TYPE_TRANSFORM:
					outputs[i] = "mat4 " + var_name;
					break;
				default:
					break;
			}
			if (expanded_output_ports[i]) {
				switch (vsnode->get_output_port_type(i)) {
					case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
						j += 2;
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
						j += 3;
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
						j += 4;
					} break;
					default:
						break;
				}
			}
		}

	} else {
		for (int i = 0, j = 0; i < initial_output_count; i++, j++) {
			outputs[i] = "n_out" + itos(in_node_arg) + "p" + itos(j);
			switch (vsnode->get_output_port_type(i)) {
				case VisualShaderNode::PORT_TYPE_SCALAR:
					out_code_arg += "	float " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_SCALAR_INT:
					out_code_arg += "	int " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
					out_code_arg += "	uint " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_2D:
					out_code_arg += "	vec2 " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_3D:
					out_code_arg += "	vec3 " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_VECTOR_4D:
					out_code_arg += "	vec4 " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_BOOLEAN:
					out_code_arg += "	bool " + outputs[i] + ";\n";
					break;
				case VisualShaderNode::PORT_TYPE_TRANSFORM:
					out_code_arg += "	mat4 " + outputs[i] + ";\n";
					break;
				default:
					break;
			}
			if (expanded_output_ports[i]) {
				switch (vsnode->get_output_port_type(i)) {
					case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
						j += 2;
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
						j += 3;
					} break;
					case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
						j += 4;
					} break;
					default:
						break;
				}
			}
		}
	}

	// For group nodes, add default sampler2D uniforms for unconnected sampler group input ports.
	Ref<VisualShaderNodeGroup> group_node = vsnode;
	if (group_node.is_valid() && group_node->get_group().is_valid() && in_global_code) {
		for (int i = 0; i < group_node->get_input_port_count(); i++) {
			if (group_node->get_input_port_type(i) == VisualShaderNode::PORT_TYPE_SAMPLER && inputs[i].is_empty()) {
				String sampler_name = group_node->make_unique_id((VisualShader::Type)in_type_arg, in_node_arg, "sampler_" + itos(i));
				*in_global_code += "uniform sampler2D " + sampler_name + ";\n";
			}
		}
	}

	node_code += vsnode->generate_code(in_mode, (VisualShader::Type)in_type_arg, in_node_arg, inputs, outputs, in_for_preview);
	if (!node_code.is_empty()) {
		out_code_arg += node_name;
		out_code_arg += node_code;
	}

	for (int i = 0; i < output_count; i++) {
		if (expanded_output_ports[i]) {
			switch (vsnode->get_output_port_type(i)) {
				case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
					if (vsnode->is_output_port_connected(i + 1) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 1))) { // red-component
						String r = "n_out" + itos(in_node_arg) + "p" + itos(i + 1);
						out_code_arg += "	float " + r + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".r;\n";
						outputs[i + 1] = r;
					}

					if (vsnode->is_output_port_connected(i + 2) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 2))) { // green-component
						String g = "n_out" + itos(in_node_arg) + "p" + itos(i + 2);
						out_code_arg += "	float " + g + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".g;\n";
						outputs[i + 2] = g;
					}

					i += 2;
				} break;
				case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
					if (vsnode->is_output_port_connected(i + 1) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 1))) { // red-component
						String r = "n_out" + itos(in_node_arg) + "p" + itos(i + 1);
						out_code_arg += "	float " + r + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".r;\n";
						outputs[i + 1] = r;
					}

					if (vsnode->is_output_port_connected(i + 2) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 2))) { // green-component
						String g = "n_out" + itos(in_node_arg) + "p" + itos(i + 2);
						out_code_arg += "	float " + g + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".g;\n";
						outputs[i + 2] = g;
					}

					if (vsnode->is_output_port_connected(i + 3) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 3))) { // blue-component
						String b = "n_out" + itos(in_node_arg) + "p" + itos(i + 3);
						out_code_arg += "	float " + b + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".b;\n";
						outputs[i + 3] = b;
					}

					i += 3;
				} break;
				case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
					if (vsnode->is_output_port_connected(i + 1) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 1))) { // red-component
						String r = "n_out" + itos(in_node_arg) + "p" + itos(i + 1);
						out_code_arg += "	float " + r + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".r;\n";
						outputs[i + 1] = r;
					}

					if (vsnode->is_output_port_connected(i + 2) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 2))) { // green-component
						String g = "n_out" + itos(in_node_arg) + "p" + itos(i + 2);
						out_code_arg += "	float " + g + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".g;\n";
						outputs[i + 2] = g;
					}

					if (vsnode->is_output_port_connected(i + 3) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 3))) { // blue-component
						String b = "n_out" + itos(in_node_arg) + "p" + itos(i + 3);
						out_code_arg += "	float " + b + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".b;\n";
						outputs[i + 3] = b;
					}

					if (vsnode->is_output_port_connected(i + 4) || (in_for_preview && vsnode->get_output_port_for_preview() == (i + 4))) { // alpha-component
						String a = "n_out" + itos(in_node_arg) + "p" + itos(i + 4);
						out_code_arg += "	float " + a + " = n_out" + itos(in_node_arg) + "p" + itos(i) + ".a;\n";
						outputs[i + 4] = a;
					}

					i += 4;
				} break;
				default:
					break;
			}
		}
	}

	if (!node_code.is_empty()) {
		out_code_arg += "\n\n";
	}

	out_processed.insert(in_node_arg);
}

bool ShaderGraph::_check_reroute_subgraph(int in_target_port_type, int in_reroute_node, List<int> *out_visited_reroute_nodes) const {
	// BFS to check whether connecting to the given subgraph (rooted at in_reroute_node) is valid.
	List<int> queue;
	queue.push_back(in_reroute_node);
	if (out_visited_reroute_nodes != nullptr) {
		out_visited_reroute_nodes->push_back(in_reroute_node);
	}
	while (!queue.is_empty()) {
		int current_node_id = queue.front()->get();
		ShaderGraph::Node current_node = nodes[current_node_id];
		queue.pop_front();
		for (const int &next_node_id : current_node.next_connected_nodes) {
			Ref<VisualShaderNodeReroute> next_vsnode = nodes[next_node_id].node;
			if (next_vsnode.is_valid()) {
				queue.push_back(next_node_id);
				if (out_visited_reroute_nodes != nullptr) {
					out_visited_reroute_nodes->push_back(next_node_id);
				}
				continue;
			}
			// Check whether all ports connected with the reroute node are compatible.
			for (const ShaderGraph::Connection &c : connections) {
				VisualShaderNode::PortType to_port_type = nodes[next_node_id].node->get_input_port_type(c.to_port);
				if (c.from_node == current_node_id &&
						c.to_node == next_node_id &&
						!is_port_types_compatible(in_target_port_type, to_port_type)) {
					return false;
				}
			}
		}
	}
	return true;
}

void ShaderGraph::add_node(const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg) {
	RETURN_IF(in_node_arg.is_null());
	RETURN_IF(nodes.has(in_id_arg));

	ShaderGraph::Node n;
	n.node = in_node_arg;
	n.position = in_position;

	Ref<VisualShaderNodeCustom> custom = n.node;
	if (custom.is_valid()) {
		custom->update_ports();
	}

	nodes[in_id_arg] = n;

	n.node->connect_changed(member_callable(this, &ShaderGraph::_node_changed));
	emit_signal(CACHED_NAME("graph_changed"));
}

void ShaderGraph::set_node_position(int in_id_arg, const Vector2 &in_position) {
	RETURN_IF(!nodes.has(in_id_arg));
	nodes[in_id_arg].position = in_position;
}

Vector2 ShaderGraph::get_node_position(int in_id_arg) const {
	RETURN_VALUE_IF(!nodes.has(in_id_arg), Vector2());
	return nodes[in_id_arg].position;
}

Ref<VisualShaderNode> ShaderGraph::get_node(int in_id_arg) const {
	if (!nodes.has(in_id_arg)) {
		return Ref<VisualShaderNode>();
	}
	RETURN_VALUE_IF(!nodes.has(in_id_arg), Ref<VisualShaderNode>());
	return nodes[in_id_arg].node;
}

Vector<int> ShaderGraph::get_node_ids() const {
	Vector<int> ret;
	for (const KeyValue<int, ShaderGraph::Node> &E : nodes) {
		ret.push_back(E.key);
	}

	return ret;
}

int ShaderGraph::get_valid_node_id() const {
	return nodes.size() ? nodes.back()->key() + 1 : 0;
}

int ShaderGraph::find_node_id(const Ref<VisualShaderNode> &in_node_arg) const {
	for (const KeyValue<int, ShaderGraph::Node> &E : nodes) {
		if (E.value.node == in_node_arg) {
			return E.key;
		}
	}

	return NODE_ID_INVALID;
}

void ShaderGraph::remove_node(int in_id_arg) {
	RETURN_IF(!nodes.has(in_id_arg));

	// Removed nodes can outlive the graph entry, e.g. when undo/redo holds a reference.
	nodes[in_id_arg].node->disconnect_changed(member_callable(this, &ShaderGraph::_node_changed));

	nodes.erase(in_id_arg);

	for (List<ShaderGraph::Connection>::Element *E = connections.front(); E;) {
		List<ShaderGraph::Connection>::Element *N = E->next();
		const ShaderGraph::Connection &connection = E->get();
		if (connection.from_node == in_id_arg || connection.to_node == in_id_arg) {
			if (connection.from_node == in_id_arg && nodes.has(connection.to_node)) {
				nodes[connection.to_node].prev_connected_nodes.erase(in_id_arg);
				nodes[connection.to_node].node->set_input_port_connected(connection.to_port, false);
			} else if (connection.to_node == in_id_arg && nodes.has(connection.from_node)) {
				nodes[connection.from_node].next_connected_nodes.erase(in_id_arg);
				nodes[connection.from_node].node->set_output_port_connected(connection.from_port, false);
			}
			connections.erase(E);
		}
		E = N;
	}

	emit_signal(CACHED_NAME("graph_changed"));
}

void ShaderGraph::replace_node(int in_id_arg, const StringName &in_new_class) {
	RETURN_IF(!nodes.has(in_id_arg));

	if (nodes[in_id_arg].node->get_class_name() == in_new_class) {
		return;
	}
	VisualShaderNode *vsn = Object::cast_to<VisualShaderNode>(ClassRegistry::instantiate(in_new_class));
	VisualShaderNode *prev_vsn = nodes[in_id_arg].node.ptr();

	// Update connection data.
	for (int i = 0; i < vsn->get_output_port_count(); i++) {
		if (i < prev_vsn->get_output_port_count()) {
			if (prev_vsn->is_output_port_connected(i)) {
				vsn->set_output_port_connected(i, true);
			}

			if (prev_vsn->is_output_port_expandable(i) && prev_vsn->_is_output_port_expanded(i) && vsn->is_output_port_expandable(i)) {
				vsn->_set_output_port_expanded(i, true);

				int component_count = 0;
				switch (prev_vsn->get_output_port_type(i)) {
					case VisualShaderNode::PORT_TYPE_VECTOR_2D:
						component_count = 2;
						break;
					case VisualShaderNode::PORT_TYPE_VECTOR_3D:
						component_count = 3;
						break;
					case VisualShaderNode::PORT_TYPE_VECTOR_4D:
						component_count = 4;
						break;
					default:
						break;
				}

				for (int j = 0; j < component_count; j++) {
					int sub_port = i + 1 + j;

					if (prev_vsn->is_output_port_connected(sub_port)) {
						vsn->set_output_port_connected(sub_port, true);
					}
				}

				i += component_count;
			}
		} else {
			break;
		}
	}

	nodes[in_id_arg].node->disconnect_changed(member_callable(this, &ShaderGraph::_node_changed));
	nodes[in_id_arg].node = Ref<VisualShaderNode>(vsn);
	nodes[in_id_arg].node->connect_changed(member_callable(this, &ShaderGraph::_node_changed));

	emit_signal(CACHED_NAME("graph_changed"));
}

bool ShaderGraph::are_nodes_connected(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	for (const ShaderGraph::Connection &E : connections) {
		if (E.from_node == in_from_node && E.from_port == in_from_port && E.to_node == in_to_node && E.to_port == in_to_port) {
			return true;
		}
	}

	return false;
}

// Each node is visited once. Walking every path takes exponential time in a graph of diamonds.
bool ShaderGraph::is_node_reachable(int in_from, int in_target) const {
	HashSet<int> visited;
	LocalVector<int> pending;
	pending.push_back(in_from);
	while (!pending.is_empty()) {
		const int id = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);
		for (const int &previous : nodes[id].prev_connected_nodes) {
			if (previous == in_target) {
				return true;
			}
			if (!visited.has(previous)) {
				visited.insert(previous);
				pending.push_back(previous);
			}
		}
	}
	return false;
}

// Code generation follows connections backwards and never returns from a loop.
bool ShaderGraph::_makes_loop(int in_from_node, int in_to_node) const {
	return in_from_node == in_to_node || is_node_reachable(in_from_node, in_to_node);
}

bool ShaderGraph::can_connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	if (!nodes.has(in_from_node)) {
		return false;
	}

	if (in_from_node == in_to_node) {
		return false;
	}

	if (in_from_port < 0 || in_from_port >= nodes[in_from_node].node->get_expanded_output_port_count()) {
		return false;
	}

	if (!nodes.has(in_to_node)) {
		return false;
	}

	if (in_to_port < 0 || in_to_port >= nodes[in_to_node].node->get_input_port_count()) {
		return false;
	}

	VisualShaderNode::PortType from_port_type = nodes[in_from_node].node->get_output_port_type(in_from_port);
	VisualShaderNode::PortType to_port_type = nodes[in_to_node].node->get_input_port_type(in_to_port);

	Ref<VisualShaderNodeReroute> to_node_reroute = nodes[in_to_node].node;
	if (to_node_reroute.is_valid()) {
		if (!_check_reroute_subgraph(from_port_type, in_to_node)) {
			return false;
		}
	} else if (!is_port_types_compatible(from_port_type, to_port_type)) {
		return false;
	}

	for (const ShaderGraph::Connection &E : connections) {
		if (E.from_node == in_from_node && E.from_port == in_from_port && E.to_node == in_to_node && E.to_port == in_to_port) {
			return false;
		}
	}

	if (is_node_reachable(in_from_node, in_to_node)) {
		return false;
	}
	return true;
}

Error ShaderGraph::connect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	RETURN_VALUE_IF(!nodes.has(in_from_node), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_BAD_INDEX(in_from_port, nodes[in_from_node].node->get_expanded_output_port_count(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF(!nodes.has(in_to_node), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_BAD_INDEX(in_to_port, nodes[in_to_node].node->get_input_port_count(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_MSG(_makes_loop(in_from_node, in_to_node), ERR_INVALID_PARAMETER, "A connection cannot make a loop.");

	Ref<VisualShaderNodeReroute> from_node_reroute = nodes[in_from_node].node;
	Ref<VisualShaderNodeReroute> to_node_reroute = nodes[in_to_node].node;

	// Allow connection with incompatible port types only if the reroute node isn't connected to anything.
	VisualShaderNode::PortType from_port_type = nodes[in_from_node].node->get_output_port_type(in_from_port);
	VisualShaderNode::PortType to_port_type = nodes[in_to_node].node->get_input_port_type(in_to_port);
	bool port_types_are_compatible = is_port_types_compatible(from_port_type, to_port_type);

	if (to_node_reroute.is_valid()) {
		List<int> visited_reroute_nodes;
		port_types_are_compatible = _check_reroute_subgraph(from_port_type, in_to_node, &visited_reroute_nodes);
		if (port_types_are_compatible) {
			// Set the port type of all reroute nodes.
			for (const int &E : visited_reroute_nodes) {
				Ref<VisualShaderNodeReroute> reroute_node = nodes[E].node;
				reroute_node->_set_port_type(from_port_type);
			}
		}
	} else if (from_node_reroute.is_valid() && !from_node_reroute->is_input_port_connected(0)) {
		from_node_reroute->_set_port_type(to_port_type);
		port_types_are_compatible = true;
	}

	RETURN_VALUE_IF_MSG(!port_types_are_compatible, ERR_INVALID_PARAMETER, "Incompatible port types.");

	for (const ShaderGraph::Connection &E : connections) {
		if (E.from_node == in_from_node && E.from_port == in_from_port && E.to_node == in_to_node && E.to_port == in_to_port) {
			RETURN_VALUE_AFTER_ERROR(ERR_ALREADY_EXISTS);
		}
	}

	ShaderGraph::Connection c;
	c.from_node = in_from_node;
	c.from_port = in_from_port;
	c.to_node = in_to_node;
	c.to_port = in_to_port;
	connections.push_back(c);
	nodes[in_from_node].next_connected_nodes.push_back(in_to_node);
	nodes[in_to_node].prev_connected_nodes.push_back(in_from_node);
	nodes[in_from_node].node->set_output_port_connected(in_from_port, true);
	nodes[in_to_node].node->set_input_port_connected(in_to_port, true);

	emit_signal(CACHED_NAME("graph_changed"));

	return OK;
}

void ShaderGraph::disconnect_nodes(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	for (List<ShaderGraph::Connection>::Element *E = connections.front(); E; E = E->next()) {
		if (E->get().from_node == in_from_node && E->get().from_port == in_from_port && E->get().to_node == in_to_node && E->get().to_port == in_to_port) {
			connections.erase(E);
			if (nodes.has(in_from_node) && nodes[in_from_node].node.is_valid()) {
				nodes[in_from_node].next_connected_nodes.erase(in_to_node);
				nodes[in_from_node].node->set_output_port_connected(in_from_port, false);
			}
			if (nodes.has(in_to_node) && nodes[in_to_node].node.is_valid()) {
				nodes[in_to_node].prev_connected_nodes.erase(in_from_node);
				nodes[in_to_node].node->set_input_port_connected(in_to_port, false);
			}

			emit_signal(CACHED_NAME("graph_changed"));
			return;
		}
	}
}

void ShaderGraph::connect_nodes_forced(int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	RETURN_IF(!nodes.has(in_from_node));
	RETURN_IF_BAD_INDEX(in_from_port, nodes[in_from_node].node->get_expanded_output_port_count());
	RETURN_IF(!nodes.has(in_to_node));
	RETURN_IF_BAD_INDEX(in_to_port, nodes[in_to_node].node->get_input_port_count());

	for (const ShaderGraph::Connection &E : connections) {
		if (E.from_node == in_from_node && E.from_port == in_from_port && E.to_node == in_to_node && E.to_port == in_to_port) {
			return;
		}
	}
	RETURN_IF_MSG(_makes_loop(in_from_node, in_to_node), "A connection cannot make a loop.");

	ShaderGraph::Connection c;
	c.from_node = in_from_node;
	c.from_port = in_from_port;
	c.to_node = in_to_node;
	c.to_port = in_to_port;
	connections.push_back(c);
	nodes[in_from_node].next_connected_nodes.push_back(in_to_node);
	nodes[in_to_node].prev_connected_nodes.push_back(in_from_node);
	nodes[in_from_node].node->set_output_port_connected(in_from_port, true);
	nodes[in_to_node].node->set_input_port_connected(in_to_port, true);

	emit_signal(CACHED_NAME("graph_changed"));
}

bool ShaderGraph::is_port_types_compatible(int in_a_arg, int in_b_arg) const {
	return MAX(0, in_a_arg - (int)VisualShaderNode::PORT_TYPE_BOOLEAN) == (MAX(0, in_b_arg - (int)VisualShaderNode::PORT_TYPE_BOOLEAN));
}

void ShaderGraph::attach_node_to_frame(int in_node_arg, int in_frame_arg) {
	RETURN_IF(!nodes.has(in_node_arg));
	RETURN_IF(!nodes.has(in_frame_arg));

	nodes[in_node_arg].node->set_frame(in_frame_arg);

	Ref<VisualShaderNodeFrame> vsnode_frame = nodes[in_frame_arg].node;
	if (vsnode_frame.is_valid()) {
		vsnode_frame->add_attached_node(in_node_arg);
	}
}

void ShaderGraph::detach_node_from_frame(int in_node_arg) {
	RETURN_IF(!nodes.has(in_node_arg));

	// Looking up an id that is not there adds an empty node.
	const int parent_frame_id = nodes[in_node_arg].node->get_frame();
	if (nodes.has(parent_frame_id)) {
		Ref<VisualShaderNodeFrame> vsnode_frame = nodes[parent_frame_id].node;
		if (vsnode_frame.is_valid()) {
			vsnode_frame->remove_attached_node(in_node_arg);
		}
	}

	nodes[in_node_arg].node->set_frame(-1);
}

String ShaderGraph::get_reroute_parameter_name(int in_reroute_node) const {
	RETURN_VALUE_IF(!nodes.has(in_reroute_node), "");

	const ShaderGraph::Node *node = &nodes[in_reroute_node];
	while (node->prev_connected_nodes.size() > 0) {
		int connected_node_id = node->prev_connected_nodes[0];
		node = &nodes[connected_node_id];
		Ref<VisualShaderNodeParameter> parameter_node = node->node;
		if (parameter_node.is_valid() && parameter_node->get_output_port_type(0) == VisualShaderNode::PORT_TYPE_SAMPLER) {
			return parameter_node->get_parameter_name();
		}
		Ref<VisualShaderNodeInput> input_node = node->node;
		if (input_node.is_valid() && input_node->get_output_port_type(0) == VisualShaderNode::PORT_TYPE_SAMPLER) {
			return input_node->get_input_real_name();
		}
	}
	return "";
}

void ShaderGraph::get_node_connections(List<ShaderGraph::Connection> *out_connections) const {
	for (const ShaderGraph::Connection &conn : connections) {
		out_connections->push_back(conn);
	}
}

bool ShaderGraph::_depends_on_instance_parameter(int in_node_arg, HashSet<int> &out_visited) const {
	if (out_visited.has(in_node_arg)) {
		return false;
	}
	out_visited.insert(in_node_arg);

	const Ref<VisualShaderNodeParameter> parameter_node = get_node_unchecked(in_node_arg);
	if (parameter_node.is_valid() && parameter_node->get_qualifier() == VisualShaderNodeParameter::QUAL_INSTANCE) {
		return true;
	}

	for (const int prev_node : get_prev_connected_node_ids(in_node_arg)) {
		if (_depends_on_instance_parameter(prev_node, out_visited)) {
			return true;
		}
	}

	return false;
}

bool ShaderGraph::depends_on_instance_parameter(int in_node_arg) const {
	RETURN_VALUE_IF(!nodes.has(in_node_arg), false);

	HashSet<int> visited;
	return _depends_on_instance_parameter(in_node_arg, visited);
}

String ShaderGraph::generate_preview_shader(int in_node_arg, int in_port_arg, Vector<DefaultTextureParam> &out_default_tex_params, const String &in_additional_global_code) const {
	Ref<VisualShaderNode> node = get_node(in_node_arg);
	RETURN_VALUE_IF(node.is_null(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, node->get_expanded_output_port_count(), String());
	RETURN_VALUE_IF(node->get_output_port_type(in_port_arg) == VisualShaderNode::PORT_TYPE_TRANSFORM, String());

	StringBuilder global_code;
	StringBuilder global_code_per_node;
	HashMap<ShaderGraph::Type, StringBuilder> global_code_per_func;
	StringBuilder shader_code;
	HashSet<StringName> classes;

	global_code += String() + "shader_type canvas_item;\n";
	global_code += "\n";

	String global_expressions;
	int index = 0;
	for (const KeyValue<int, ShaderGraph::Node> &E : nodes) {
		Ref<VisualShaderNodeGlobalExpression> global_expression = E.value.node;
		if (global_expression.is_valid()) {
			String expr = "";
			expr += "// " + global_expression->get_caption() + ":" + itos(index++) + "\n";
			// Use TYPE_MAX/MODE_MAX for preview since we're not in a specific shader context.
			expr += global_expression->generate_global(Shader::MODE_MAX, VisualShader::TYPE_MAX, -1);
			expr = expr.replace("\n", "\n	");
			expr += "\n";
			global_expressions += expr;
		}
	}

	global_code += global_expressions;
	global_code += in_additional_global_code;

	// Make it faster to go around through shader.
	HashMap<ShaderGraph::ConnectionKey, const List<ShaderGraph::Connection>::Element *> input_connections;
	HashMap<ShaderGraph::ConnectionKey, const List<ShaderGraph::Connection>::Element *> output_connections;

	for (const List<ShaderGraph::Connection>::Element *E = connections.front(); E; E = E->next()) {
		ShaderGraph::ConnectionKey from_key;
		from_key.node = E->get().from_node;
		from_key.port = E->get().from_port;

		output_connections.insert(from_key, E);

		ShaderGraph::ConnectionKey to_key;
		to_key.node = E->get().to_node;
		to_key.port = E->get().to_port;

		input_connections.insert(to_key, E);
	}

	shader_code += "\nvoid fragment() {\n";

	HashSet<int> processed;
	write_node(&global_code, &global_code_per_node, &global_code_per_func, shader_code, out_default_tex_params, input_connections, output_connections, in_node_arg, processed, true, classes);

	switch (node->get_output_port_type(in_port_arg)) {
		case VisualShaderNode::PORT_TYPE_SCALAR: {
			shader_code += "	COLOR.rgb = vec3(n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + ");\n";
		} break;
		case VisualShaderNode::PORT_TYPE_SCALAR_INT: {
			shader_code += "	COLOR.rgb = vec3(float(n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + "));\n";
		} break;
		case VisualShaderNode::PORT_TYPE_SCALAR_UINT: {
			shader_code += "	COLOR.rgb = vec3(float(n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + "));\n";
		} break;
		case VisualShaderNode::PORT_TYPE_BOOLEAN: {
			shader_code += "	COLOR.rgb = vec3(n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + " ? 1.0 : 0.0);\n";
		} break;
		case VisualShaderNode::PORT_TYPE_VECTOR_2D: {
			shader_code += "	COLOR.rgb = vec3(n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + ", 0.0);\n";
		} break;
		case VisualShaderNode::PORT_TYPE_VECTOR_3D: {
			shader_code += "	COLOR.rgb = n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + ";\n";
		} break;
		case VisualShaderNode::PORT_TYPE_VECTOR_4D: {
			shader_code += "	COLOR = n_out" + itos(in_node_arg) + "p" + itos(in_port_arg) + ";\n";
		} break;
		default: {
			shader_code += "	COLOR.rgb = vec3(0.0);\n";
		} break;
	}

	shader_code += "}\n";
	global_code += "\n\n";
	String final_code = global_code;
	final_code += global_code_per_node;
	final_code += shader_code;
	return final_code;
}

String ShaderGraph::validate_port_name(const String &in_port_name, VisualShaderNode *in_node_arg, int in_port_id, bool in_output) const {
	if (in_port_name.is_empty()) {
		return String();
	}

	// Port names are used as identifiers in the generated shader code.
	const String port_name = in_port_name.validate_ascii_identifier();

	for (int i = 0; i < in_node_arg->get_input_port_count(); i++) {
		if (!in_output && i == in_port_id) {
			continue;
		}
		if (port_name == in_node_arg->get_input_port_name(i)) {
			return String();
		}
	}
	for (int i = 0; i < in_node_arg->get_output_port_count(); i++) {
		if (in_output && i == in_port_id) {
			continue;
		}
		if (port_name == in_node_arg->get_output_port_name(i)) {
			return String();
		}
	}

	return port_name;
}
