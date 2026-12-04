/**************************************************************************/
/*  visual_shader.cpp                                                     */

#include "visual_shader.h"

#include "shader_graph.h"
#include "vs_nodes/visual_shader_nodes.h"
#include "vs_nodes/visual_shader_particle_nodes.h"

#include "core/config/engine.h"
#include "core/containers/rb_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/variant/variant_utility.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_types.h"

void VisualShaderNode::set_id_scope(const String &in_scope) {
	id_scope = in_scope;
}

String VisualShaderNode::make_unique_id(VisualShader::Type in_type_arg, int in_id_arg, const String &in_name_arg) const {
	static const char *typepf[VisualShader::TYPE_MAX + 1] = { "vtx", "frg", "lgt", "start", "process", "collide", "start_custom", "process_custom", "sky", "fog", "texture_blit", "group" };
	const bool scoped = in_type_arg == VisualShader::TYPE_MAX && !id_scope.is_empty();
	return in_name_arg + "_" + (scoped ? id_scope : String(typepf[in_type_arg])) + "_" + itos(in_id_arg);
}

String VisualShaderNode::get_port_type_shader_string(PortType in_type_arg) {
	switch (in_type_arg) {
		case PORT_TYPE_SCALAR:
			return "float";
		case PORT_TYPE_SCALAR_INT:
			return "int";
		case PORT_TYPE_SCALAR_UINT:
			return "uint";
		case PORT_TYPE_VECTOR_2D:
			return "vec2";
		case PORT_TYPE_VECTOR_3D:
			return "vec3";
		case PORT_TYPE_VECTOR_4D:
			return "vec4";
		case PORT_TYPE_BOOLEAN:
			return "bool";
		case PORT_TYPE_TRANSFORM:
			return "mat4";
		case PORT_TYPE_SAMPLER:
			return "sampler2D";
		case PORT_TYPE_MAX:
		default:
			RETURN_VALUE_AFTER_ERROR_MSG("", "Invalid port type.");
	}
}

String VisualShaderNode::get_port_type_default_value_shader_string(PortType in_type_arg) {
	switch (in_type_arg) {
		case PORT_TYPE_SCALAR:
			return "0.0";
		case PORT_TYPE_SCALAR_INT:
			return "0";
		case PORT_TYPE_SCALAR_UINT:
			return "0u";
		case PORT_TYPE_VECTOR_2D:
			return "vec2(0.0)";
		case PORT_TYPE_VECTOR_3D:
			return "vec3(0.0)";
		case PORT_TYPE_VECTOR_4D:
			return "vec4(0.0)";
		case PORT_TYPE_BOOLEAN:
			return "false";
		case PORT_TYPE_TRANSFORM:
			return "mat4(1.0)";
		default:
			return "0.0";
	}
}

Variant VisualShaderNode::get_port_type_default_value_variant(PortType in_type_arg) {
	switch (in_type_arg) {
		case PORT_TYPE_SCALAR:
			return 0.0;
		case PORT_TYPE_SCALAR_INT:
			return 0;
		case PORT_TYPE_SCALAR_UINT:
			return 0u;
		case PORT_TYPE_VECTOR_2D:
			return Vector2();
		case PORT_TYPE_VECTOR_3D:
			return Vector3();
		case PORT_TYPE_VECTOR_4D:
			return Vector4();
		case PORT_TYPE_BOOLEAN:
			return false;
		case PORT_TYPE_TRANSFORM:
			return Transform3D();
		default:
			return Variant();
	}
}

const char *VisualShaderNode::get_port_type_icon_name(PortType in_type_arg) {
	static const char *icon_names[PORT_TYPE_MAX] = {
		"float", "int", "uint", "Vector2", "Vector3", "Vector4", "bool", "Transform3D", "ImageTexture"
	};
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, PORT_TYPE_MAX, nullptr);
	return icon_names[in_type_arg];
}

bool VisualShaderNode::is_simple_decl() const {
	return simple_decl;
}

int VisualShaderNode::get_default_input_port(PortType in_type_arg) const {
	return 0;
}

void VisualShaderNode::set_output_port_for_preview(int in_index) {
	port_preview = in_index;
}

int VisualShaderNode::get_output_port_for_preview() const {
	return port_preview;
}

void VisualShaderNode::set_input_port_default_value(int in_port_arg, const Variant &in_value, const Variant &in_prev_value) {
	Variant value = in_value;

	if (in_prev_value.get_type() != Variant::NIL) {
		switch (in_value.get_type()) {
			case Variant::FLOAT: {
				switch (in_prev_value.get_type()) {
					case Variant::INT: {
						value = (float)in_prev_value;
					} break;
					case Variant::FLOAT: {
						value = in_prev_value;
					} break;
					case Variant::VECTOR2: {
						Vector2 pv = in_prev_value;
						value = pv.x;
					} break;
					case Variant::VECTOR3: {
						Vector3 pv = in_prev_value;
						value = pv.x;
					} break;
					case Variant::QUATERNION: {
						Quaternion pv = in_prev_value;
						value = pv.x;
					} break;
					default:
						break;
				}
			} break;
			case Variant::INT: {
				switch (in_prev_value.get_type()) {
					case Variant::INT: {
						value = in_prev_value;
					} break;
					case Variant::FLOAT: {
						value = (int)in_prev_value;
					} break;
					case Variant::VECTOR2: {
						Vector2 pv = in_prev_value;
						value = (int)pv.x;
					} break;
					case Variant::VECTOR3: {
						Vector3 pv = in_prev_value;
						value = (int)pv.x;
					} break;
					case Variant::QUATERNION: {
						Quaternion pv = in_prev_value;
						value = (int)pv.x;
					} break;
					default:
						break;
				}
			} break;
			case Variant::VECTOR2: {
				switch (in_prev_value.get_type()) {
					case Variant::INT: {
						float pv = (float)(int)in_prev_value;
						value = Vector2(pv, pv);
					} break;
					case Variant::FLOAT: {
						float pv = in_prev_value;
						value = Vector2(pv, pv);
					} break;
					case Variant::VECTOR2: {
						value = in_prev_value;
					} break;
					case Variant::VECTOR3: {
						Vector3 pv = in_prev_value;
						value = Vector2(pv.x, pv.y);
					} break;
					case Variant::QUATERNION: {
						Quaternion pv = in_prev_value;
						value = Vector2(pv.x, pv.y);
					} break;
					default:
						break;
				}
			} break;
			case Variant::VECTOR3: {
				switch (in_prev_value.get_type()) {
					case Variant::INT: {
						float pv = (float)(int)in_prev_value;
						value = Vector3(pv, pv, pv);
					} break;
					case Variant::FLOAT: {
						float pv = in_prev_value;
						value = Vector3(pv, pv, pv);
					} break;
					case Variant::VECTOR2: {
						Vector2 pv = in_prev_value;
						value = Vector3(pv.x, pv.y, pv.y);
					} break;
					case Variant::VECTOR3: {
						value = in_prev_value;
					} break;
					case Variant::QUATERNION: {
						Quaternion pv = in_prev_value;
						value = Vector3(pv.x, pv.y, pv.z);
					} break;
					default:
						break;
				}
			} break;
			case Variant::QUATERNION: {
				switch (in_prev_value.get_type()) {
					case Variant::INT: {
						float pv = (float)(int)in_prev_value;
						value = Quaternion(pv, pv, pv, pv);
					} break;
					case Variant::FLOAT: {
						float pv = in_prev_value;
						value = Quaternion(pv, pv, pv, pv);
					} break;
					case Variant::VECTOR2: {
						Vector2 pv = in_prev_value;
						value = Quaternion(pv.x, pv.y, pv.y, pv.y);
					} break;
					case Variant::VECTOR3: {
						Vector3 pv = in_prev_value;
						value = Quaternion(pv.x, pv.y, pv.z, pv.z);
					} break;
					case Variant::QUATERNION: {
						value = in_prev_value;
					} break;
					default:
						break;
				}
			} break;
			default:
				break;
		}
	}
	default_input_values[in_port_arg] = value;
	emit_changed();
}

Variant VisualShaderNode::get_input_port_default_value(int in_port_arg) const {
	if (default_input_values.has(in_port_arg)) {
		return default_input_values[in_port_arg];
	}

	return Variant();
}

void VisualShaderNode::remove_input_port_default_value(int in_port_arg) {
	if (default_input_values.has(in_port_arg)) {
		default_input_values.erase(in_port_arg);
		emit_changed();
	}
}

void VisualShaderNode::clear_default_input_values() {
	if (!default_input_values.is_empty()) {
		default_input_values.clear();
		emit_changed();
	}
}

bool VisualShaderNode::is_port_separator(int in_index) const {
	return false;
}

bool VisualShaderNode::is_output_port_connected(int in_port_arg) const {
	if (connected_output_ports.has(in_port_arg)) {
		return connected_output_ports[in_port_arg] > 0;
	}
	return false;
}

void VisualShaderNode::set_output_port_connected(int in_port_arg, bool in_connected) {
	if (in_connected) {
		connected_output_ports[in_port_arg]++;
	} else {
		connected_output_ports[in_port_arg]--;
	}
}

bool VisualShaderNode::is_input_port_connected(int in_port_arg) const {
	if (connected_input_ports.has(in_port_arg)) {
		return connected_input_ports[in_port_arg];
	}
	return false;
}

void VisualShaderNode::set_input_port_connected(int in_port_arg, bool in_connected) {
	connected_input_ports[in_port_arg] = in_connected;
}

bool VisualShaderNode::is_any_port_connected() const {
	for (const KeyValue<int, bool> &E : connected_input_ports) {
		if (E.value) {
			return true;
		}
	}
	for (const KeyValue<int, int> &E : connected_output_ports) {
		if (E.value > 0) {
			return true;
		}
	}
	return false;
}

bool VisualShaderNode::is_generate_input_var(int in_port_arg) const {
	return true;
}

// Past the last port lie the parts of an expanded vector output, which are scalars.
static VisualShaderNode::FixedPort port_or_scalar(Span<VisualShaderNode::FixedPort> in_ports, int in_port) {
	if (in_port < 0 || uint64_t(in_port) >= in_ports.size()) {
		return { VisualShaderNode::PORT_TYPE_SCALAR, "" };
	}
	return in_ports[in_port];
}

String VisualShaderNode::get_caption() const {
	return get_shape().caption;
}

int VisualShaderNode::get_input_port_count() const {
	return get_shape().inputs.size();
}

VisualShaderNode::PortType VisualShaderNode::get_input_port_type(int in_port_arg) const {
	return port_or_scalar(get_shape().inputs, in_port_arg).type;
}

String VisualShaderNode::get_input_port_name(int in_port_arg) const {
	return port_or_scalar(get_shape().inputs, in_port_arg).name;
}

int VisualShaderNode::get_output_port_count() const {
	return get_shape().outputs.size();
}

VisualShaderNode::PortType VisualShaderNode::get_output_port_type(int in_port_arg) const {
	return port_or_scalar(get_shape().outputs, in_port_arg).type;
}

String VisualShaderNode::get_output_port_name(int in_port_arg) const {
	return port_or_scalar(get_shape().outputs, in_port_arg).name;
}

bool VisualShaderNode::is_output_port_expandable(int in_port_arg) const {
	VisualShaderNode::PortType port = get_output_port_type(in_port_arg);
	if (get_output_port_count() == 1 && (port == PORT_TYPE_VECTOR_2D || port == PORT_TYPE_VECTOR_3D || port == PORT_TYPE_VECTOR_4D)) {
		return true;
	}
	return false;
}

bool VisualShaderNode::has_output_port_preview(int in_port_arg) const {
	return true;
}

void VisualShaderNode::_set_output_ports_expanded(const Array &in_values_arg) {
	for (int i = 0; i < in_values_arg.size(); i++) {
		expanded_output_ports[in_values_arg[i]] = true;
	}
	emit_changed();
}

Array VisualShaderNode::_get_output_ports_expanded() const {
	Array arr;
	for (int i = 0; i < get_output_port_count(); i++) {
		if (_is_output_port_expanded(i)) {
			arr.push_back(i);
		}
	}
	return arr;
}

void VisualShaderNode::_set_output_port_expanded(int in_port_arg, bool in_expanded) {
	expanded_output_ports[in_port_arg] = in_expanded;
	emit_changed();
}

bool VisualShaderNode::_is_output_port_expanded(int in_port_arg) const {
	if (expanded_output_ports.has(in_port_arg)) {
		return expanded_output_ports[in_port_arg];
	}
	return false;
}

int VisualShaderNode::get_expanded_output_port_count() const {
	int count = get_output_port_count();
	int count2 = count;
	for (int i = 0; i < count; i++) {
		if (is_output_port_expandable(i) && _is_output_port_expanded(i)) {
			switch (get_output_port_type(i)) {
				case PORT_TYPE_VECTOR_2D: {
					count2 += 2;
				} break;
				case PORT_TYPE_VECTOR_3D: {
					count2 += 3;
				} break;
				case PORT_TYPE_VECTOR_4D: {
					count2 += 4;
				} break;
				default:
					break;
			}
		}
	}
	return count2;
}

bool VisualShaderNode::is_code_generated() const {
	return true;
}

bool VisualShaderNode::is_show_prop_names() const {
	return false;
}

bool VisualShaderNode::is_use_prop_slots() const {
	return false;
}

bool VisualShaderNode::is_disabled() const {
	return disabled;
}

void VisualShaderNode::set_disabled(bool in_disabled) {
	disabled = in_disabled;
}

bool VisualShaderNode::is_deletable() const {
	return deletable;
}

void VisualShaderNode::set_deletable(bool in_deletable) {
	deletable = in_deletable;
}

void VisualShaderNode::set_frame(int in_node_arg) {
	linked_parent_graph_frame = in_node_arg;
}

int VisualShaderNode::get_frame() const {
	return linked_parent_graph_frame;
}

Vector<ShaderGraph::DefaultTextureParam> VisualShaderNode::get_default_texture_parameters(VisualShader::Type in_type_arg, int in_id_arg) const {
	return Vector<ShaderGraph::DefaultTextureParam>();
}

String VisualShaderNode::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return String();
}

String VisualShaderNode::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	return String();
}

String VisualShaderNode::generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return String();
}

Vector<StringName> VisualShaderNode::get_editable_properties() const {
	return Vector<StringName>();
}

HashMap<StringName, String> VisualShaderNode::get_editable_properties_names() const {
	return HashMap<StringName, String>();
}

Array VisualShaderNode::get_default_input_values() const {
	Array ret;
	for (const KeyValue<int, Variant> &E : default_input_values) {
		ret.push_back(E.key);
		ret.push_back(E.value);
	}
	return ret;
}

void VisualShaderNode::set_default_input_values(const Array &in_values_arg) {
	if (in_values_arg.size() % 2 == 0) {
		for (int i = 0; i < in_values_arg.size(); i += 2) {
			default_input_values[in_values_arg[i + 0]] = in_values_arg[i + 1];
		}
	}

	emit_changed();
}

String VisualShaderNode::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	return String();
}

VisualShaderNode::Category VisualShaderNode::get_category() const {
	return CATEGORY_NONE;
}

bool VisualShaderNode::is_input_port_default(int in_port_arg, Shader::Mode in_mode) const {
	return false;
}

void VisualShaderNode::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_default_input_port", "type"), &VisualShaderNode::get_default_input_port);

	ClassRegistry::bind_method(D_METHOD("set_output_port_for_preview", "port"), &VisualShaderNode::set_output_port_for_preview);
	ClassRegistry::bind_method(D_METHOD("get_output_port_for_preview"), &VisualShaderNode::get_output_port_for_preview);

	ClassRegistry::bind_method(D_METHOD("_set_output_port_expanded", "port"), &VisualShaderNode::_set_output_port_expanded);
	ClassRegistry::bind_method(D_METHOD("_is_output_port_expanded"), &VisualShaderNode::_is_output_port_expanded);

	ClassRegistry::bind_method(D_METHOD("_set_output_ports_expanded", "values"), &VisualShaderNode::_set_output_ports_expanded);
	ClassRegistry::bind_method(D_METHOD("_get_output_ports_expanded"), &VisualShaderNode::_get_output_ports_expanded);

	ClassRegistry::bind_method(D_METHOD("set_input_port_default_value", "port", "value", "prev_value"), &VisualShaderNode::set_input_port_default_value, DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("get_input_port_default_value", "port"), &VisualShaderNode::get_input_port_default_value);

	ClassRegistry::bind_method(D_METHOD("remove_input_port_default_value", "port"), &VisualShaderNode::remove_input_port_default_value);
	ClassRegistry::bind_method(D_METHOD("clear_default_input_values"), &VisualShaderNode::clear_default_input_values);

	ClassRegistry::bind_method(D_METHOD("set_default_input_values", "values"), &VisualShaderNode::set_default_input_values);
	ClassRegistry::bind_method(D_METHOD("get_default_input_values"), &VisualShaderNode::get_default_input_values);

	ClassRegistry::bind_method(D_METHOD("set_frame", "frame"), &VisualShaderNode::set_frame);
	ClassRegistry::bind_method(D_METHOD("get_frame"), &VisualShaderNode::get_frame);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "output_port_for_preview"), "set_output_port_for_preview", "get_output_port_for_preview");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "default_input_values", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_default_input_values", "get_default_input_values");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "expanded_output_ports", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_output_ports_expanded", "_get_output_ports_expanded");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "linked_parent_graph_frame", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_frame", "get_frame");

	BIND_ENUM_VALUE(PORT_TYPE_SCALAR);
	BIND_ENUM_VALUE(PORT_TYPE_SCALAR_INT);
	BIND_ENUM_VALUE(PORT_TYPE_SCALAR_UINT);
	BIND_ENUM_VALUE(PORT_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(PORT_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(PORT_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(PORT_TYPE_BOOLEAN);
	BIND_ENUM_VALUE(PORT_TYPE_TRANSFORM);
	BIND_ENUM_VALUE(PORT_TYPE_SAMPLER);
	BIND_ENUM_VALUE(PORT_TYPE_MAX);
}

/* Custom nodes. */

void VisualShaderNodeCustom::update_property_default_values() {
	int prop_count;
	if (ORBLIT_VIRTUAL_CALL(_get_property_count, prop_count)) {
		for (int i = 0; i < prop_count; i++) {
			int selected = 0;
			if (ORBLIT_VIRTUAL_CALL(_get_property_default_index, i, selected)) {
				dp_selected_cache[i] = selected;
			}
		}
	}
}

void VisualShaderNodeCustom::update_input_port_default_values() {
	int input_port_count;
	if (ORBLIT_VIRTUAL_CALL(_get_input_port_count, input_port_count)) {
		for (int i = 0; i < input_port_count; i++) {
			Variant value;
			if (ORBLIT_VIRTUAL_CALL(_get_input_port_default_value, i, value)) {
				default_input_values[i] = value;
			}
		}
	}
}

void VisualShaderNodeCustom::update_ports() {
	{
		dp_props.clear();
		int prop_count;
		if (ORBLIT_VIRTUAL_CALL(_get_property_count, prop_count)) {
			for (int i = 0; i < prop_count; i++) {
				DropDownListProperty prop;
				if (!ORBLIT_VIRTUAL_CALL(_get_property_name, i, prop.name)) {
					prop.name = "prop";
				}
				if (!ORBLIT_VIRTUAL_CALL(_get_property_options, i, prop.options)) {
					prop.options.push_back("Default");
				}
				dp_props.push_back(prop);
			}
		}
	}

	{
		Vector<String> vprops = properties.split(";", false);
		for (int i = 0; i < vprops.size(); i++) {
			Vector<String> arr = vprops[i].split(",", false);
			RETURN_IF(arr.size() != 2);
			RETURN_IF(!arr[0].is_valid_int());
			RETURN_IF(!arr[1].is_valid_int());
			int index = arr[0].to_int();
			int selected = arr[1].to_int();
			dp_selected_cache[index] = selected;
		}
	}

	{
		input_ports.clear();
		int input_port_count;
		if (ORBLIT_VIRTUAL_CALL(_get_input_port_count, input_port_count)) {
			for (int i = 0; i < input_port_count; i++) {
				Port port;
				if (!ORBLIT_VIRTUAL_CALL(_get_input_port_name, i, port.name)) {
					port.name = "in" + itos(i);
				}
				PortType port_type;
				if (ORBLIT_VIRTUAL_CALL(_get_input_port_type, i, port_type)) {
					port.type = (int)port_type;
				} else {
					port.type = (int)PortType::PORT_TYPE_SCALAR;
				}

				input_ports.push_back(port);
			}
		}
	}

	{
		output_ports.clear();
		int output_port_count;
		if (ORBLIT_VIRTUAL_CALL(_get_output_port_count, output_port_count)) {
			for (int i = 0; i < output_port_count; i++) {
				Port port;
				if (!ORBLIT_VIRTUAL_CALL(_get_output_port_name, i, port.name)) {
					port.name = "out" + itos(i);
				}
				PortType port_type;
				if (ORBLIT_VIRTUAL_CALL(_get_output_port_type, i, port_type)) {
					port.type = (int)port_type;
				} else {
					port.type = (int)PortType::PORT_TYPE_SCALAR;
				}

				output_ports.push_back(port);
			}
		}
	}
}

void VisualShaderNodeCustom::update_properties() {
	properties = "";
	for (const KeyValue<int, int> &p : dp_selected_cache) {
		if (p.value != 0) {
			properties += itos(p.key) + "," + itos(p.value) + ";";
		}
	}
}

String VisualShaderNodeCustom::get_caption() const {
	String ret = "Unnamed";
	ORBLIT_VIRTUAL_CALL(_get_name, ret);
	return ret;
}

int VisualShaderNodeCustom::get_input_port_count() const {
	return input_ports.size();
}

VisualShaderNodeCustom::PortType VisualShaderNodeCustom::get_input_port_type(int in_port_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, input_ports.size(), PORT_TYPE_SCALAR);
	return (PortType)input_ports.get(in_port_arg).type;
}

String VisualShaderNodeCustom::get_input_port_name(int in_port_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, input_ports.size(), "");
	return input_ports.get(in_port_arg).name;
}

int VisualShaderNodeCustom::get_default_input_port(PortType in_type_arg) const {
	int ret = 0;
	ORBLIT_VIRTUAL_CALL(_get_default_input_port, in_type_arg, ret);
	return ret;
}

int VisualShaderNodeCustom::get_output_port_count() const {
	return output_ports.size();
}

VisualShaderNodeCustom::PortType VisualShaderNodeCustom::get_output_port_type(int in_port_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, output_ports.size(), PORT_TYPE_SCALAR);
	return (PortType)output_ports.get(in_port_arg).type;
}

String VisualShaderNodeCustom::get_output_port_name(int in_port_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, output_ports.size(), "");
	return output_ports.get(in_port_arg).name;
}

String VisualShaderNodeCustom::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	RETURN_VALUE_IF(!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_get_code), "");
	TypedArray<String> input_vars;
	for (int i = 0; i < get_input_port_count(); i++) {
		input_vars.push_back(in_input_vars[i]);
	}
	TypedArray<String> output_vars;
	for (int i = 0; i < get_output_port_count(); i++) {
		output_vars.push_back(in_output_vars[i]);
	}

	String _code;
	ORBLIT_VIRTUAL_CALL(_get_code, input_vars, output_vars, in_mode, in_type_arg, _code);
	if (_is_valid_code(_code)) {
		String code = "	{\n";
		bool nend = _code.ends_with("\n");
		_code = _code.insert(0, "		");
		_code = _code.replace("\n", "\n		");
		code += _code;
		if (!nend) {
			code += "\n	}";
		} else {
			code.remove_at(code.size() - 1);
			code += "}";
		}
		code += "\n";
		return code;
	}
	return String();
}

String VisualShaderNodeCustom::generate_global_per_node(Shader::Mode in_mode, int in_id_arg) const {
	String _code;
	if (ORBLIT_VIRTUAL_CALL(_get_global_code, in_mode, _code)) {
		if (_is_valid_code(_code)) {
			String code = "// " + get_caption() + "\n";
			code += _code;
			code += "\n";
			return code;
		}
	}
	return String();
}

String VisualShaderNodeCustom::generate_global_per_func(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	String _code;
	if (ORBLIT_VIRTUAL_CALL(_get_func_code, in_mode, in_type_arg, _code)) {
		if (_is_valid_code(_code)) {
			bool nend = _code.ends_with("\n");
			String code = "// " + get_caption() + "\n";
			code += "	{\n";
			_code = _code.insert(0, "	");
			_code = _code.replace("\n", "\n		");
			code += _code;
			if (!nend) {
				code += "\n	}";
			} else {
				code.remove_at(code.size() - 1);
				code += "}";
			}
			code += "\n";
			return code;
		}
	}
	return String();
}

bool VisualShaderNodeCustom::is_available(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	bool ret = true;
	ORBLIT_VIRTUAL_CALL(_is_available, in_mode, in_type_arg, ret);
	return ret;
}

void VisualShaderNodeCustom::set_input_port_default_value(int in_port_arg, const Variant &in_value, const Variant &in_prev_value) {
	if (!is_initialized) {
		VisualShaderNode::set_input_port_default_value(in_port_arg, in_value, in_prev_value);
	}
}

void VisualShaderNodeCustom::set_default_input_values(const Array &in_values_arg) {
	if (!is_initialized) {
		VisualShaderNode::set_default_input_values(in_values_arg);
	}
}

void VisualShaderNodeCustom::remove_input_port_default_value(int in_port_arg) {
	if (!is_initialized) {
		VisualShaderNode::remove_input_port_default_value(in_port_arg);
	}
}

void VisualShaderNodeCustom::clear_default_input_values() {
	if (!is_initialized) {
		VisualShaderNode::clear_default_input_values();
	}
}

void VisualShaderNodeCustom::_set_input_port_default_value(int in_port_arg, const Variant &in_value) {
	VisualShaderNode::set_input_port_default_value(in_port_arg, in_value);
}

bool VisualShaderNodeCustom::_is_valid_code(const String &in_code_arg) const {
	if (in_code_arg.is_empty() || in_code_arg == "null") {
		return false;
	}
	return true;
}

bool VisualShaderNodeCustom::_is_initialized() {
	return is_initialized;
}

void VisualShaderNodeCustom::_set_initialized(bool in_enabled) {
	is_initialized = in_enabled;
}

void VisualShaderNodeCustom::_set_properties(const String &in_properties) {
	properties = in_properties;
}

String VisualShaderNodeCustom::_get_properties() const {
	return properties;
}

String VisualShaderNodeCustom::_get_name() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_name, ret);
	return ret;
}

String VisualShaderNodeCustom::_get_description() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_description, ret);
	return ret;
}

String VisualShaderNodeCustom::_get_category() const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_category, ret);
	return ret;
}

VisualShaderNodeCustom::PortType VisualShaderNodeCustom::_get_return_icon_type() const {
	PortType ret = PORT_TYPE_SCALAR;
	ORBLIT_VIRTUAL_CALL(_get_return_icon_type, ret);
	return ret;
}

bool VisualShaderNodeCustom::_is_highend() const {
	bool ret = false;
	ORBLIT_VIRTUAL_CALL(_is_highend, ret);
	return ret;
}

void VisualShaderNodeCustom::_set_option_index(int in_option, int in_value) {
	dp_selected_cache[in_option] = in_value;
	update_properties();
	update_ports();
	update_input_port_default_values();
	emit_changed();
}

int VisualShaderNodeCustom::get_option_index(int in_option) const {
	if (!dp_selected_cache.has(in_option)) {
		return 0;
	}
	return dp_selected_cache[in_option];
}

void VisualShaderNodeCustom::register_members() {
	ORBLIT_VIRTUAL_BIND(_get_name);
	ORBLIT_VIRTUAL_BIND(_get_description);
	ORBLIT_VIRTUAL_BIND(_get_category);
	ORBLIT_VIRTUAL_BIND(_get_return_icon_type);
	ORBLIT_VIRTUAL_BIND(_get_input_port_count);
	ORBLIT_VIRTUAL_BIND(_get_input_port_type, "port");
	ORBLIT_VIRTUAL_BIND(_get_input_port_name, "port");
	ORBLIT_VIRTUAL_BIND(_get_input_port_default_value, "port");
	ORBLIT_VIRTUAL_BIND(_get_default_input_port, "type");
	ORBLIT_VIRTUAL_BIND(_get_output_port_count);
	ORBLIT_VIRTUAL_BIND(_get_output_port_type, "port");
	ORBLIT_VIRTUAL_BIND(_get_output_port_name, "port");
	ORBLIT_VIRTUAL_BIND(_get_property_count);
	ORBLIT_VIRTUAL_BIND(_get_property_name, "index");
	ORBLIT_VIRTUAL_BIND(_get_property_default_index, "index");
	ORBLIT_VIRTUAL_BIND(_get_property_options, "index");
	ORBLIT_VIRTUAL_BIND(_get_code, "input_vars", "output_vars", "mode", "type");
	ORBLIT_VIRTUAL_BIND(_get_func_code, "mode", "type");
	ORBLIT_VIRTUAL_BIND(_get_global_code, "mode");
	ORBLIT_VIRTUAL_BIND(_is_highend);
	ORBLIT_VIRTUAL_BIND(_is_available, "mode", "type");

	ClassRegistry::bind_method(D_METHOD("_set_initialized", "enabled"), &VisualShaderNodeCustom::_set_initialized);
	ClassRegistry::bind_method(D_METHOD("_is_initialized"), &VisualShaderNodeCustom::_is_initialized);
	ClassRegistry::bind_method(D_METHOD("_set_input_port_default_value", "port", "value"), &VisualShaderNodeCustom::_set_input_port_default_value);
	ClassRegistry::bind_method(D_METHOD("_set_option_index", "option", "value"), &VisualShaderNodeCustom::_set_option_index);
	ClassRegistry::bind_method(D_METHOD("_set_properties", "properties"), &VisualShaderNodeCustom::_set_properties);
	ClassRegistry::bind_method(D_METHOD("_get_properties"), &VisualShaderNodeCustom::_get_properties);

	ClassRegistry::bind_method(D_METHOD("get_option_index", "option"), &VisualShaderNodeCustom::get_option_index);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "initialized", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_initialized", "_is_initialized");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "properties", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_properties", "_get_properties");
}

VisualShaderNodeCustom::VisualShaderNodeCustom() {
	simple_decl = false;
}

/* Varyings. */

void VisualShader::add_varying(const String &in_name_arg, VaryingMode in_mode, VaryingType in_type_arg) {
	RETURN_IF(!in_name_arg.is_valid_ascii_identifier());
	RETURN_IF_BAD_INDEX((int)in_mode, (int)VARYING_MODE_MAX);
	RETURN_IF_BAD_INDEX((int)in_type_arg, (int)VARYING_TYPE_MAX);
	RETURN_IF(varyings.has(in_name_arg));
	_store_varying(Varying(in_name_arg, in_mode, in_type_arg));
	_queue_update();
}

// The map finds a varying by name. The list keeps the order they were added in.
void VisualShader::_store_varying(const Varying &in_varying) {
	varyings[in_varying.name] = in_varying;
	varyings_list.push_back(in_varying);
}

void VisualShader::remove_varying(const String &in_name_arg) {
	RETURN_IF(!varyings.has(in_name_arg));
	varyings.erase(in_name_arg);
	for (List<Varying>::Element *E = varyings_list.front(); E; E = E->next()) {
		if (E->get().name == in_name_arg) {
			varyings_list.erase(E);
			break;
		}
	}
	_queue_update();
}

bool VisualShader::has_varying(const String &in_name_arg) const {
	return varyings.has(in_name_arg);
}

int VisualShader::get_varyings_count() const {
	return varyings_list.size();
}

const VisualShader::Varying *VisualShader::get_varying_by_index(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, varyings_list.size(), nullptr);
	return &varyings_list.get(in_idx_arg);
}

// The list holds its own copy of each varying.
void VisualShader::_relist_varying(const Varying &in_varying) {
	for (Varying &listed : varyings_list) {
		if (listed.name == in_varying.name) {
			listed = in_varying;
		}
	}
}

void VisualShader::set_varying_mode(const String &in_name_arg, VaryingMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, (int)VARYING_MODE_MAX);
	Varying *varying = varyings.getptr(in_name_arg);
	RETURN_IF(varying == nullptr);
	if (varying->mode != in_mode) {
		varying->mode = in_mode;
		_relist_varying(*varying);
		_queue_update();
	}
}

VisualShader::VaryingMode VisualShader::get_varying_mode(const String &in_name_arg) {
	const Varying *varying = varyings.getptr(in_name_arg);
	RETURN_VALUE_IF(varying == nullptr, VARYING_MODE_MAX);
	return varying->mode;
}

void VisualShader::set_varying_type(const String &in_name_arg, VaryingType in_type_arg) {
	RETURN_IF_BAD_INDEX((int)in_type_arg, (int)VARYING_TYPE_MAX);
	Varying *varying = varyings.getptr(in_name_arg);
	RETURN_IF(varying == nullptr);
	if (varying->type != in_type_arg) {
		varying->type = in_type_arg;
		_relist_varying(*varying);
		_queue_update();
	}
}

VisualShader::VaryingType VisualShader::get_varying_type(const String &in_name_arg) {
	const Varying *varying = varyings.getptr(in_name_arg);
	RETURN_VALUE_IF(varying == nullptr, VARYING_TYPE_MAX);
	return varying->type;
}

/* Preview parameters. Only the editor keeps them. */

void VisualShader::_set_preview_shader_parameter(const String &in_name_arg, const Variant &in_value) {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		if (in_value.get_type() == Variant::NIL) {
			if (!preview_params.erase(in_name_arg)) {
				return;
			}
		} else {
			Variant *var = preview_params.getptr(in_name_arg);
			if (var != nullptr && *var == in_value) {
				return;
			}
			preview_params.insert(in_name_arg, in_value);
		}
		emit_changed();
	}
#endif // TOOLS_ENABLED
}

Variant VisualShader::_get_preview_shader_parameter(const String &in_name_arg) const {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		RETURN_VALUE_IF(!preview_params.has(in_name_arg), Variant());
		return preview_params.get(in_name_arg);
	}
#endif // TOOLS_ENABLED
	return Variant();
}

bool VisualShader::_has_preview_shader_parameter(const String &in_name_arg) const {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return preview_params.has(in_name_arg);
	}
#endif // TOOLS_ENABLED
	return false;
}

/* Graph editing. */

Ref<ShaderGraph> VisualShader::get_graph(int in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, nullptr);
	return graph[in_type_arg];
}

void VisualShader::add_node(Type in_type_arg, const Ref<VisualShaderNode> &in_node_arg, const Vector2 &in_position, int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	const Ref<VisualShaderNodeParameter> parameter = in_node_arg;
	if (parameter.is_valid()) {
		parameter->set_parameter_name(validate_parameter_name(parameter->get_parameter_name(), parameter));
	}
	graph[in_type_arg]->add_node(in_node_arg, in_position, in_id_arg);

	// The id keeps its old node when the graph refuses the new one.
	const Ref<VisualShaderNodeInput> input = graph[in_type_arg]->get_node(in_id_arg);
	if (input.is_valid()) {
		input->shader_mode = shader_mode;
		input->shader_type = in_type_arg;
	}
	_queue_update();
}

void VisualShader::set_node_position(Type in_type_arg, int in_id_arg, const Vector2 &in_position) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	graph[in_type_arg]->set_node_position(in_id_arg, in_position);
}

// 0 without resources, 1 with external ones only, 2 with a built-in one.
static int _embed_level(const Ref<VisualShaderNode> &in_node) {
	List<PropertyInfo> properties;
	in_node->get_property_list(&properties);
	// The first 12 properties come from the base classes. The last one is the script.
	const int end = properties.size() - 1;
	int level = 0;
	int index = 0;
	for (const PropertyInfo &property : properties) {
		const int at = index++;
		if (at < 12 || at >= end) {
			continue;
		}
		// Custom nodes cannot embed resources.
		if (property.name == "VisualShaderNodeCustom") {
			break;
		}
		if (property.type != Variant::OBJECT) {
			continue;
		}
		const Ref<Resource> resource = in_node->get(property.name);
		if (resource.is_null()) {
			continue;
		}
		if (resource->is_built_in()) {
			return 2;
		}
		level = 1;
	}
	return level;
}

int VisualShader::has_node_embeds() const {
	int level = 0;
	for (int i = 0; i < TYPE_MAX && level < 2; i++) {
		for (const KeyValue<int, ShaderGraph::Node> &E : graph[i]->get_nodes()) {
			level = MAX(level, _embed_level(E.value.node));
			if (level == 2) {
				break;
			}
		}
	}
	return level;
}

Vector2 VisualShader::get_node_position(Type in_type_arg, int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, Vector2());
	return graph[in_type_arg]->get_node_position(in_id_arg);
}

Ref<VisualShaderNode> VisualShader::get_node(Type in_type_arg, int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, Ref<VisualShaderNode>());
	return graph[in_type_arg]->get_node(in_id_arg);
}

Vector<int> VisualShader::get_node_list(Type in_type_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, Vector<int>());
	return graph[in_type_arg]->get_node_ids();
}

int VisualShader::get_valid_node_id(Type in_type_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, ShaderGraph::NODE_ID_INVALID);
	return graph[in_type_arg]->get_valid_node_id();
}

int VisualShader::find_node_id(Type in_type_arg, const Ref<VisualShaderNode> &in_node_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, ShaderGraph::NODE_ID_INVALID);
	return graph[in_type_arg]->find_node_id(in_node_arg);
}

void VisualShader::remove_node(Type in_type_arg, int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	const Ref<VisualShaderNode> node = graph[in_type_arg]->get_node(in_id_arg);
	RETURN_IF(node.is_null());
	RETURN_IF_MSG(!node->is_deletable(), "Cannot remove a non-deletable node, such as the output node.");
	graph[in_type_arg]->remove_node(in_id_arg);
	_queue_update();
}

void VisualShader::replace_node(Type in_type_arg, int in_id_arg, const StringName &in_new_class) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	const Ref<VisualShaderNode> node = graph[in_type_arg]->get_node(in_id_arg);
	RETURN_IF(node.is_null());
	RETURN_IF_MSG(!node->is_deletable(), "Cannot replace a non-deletable node, such as the output node.");
	graph[in_type_arg]->replace_node(in_id_arg, in_new_class);
	_queue_update();
}

bool VisualShader::is_node_connection(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, false);
	return graph[in_type_arg]->are_nodes_connected(in_from_node, in_from_port, in_to_node, in_to_port);
}

bool VisualShader::can_connect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, false);
	return graph[in_type_arg]->can_connect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

// Every graph gives the same answer.
bool VisualShader::is_port_types_compatible(int in_a_arg, int in_b_arg) const {
	return graph[TYPE_VERTEX]->is_port_types_compatible(in_a_arg, in_b_arg);
}

void VisualShader::attach_node_to_frame(Type in_type_arg, int in_node_arg, int in_frame_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	RETURN_IF(in_frame_arg < 0);
	graph[in_type_arg]->attach_node_to_frame(in_node_arg, in_frame_arg);
}

void VisualShader::detach_node_from_frame(Type in_type_arg, int in_node_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	graph[in_type_arg]->detach_node_from_frame(in_node_arg);
}

String VisualShader::get_reroute_parameter_name(Type in_type_arg, int in_reroute_node) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, "");
	return graph[in_type_arg]->get_reroute_parameter_name(in_reroute_node);
}

void VisualShader::connect_nodes_forced(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	graph[in_type_arg]->connect_nodes_forced(in_from_node, in_from_port, in_to_node, in_to_port);
}

Error VisualShader::connect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, ERR_CANT_CONNECT);
	return graph[in_type_arg]->connect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

void VisualShader::disconnect_nodes(Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	graph[in_type_arg]->disconnect_nodes(in_from_node, in_from_port, in_to_node, in_to_port);
}

TypedArray<Dictionary> VisualShader::_get_node_connections(Type in_type_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, TYPE_MAX, Array());
	TypedArray<Dictionary> ret;
	for (const ShaderGraph::Connection &E : graph[in_type_arg]->get_connections()) {
		Dictionary d;
		d["from_node"] = E.from_node;
		d["from_port"] = E.from_port;
		d["to_node"] = E.to_node;
		d["to_port"] = E.to_port;
		ret.push_back(d);
	}
	return ret;
}

void VisualShader::get_node_connections(Type in_type_arg, List<ShaderGraph::Connection> *out_connections) const {
	RETURN_IF_BAD_INDEX(in_type_arg, TYPE_MAX);
	graph[in_type_arg]->get_node_connections(out_connections);
}

/* Shader mode. */

// A node whose ports do not depend on the shader mode.
static bool _keeps_ports_across_modes(const Ref<VisualShaderNode> &in_node) {
	return in_node.is_valid() && !Object::cast_to<VisualShaderNodeOutput>(in_node.ptr()) && !Object::cast_to<VisualShaderNodeInput>(in_node.ptr());
}

void VisualShader::set_mode(Mode in_mode) {
	RETURN_IF_BAD_INDEX_MSG(in_mode, Mode::MODE_MAX, vformat("Invalid shader mode: %d.", in_mode));
	if (shader_mode == in_mode) {
		return;
	}
	render_modes.clear();
	render_mode_flags.clear();
	shader_mode = in_mode;
	for (int i = 0; i < TYPE_MAX; i++) {
		_retarget_graph(Type(i));
	}
	_queue_update();
	notify_property_list_changed();
}

// Input and output ports change with the mode, so the links to them go.
void VisualShader::_retarget_graph(Type in_type) {
	const Ref<ShaderGraph> &target = graph[in_type];
	for (const KeyValue<int, ShaderGraph::Node> &E : target->get_nodes()) {
		const Ref<VisualShaderNodeInput> input = E.value.node;
		if (input.is_valid()) {
			input->shader_mode = shader_mode;
		}
	}
	const Ref<VisualShaderNodeOutput> output = target->get_node(ShaderGraph::NODE_ID_OUTPUT);
	output->shader_mode = shader_mode;

	// Disconnecting changes the graph's own list, so walk a copy.
	List<ShaderGraph::Connection> links;
	target->get_node_connections(&links);
	for (const ShaderGraph::Connection &link : links) {
		if (!_keeps_ports_across_modes(target->get_node(link.from_node)) || !_keeps_ports_across_modes(target->get_node(link.to_node))) {
			target->disconnect_nodes(link.from_node, link.from_port, link.to_node, link.to_port);
		}
	}
}

Shader::Mode VisualShader::get_mode() const {
	return shader_mode;
}

bool VisualShader::is_text_shader() const {
	return false;
}

/* Preview and name checks. */

// The preview shader writes these exactly as the full shader does.
static String _global_expression_block(const Ref<VisualShaderNodeGlobalExpression> &in_expression, Shader::Mode in_mode, VisualShader::Type in_type, int in_index) {
	String block = "// " + in_expression->get_caption() + ":" + itos(in_index) + "\n";
	block += in_expression->generate_global(in_mode, in_type, -1);
	return block.replace("\n", "\n\t") + "\n";
}

String VisualShader::_global_expressions_outside(Type in_type) const {
	String joined;
	int index = 0;
	for (int i = 0; i < TYPE_MAX; i++) {
		if (i == in_type) {
			continue;
		}
		for (const KeyValue<int, ShaderGraph::Node> &E : graph[i]->get_nodes()) {
			const Ref<VisualShaderNodeGlobalExpression> expression = E.value.node;
			if (expression.is_valid()) {
				joined += _global_expression_block(expression, get_mode(), Type(i), index++);
			}
		}
	}
	return joined;
}

String VisualShader::generate_preview_shader(Type in_type_arg, int in_node_arg, int in_port_arg, Vector<ShaderGraph::DefaultTextureParam> &default_tex_params) const {
	const Ref<VisualShaderNode> node = get_node(in_type_arg, in_node_arg);
	RETURN_VALUE_IF(node.is_null(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_port_arg, node->get_expanded_output_port_count(), String());
	// The graph writes its own global expressions. These are the ones from other functions.
	return graph[in_type_arg]->generate_preview_shader(in_node_arg, in_port_arg, default_tex_params, _global_expressions_outside(in_type_arg));
}

String VisualShader::validate_port_name(const String &in_port_name, VisualShaderNode *in_node_arg, int in_port_id, bool in_output) const {
	return graph[TYPE_VERTEX]->validate_port_name(in_port_name, in_node_arg, in_port_id, in_output);
}

// Starts at the first letter and keeps identifier characters. Spaces become underscores.
static String _identifier_from(const String &in_text) {
	int start = 0;
	while (start < in_text.length() && !is_ascii_alphabet_char(in_text[start])) {
		start++;
	}
	String identifier;
	for (int i = start; i < in_text.length(); i++) {
		if (is_ascii_identifier_char(in_text[i])) {
			identifier += in_text[i];
		} else if (in_text[i] == ' ') {
			identifier += "_";
		}
	}
	return identifier;
}

bool VisualShader::_is_parameter_name_taken(const String &in_name, const Ref<VisualShaderNodeParameter> &in_ignored) const {
	for (int i = 0; i < TYPE_MAX; i++) {
		for (const KeyValue<int, ShaderGraph::Node> &E : graph[i]->get_nodes()) {
			const Ref<VisualShaderNodeParameter> other = E.value.node;
			if (other.is_valid() && other != in_ignored && other->get_parameter_name() == in_name) {
				return true;
			}
		}
	}
	return false;
}

String VisualShader::validate_parameter_name(const String &in_name_arg, const Ref<VisualShaderNodeParameter> &in_parameter) const {
	String candidate = _identifier_from(in_name_arg);
	if (candidate.is_empty()) {
		candidate = in_parameter->get_caption();
	}
	// A taken candidate gets its trailing digits replaced by the next number.
	for (int number = 2; _is_parameter_name_taken(candidate, in_parameter); number++) {
		candidate = candidate.rstrip("0123456789");
		RETURN_VALUE_IF(candidate.is_empty(), String());
		candidate += itos(number);
	}
	return candidate;
}

/* Stored properties. */

// The name of each function in property paths.
static const char *const PROPERTY_FUNCTION_NAMES[VisualShader::TYPE_MAX] = {
	"vertex",
	"fragment",
	"light",
	"start",
	"process",
	"collide",
	"start_custom",
	"process_custom",
	"sky",
	"fog",
	"texture_blit",
};

// An unknown name means the vertex function.
static VisualShader::Type _function_type(const String &in_name) {
	for (int i = 0; i < VisualShader::TYPE_MAX; i++) {
		if (in_name == PROPERTY_FUNCTION_NAMES[i]) {
			return VisualShader::Type(i);
		}
	}
	return VisualShader::TYPE_VERTEX;
}

static void _store_flag(HashSet<StringName> &io_flags, const StringName &in_flag, bool in_enabled) {
	if (in_enabled) {
		io_flags.insert(in_flag);
	} else {
		io_flags.erase(in_flag);
	}
}

// Choice 0 is the default, so it is not stored.
static void _store_choice(HashMap<String, int> &io_choices, const String &in_name, int in_choice) {
	if (in_choice == 0) {
		io_choices.erase(in_name);
	} else {
		io_choices[in_name] = in_choice;
	}
}

static int _stored_choice(const HashMap<String, int> &in_choices, const String &in_name) {
	const int *choice = in_choices.getptr(in_name);
	return choice ? *choice : 0;
}

bool VisualShader::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String path = in_name_arg;
	if (path == "mode") {
		set_mode(Shader::Mode(int(in_value)));
		return true;
	}
	if (path.begins_with("nodes/")) {
		return _try_set_node_property(path, in_value);
	}
	if (path.begins_with("varyings/")) {
		Varying varying;
		varying.name = path.get_slicec('/', 1);
		if (varying.from_string(in_value) && !varyings.has(varying.name)) {
			_store_varying(varying);
		}
		_queue_update();
		return true;
	}
#ifdef TOOLS_ENABLED
	if (path.begins_with("preview_params/") && Engine::get_singleton()->is_editor_hint()) {
		preview_params[path.get_slicec('/', 1)] = VariantUtilityFunctions::str_to_var(in_value);
		return true;
	}
#endif // TOOLS_ENABLED
	return _try_set_render_option(path, in_value) || _try_set_stencil_option(path, in_value);
}

// "flags/x" switches a render mode on. "modes/x" picks one of its options.
bool VisualShader::_try_set_render_option(const String &in_name, const Variant &in_value) {
	if (in_name.begins_with("flags/")) {
		_store_flag(render_mode_flags, in_name.get_slicec('/', 1), in_value);
	} else if (in_name.begins_with("modes/")) {
		_store_choice(render_modes, in_name.get_slicec('/', 1), in_value);
	} else {
		return false;
	}
	_queue_update();
	return true;
}

bool VisualShader::_try_set_stencil_option(const String &in_name, const Variant &in_value) {
	if (in_name == "stencil/enabled") {
		stencil_enabled = bool(in_value);
		_queue_update();
		notify_property_list_changed();
		return true;
	}
	if (in_name == "stencil/reference") {
		stencil_reference = int(in_value);
	} else if (in_name.begins_with("stencil_flags/")) {
		_set_stencil_flag(in_name.get_slicec('/', 1), in_value);
	} else if (in_name.begins_with("stencil_modes/")) {
		_store_choice(stencil_modes, in_name.get_slicec('/', 1), in_value);
	} else {
		return false;
	}
	_queue_update();
	return true;
}

// Reading the stencil buffer and writing it exclude each other.
void VisualShader::_set_stencil_flag(const StringName &in_flag, bool in_enabled) {
	_store_flag(stencil_flags, in_flag, in_enabled);
	if (!in_enabled) {
		return;
	}
	if (in_flag == "read") {
		stencil_flags.erase("write");
		stencil_flags.erase("write_depth_fail");
	} else if (in_flag == "write" || in_flag == "write_depth_fail") {
		stencil_flags.erase("read");
	}
}

// Paths are "nodes/<function>/connections" or "nodes/<function>/<id>/<field>".
bool VisualShader::_try_set_node_property(const String &in_name, const Variant &in_value) {
	const Type type = _function_type(in_name.get_slicec('/', 1));
	const String index = in_name.get_slicec('/', 2);
	if (index == "connections") {
		_connect_stored_links(type, in_value);
		return true;
	}
	const int id = index.to_int();
	const String field = in_name.get_slicec('/', 3);
	if (field == "node") {
		add_node(type, in_value, Vector2(), id);
		return true;
	}
	if (field == "position") {
		set_node_position(type, id, in_value);
		return true;
	}
	return _try_set_node_field(get_node(type, id).ptr(), field, in_value);
}

// Links are stored as runs of from node, from port, to node, to port.
void VisualShader::_connect_stored_links(Type in_type, const Vector<int> &in_links) {
	if (in_links.size() % 4 != 0) {
		return;
	}
	for (int i = 0; i < in_links.size(); i += 4) {
		connect_nodes_forced(in_type, in_links[i], in_links[i + 1], in_links[i + 2], in_links[i + 3]);
	}
}

Vector<int> VisualShader::_stored_links(Type in_type) const {
	Vector<int> links;
	for (const ShaderGraph::Connection &E : graph[in_type]->get_connections()) {
		links.push_back(E.from_node);
		links.push_back(E.from_port);
		links.push_back(E.to_node);
		links.push_back(E.to_port);
	}
	return links;
}

// False when the node has no such field.
bool VisualShader::_try_set_node_field(VisualShaderNode *in_node, const String &in_field, const Variant &in_value) {
	VisualShaderNodeResizableBase *resizable = Object::cast_to<VisualShaderNodeResizableBase>(in_node);
	VisualShaderNodeGroupBase *group = Object::cast_to<VisualShaderNodeGroupBase>(in_node);
	VisualShaderNodeExpression *expression = Object::cast_to<VisualShaderNodeExpression>(in_node);
	if (resizable && in_field == "size") {
		resizable->set_size(in_value);
	} else if (group && in_field == "input_ports") {
		group->set_inputs(in_value);
	} else if (group && in_field == "output_ports") {
		group->set_outputs(in_value);
	} else if (expression && in_field == "expression") {
		expression->set_expression(in_value);
	} else {
		return false;
	}
	return true;
}

bool VisualShader::_try_get_node_field(const VisualShaderNode *in_node, const String &in_field, Variant &out_value) {
	const VisualShaderNodeResizableBase *resizable = Object::cast_to<VisualShaderNodeResizableBase>(in_node);
	const VisualShaderNodeGroupBase *group = Object::cast_to<VisualShaderNodeGroupBase>(in_node);
	const VisualShaderNodeExpression *expression = Object::cast_to<VisualShaderNodeExpression>(in_node);
	if (resizable && in_field == "size") {
		out_value = resizable->get_size();
	} else if (group && in_field == "input_ports") {
		out_value = group->get_inputs();
	} else if (group && in_field == "output_ports") {
		out_value = group->get_outputs();
	} else if (expression && in_field == "expression") {
		out_value = expression->get_expression();
	} else {
		return false;
	}
	return true;
}

bool VisualShader::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String path = in_name_arg;
	if (path == "mode") {
		out_ret = get_mode();
		return true;
	}
	if (path.begins_with("nodes/")) {
		return _try_get_node_property(path, out_ret);
	}
	if (path.begins_with("varyings/")) {
		const Varying *varying = varyings.getptr(path.get_slicec('/', 1));
		out_ret = varying ? varying->to_string() : String();
		return true;
	}
#ifdef TOOLS_ENABLED
	if (path.begins_with("preview_params/") && Engine::get_singleton()->is_editor_hint()) {
		const Variant *value = preview_params.getptr(path.get_slicec('/', 1));
		out_ret = value ? VariantUtilityFunctions::var_to_str(*value) : String();
		return true;
	}
#endif // TOOLS_ENABLED
	return _try_get_shader_option(path, out_ret);
}

bool VisualShader::_try_get_shader_option(const String &in_name, Variant &out_value) const {
	const String option = in_name.get_slicec('/', 1);
	if (in_name.begins_with("flags/")) {
		out_value = render_mode_flags.has(option);
	} else if (in_name.begins_with("modes/")) {
		out_value = _stored_choice(render_modes, option);
	} else if (in_name == "stencil/enabled") {
		out_value = stencil_enabled;
	} else if (in_name == "stencil/reference") {
		out_value = stencil_reference;
	} else if (in_name.begins_with("stencil_flags/")) {
		out_value = stencil_flags.has(option);
	} else if (in_name.begins_with("stencil_modes/")) {
		out_value = _stored_choice(stencil_modes, option);
	} else {
		return false;
	}
	return true;
}

bool VisualShader::_try_get_node_property(const String &in_name, Variant &out_value) const {
	const Type type = _function_type(in_name.get_slicec('/', 1));
	const String index = in_name.get_slicec('/', 2);
	if (index == "connections") {
		out_value = _stored_links(type);
		return true;
	}
	const int id = index.to_int();
	const String field = in_name.get_slicec('/', 3);
	if (field == "node") {
		out_value = get_node(type, id);
		return true;
	}
	if (field == "position") {
		out_value = get_node_position(type, id);
		return true;
	}
	return _try_get_node_field(get_node(type, id).ptr(), field, out_value);
}

// Only signals the change. The graphs and options stay as they are.
void VisualShader::reset_state() {
	emit_changed();
}

// A property that is saved but not shown in the inspector.
static PropertyInfo _saved_property(Variant::Type in_type, const String &in_name) {
	return PropertyInfo(in_type, in_name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR);
}

// The choice and switch properties of one list of shader modes.
struct ModeProperties {
	HashMap<String, String> choices;
	HashSet<String> switches;

	void add_option(const String &in_name, const String &in_option) {
		String &hint = choices[in_name];
		hint += (hint.is_empty() ? "" : ",") + in_option;
	}

	void add(const ShaderLanguage::ModeInfo &in_info) {
		if (in_info.options.is_empty()) {
			switches.insert(String(in_info.name));
			return;
		}
		for (int i = 0; i < in_info.options.size(); i++) {
			add_option(in_info.name, String(in_info.options[i]).capitalize());
		}
	}

	// "disabled" is a switch of its own. The other choices keep their index.
	void add_depth_test(const ShaderLanguage::ModeInfo &in_info) {
		switches.insert("depth_test_disabled");
		for (int i = 0; i < in_info.options.size(); i++) {
			if (in_info.options[i] != "disabled") {
				add_option(in_info.name, vformat("%s:%s", String(in_info.options[i]).capitalize(), i));
			}
		}
	}

	void push_to(List<PropertyInfo> *out_list, const String &in_choice_group, const String &in_switch_group) const {
		for (const KeyValue<String, String> &E : choices) {
			out_list->push_back(PropertyInfo(Variant::INT, in_choice_group + "/" + E.key, PROPERTY_HINT_ENUM, E.value));
		}
		for (const String &E : switches) {
			out_list->push_back(PropertyInfo(Variant::BOOL, in_switch_group + "/" + E));
		}
	}
};

void VisualShader::_list_render_mode_properties(List<PropertyInfo> *out_list) const {
	ModeProperties properties;
	for (const ShaderLanguage::ModeInfo &info : ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::ShaderMode(shader_mode))) {
		if (info.name == "depth_test") {
			properties.add_depth_test(info);
		} else {
			properties.add(info);
		}
	}
	properties.push_to(out_list, PNAME("modes"), PNAME("flags"));
}

void VisualShader::_list_stencil_properties(List<PropertyInfo> *out_list) const {
	const Vector<ShaderLanguage::ModeInfo> &infos = ShaderTypes::get_singleton()->get_stencil_modes(RenderingSystemEnums::ShaderMode(shader_mode));
	if (infos.is_empty()) {
		return;
	}
	out_list->push_back(PropertyInfo(Variant::BOOL, vformat("%s/%s", PNAME("stencil"), PNAME("enabled")), PROPERTY_HINT_GROUP_ENABLE));
	out_list->push_back(PropertyInfo(Variant::INT, vformat("%s/%s", PNAME("stencil"), PNAME("reference")), PROPERTY_HINT_RANGE, "0,255,1"));
	ModeProperties properties;
	for (const ShaderLanguage::ModeInfo &info : infos) {
		properties.add(info);
	}
	properties.push_to(out_list, PNAME("stencil_modes"), PNAME("stencil_flags"));
}

void VisualShader::_list_node_properties(Type in_type, List<PropertyInfo> *out_list) const {
	const String group = "nodes/" + String(PROPERTY_FUNCTION_NAMES[in_type]);
	for (const KeyValue<int, ShaderGraph::Node> &E : graph[in_type]->get_nodes()) {
		const String path = group + "/" + itos(E.key);
		if (E.key != ShaderGraph::NODE_ID_OUTPUT) {
			out_list->push_back(PropertyInfo(Variant::OBJECT, path + "/node", PROPERTY_HINT_RESOURCE_TYPE, VisualShaderNode::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_ALWAYS_DUPLICATE));
		}
		out_list->push_back(_saved_property(Variant::VECTOR2, path + "/position"));
		if (Object::cast_to<VisualShaderNodeGroupBase>(E.value.node.ptr())) {
			out_list->push_back(_saved_property(Variant::VECTOR2, path + "/size"));
			out_list->push_back(_saved_property(Variant::STRING, path + "/input_ports"));
			out_list->push_back(_saved_property(Variant::STRING, path + "/output_ports"));
		}
		if (Object::cast_to<VisualShaderNodeExpression>(E.value.node.ptr())) {
			out_list->push_back(_saved_property(Variant::STRING, path + "/expression"));
		}
	}
	out_list->push_back(_saved_property(Variant::PACKED_INT32_ARRAY, group + "/connections"));
}

void VisualShader::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::INT, PNAME("mode"), PROPERTY_HINT_ENUM, "Spatial,CanvasItem,Particles,Sky,Fog,TextureBlit"));
	_list_render_mode_properties(in_list_arg);
	_list_stencil_properties(in_list_arg);
	for (const KeyValue<String, Varying> &E : varyings) {
		in_list_arg->push_back(_saved_property(Variant::STRING, "varyings/" + E.key));
	}
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		for (const KeyValue<String, Variant> &E : preview_params) {
			in_list_arg->push_back(_saved_property(Variant::STRING, "preview_params/" + E.key));
		}
	}
#endif // TOOLS_ENABLED
	for (int i = 0; i < TYPE_MAX; i++) {
		_list_node_properties(Type(i), in_list_arg);
	}
}

void VisualShader::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "code") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

/* The shader header. */

// The GLSL name of each function.
static const char *const CODE_FUNCTION_NAMES[VisualShader::TYPE_MAX] = { "vertex", "fragment", "light", "start", "process", "collide", "start_custom", "process_custom", "sky", "fog", "blit" };

// The language lists start and process for particles. The other three are folded into them.
bool VisualShader::_has_function(int in_type) const {
	const String function_name = CODE_FUNCTION_NAMES[in_type];
	if (ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(shader_mode)).has(function_name)) {
		return true;
	}
	return shader_mode == Shader::MODE_PARTICLES && (function_name == "start_custom" || function_name == "process_custom" || function_name == "collide");
}

String VisualShader::_shader_header() const {
	static const char *const MODE_NAMES[Shader::MODE_MAX] = { "spatial", "canvas_item", "particles", "sky", "fog", "texture_blit" };
	String header = String("shader_type ") + MODE_NAMES[shader_mode] + ";\n";
	header += _render_mode_statement();
	header += _stencil_mode_statement();
	if (shader_mode == Shader::MODE_TEXTURE_BLIT) {
		header += "uniform sampler2D source_texture0 : hint_blit_source0;\n";
		header += "uniform sampler2D source_texture1 : hint_blit_source1;\n";
		header += "uniform sampler2D source_texture2 : hint_blit_source2;\n";
		header += "uniform sampler2D source_texture3 : hint_blit_source3;\n\n";
	}
	return header;
}

// Every choice is written out, because leaving one out is not the same as its default.
String VisualShader::_render_mode_statement() const {
	Vector<String> words;
	Vector<String> switches;
	for (const ShaderLanguage::ModeInfo &info : ShaderTypes::get_singleton()->get_modes(RenderingSystemEnums::ShaderMode(shader_mode))) {
		const String mode_name = info.name;
		if (mode_name == "depth_test" && render_mode_flags.has("depth_test_disabled")) {
			switches.push_back("depth_test_disabled");
		} else if (!info.options.is_empty()) {
			const int choice = _stored_choice(render_modes, mode_name);
			words.push_back(mode_name + "_" + String(info.options[choice >= 0 && choice < info.options.size() ? choice : 0]));
		} else if (render_mode_flags.has(mode_name)) {
			switches.push_back(mode_name);
		}
	}
	words.append_array(switches);
	return words.is_empty() ? String() : "render_mode " + String(", ").join(words) + ";\n\n";
}

// Written only when stencil is on and the shader reads or writes the buffer.
String VisualShader::_stencil_mode_statement() const {
	const Vector<ShaderLanguage::ModeInfo> &infos = ShaderTypes::get_singleton()->get_stencil_modes(RenderingSystemEnums::ShaderMode(shader_mode));
	const bool accesses = stencil_flags.has("read") || stencil_flags.has("write") || stencil_flags.has("write_depth_fail");
	if (!stencil_enabled || infos.is_empty() || !accesses) {
		return String();
	}
	Vector<String> words;
	Vector<String> switches;
	for (const ShaderLanguage::ModeInfo &info : infos) {
		const String entry_name = info.name;
		const int *choice = stencil_modes.getptr(entry_name);
		if (info.options.is_empty()) {
			if (stencil_flags.has(entry_name)) {
				switches.push_back(entry_name);
			}
		} else if (choice && *choice >= 0 && *choice < info.options.size()) {
			words.push_back(entry_name + "_" + String(info.options[*choice]));
		}
	}
	words.append_array(switches);
	words.push_back(itos(stencil_reference));
	return "stencil_mode " + String(", ").join(words) + ";\n\n";
}

/* What the nodes ask of the shader. */

// Gathered from every function before any code is written.
struct VisualShader::NodeUses {
	String global_expressions;
	int global_expression_count = 0;
	HashSet<String> referenced_parameters;
	List<VisualShaderNodeParameter *> parameters;
	HashMap<int, List<int>> emitters;
	HashMap<int, List<int>> varying_setters;
};

void VisualShader::_add_node_use(Type in_type, int in_id, const Ref<VisualShaderNode> &in_node, NodeUses &io_uses) const {
	const Ref<VisualShaderNodeGlobalExpression> expression = in_node;
	if (expression.is_valid()) {
		io_uses.global_expressions += _global_expression_block(expression, get_mode(), in_type, io_uses.global_expression_count++);
	}
	const Ref<VisualShaderNodeParameterRef> reference = in_node;
	if (reference.is_valid()) {
		io_uses.referenced_parameters.insert(reference->get_parameter_name());
	}
	const Ref<VisualShaderNodeParameter> parameter = in_node;
	if (parameter.is_valid()) {
		io_uses.parameters.push_back(parameter.ptr());
	}
	const Ref<VisualShaderNodeVaryingSetter> setter = in_node;
	if (setter.is_valid() && setter->is_input_port_connected(0)) {
		io_uses.varying_setters[in_type].push_back(in_id);
	}
	const Ref<VisualShaderNodeParticleEmit> emitter = in_node;
	if (emitter.is_valid()) {
		io_uses.emitters[in_type].push_back(in_id);
	}
}

VisualShader::NodeUses VisualShader::_collect_node_uses() const {
	NodeUses uses;
	for (int i = 0; i < TYPE_MAX; i++) {
		if (!_has_function(i)) {
			continue;
		}
		for (const KeyValue<int, ShaderGraph::Node> &E : graph[i]->get_nodes()) {
			_add_node_use(Type(i), E.key, E.value.node, uses);
		}
	}
	return uses;
}

/* Uniforms and varyings. */

// A referenced parameter is declared up front. The graph declares the rest as it reaches them.
void VisualShader::_write_referenced_parameters(const NodeUses &in_uses, StringBuilder &out_global) const {
	// Parameters ignore the function type, so each gets its position in the list.
	int position = 0;
	for (VisualShaderNodeParameter *parameter : in_uses.parameters) {
		const bool referenced = in_uses.referenced_parameters.has(parameter->get_parameter_name());
		if (referenced) {
			out_global += parameter->generate_global(get_mode(), Type(position), -1);
		}
		parameter->set_global_code_generated(referenced);
		position++;
	}
}

struct VaryingGlsl {
	const char *type;
	const char *zero;
	bool integer;
};

// A saved file can name any type number. Unknown ones have no spelling.
static VaryingGlsl _varying_glsl(VisualShader::VaryingType in_type) {
	static const VaryingGlsl SPELLINGS[VisualShader::VARYING_TYPE_MAX] = {
		{ "float ", "0.0", false },
		{ "int ", "0", true },
		{ "uint ", "0u", true },
		{ "vec2 ", "vec2(0.0)", false },
		{ "vec3 ", "vec3(0.0)", false },
		{ "vec4 ", "vec4(0.0)", false },
		{ "bool ", "false", false },
		{ "mat4 ", "mat4(1.0)", false },
	};
	const int index = int(in_type);
	return index >= 0 && index < VisualShader::VARYING_TYPE_MAX ? SPELLINGS[index] : VaryingGlsl{ "", "", false };
}

// Integers cannot be interpolated, so the ones leaving the vertex function are flat.
void VisualShader::_write_varyings(StringBuilder &out_global) const {
	if (varyings.is_empty()) {
		return;
	}
	out_global += "\n// Varyings\n";
	for (const KeyValue<String, Varying> &E : varyings) {
		const VaryingGlsl glsl = _varying_glsl(E.value.type);
		const bool flat = glsl.integer && E.value.mode == VARYING_MODE_VERTEX_TO_FRAG_LIGHT;
		out_global += String("varying ") + (flat ? "flat " : "") + glsl.type + "var_" + E.key + ";\n";
	}
	out_global += "\n";
}

/* Functions. */

// The parts of a shader while it is being written.
struct VisualShader::ShaderText {
	StringBuilder global;
	StringBuilder per_node;
	HashMap<ShaderGraph::Type, StringBuilder> per_function;
	StringBuilder functions;
	Vector<ShaderGraph::DefaultTextureParam> default_textures;
	HashSet<StringName> classes;
	// Where in functions each body starts.
	HashMap<int, int> body_offsets;
	HashSet<int> empty_functions;
	HashMap<int, String> particle_bodies;
};

// Whether this function is the one that sets the varying.
bool VisualShader::_is_set_in(const Varying &in_varying, int in_type) const {
	if (shader_mode != Shader::MODE_SPATIAL && shader_mode != Shader::MODE_CANVAS_ITEM) {
		return false;
	}
	return (in_varying.mode == VARYING_MODE_VERTEX_TO_FRAG_LIGHT && in_type == TYPE_VERTEX) || (in_varying.mode == VARYING_MODE_FRAG_TO_LIGHT && in_type == TYPE_FRAGMENT);
}

// Spatial and canvas shaders drop a function with nothing to do. Other modes keep all of theirs.
bool VisualShader::_is_empty_function(int in_type) const {
	if (shader_mode != Shader::MODE_SPATIAL && shader_mode != Shader::MODE_CANVAS_ITEM) {
		return false;
	}
	for (const KeyValue<String, Varying> &E : varyings) {
		if (_is_set_in(E.value, in_type)) {
			return false;
		}
	}
	for (const ShaderGraph::Connection &link : graph[in_type]->get_connections()) {
		if (link.to_node == ShaderGraph::NODE_ID_OUTPUT) {
			return false;
		}
	}
	return true;
}

// A varying that no connected setter writes gets zero, so the next stage reads a known value.
String VisualShader::_default_varying_assignments(int in_type, const NodeUses &in_uses) const {
	HashSet<String> assigned;
	if (const List<int> *setters = in_uses.varying_setters.getptr(in_type)) {
		for (const int id : *setters) {
			const Ref<VisualShaderNodeVaryingSetter> setter = graph[in_type]->get_node(id);
			assigned.insert(setter->get_varying_name());
		}
	}
	String assignments;
	for (const KeyValue<String, Varying> &E : varyings) {
		if (_is_set_in(E.value, in_type) && !assigned.has(E.value.name)) {
			assignments += "\tvar_" + E.key + " = " + _varying_glsl(E.value.type).zero + ";\n";
		}
	}
	return assignments;
}

using LinkIndex = HashMap<ShaderGraph::ConnectionKey, const List<ShaderGraph::Connection>::Element *>;

// Indexes the links by the port at each end, so the writer finds them fast.
static void _index_links(const List<ShaderGraph::Connection> &in_links, LinkIndex &out_inputs, LinkIndex &out_outputs) {
	for (const List<ShaderGraph::Connection>::Element *E = in_links.front(); E; E = E->next()) {
		ShaderGraph::ConnectionKey from;
		from.node = E->get().from_node;
		from.port = E->get().from_port;
		out_outputs.insert(from, E);
		ShaderGraph::ConnectionKey to;
		to.node = E->get().to_node;
		to.port = E->get().to_port;
		out_inputs.insert(to, E);
	}
}

void VisualShader::_write_function(int in_type, const NodeUses &in_uses, ShaderText &io_text) const {
	if (_is_empty_function(in_type)) {
		io_text.empty_functions.insert(in_type);
		return;
	}

	LinkIndex inputs;
	LinkIndex outputs;
	_index_links(graph[in_type]->get_connections(), inputs, outputs);

	StringBuilder body;
	if (shader_mode != Shader::MODE_PARTICLES) {
		body += "\nvoid " + String(CODE_FUNCTION_NAMES[in_type]) + "() {\n";
	}
	io_text.body_offsets.insert(in_type, io_text.functions.get_string_length() + body.get_string_length());

	HashSet<int> processed;
	const auto write = [&](int in_node, HashMap<ShaderGraph::Type, StringBuilder> *in_per_function) {
		graph[in_type]->write_node(&io_text.global, &io_text.per_node, in_per_function, body, io_text.default_textures, inputs, outputs, in_node, processed, false, io_text.classes, ShaderGraph::Type(in_type), shader_mode);
	};
	// The output node pulls in all it depends on. Setters and emitters need not feed it.
	write(ShaderGraph::NODE_ID_OUTPUT, &io_text.per_function);
	if (const List<int> *setters = in_uses.varying_setters.getptr(in_type)) {
		for (const int id : *setters) {
			write(id, nullptr);
		}
	}
	if (const List<int> *emitters = in_uses.emitters.getptr(in_type)) {
		for (const int id : *emitters) {
			write(id, &io_text.per_function);
		}
	}

	if (shader_mode == Shader::MODE_PARTICLES) {
		io_text.particle_bodies.insert(in_type, body.as_string());
		return;
	}
	body += _default_varying_assignments(in_type, in_uses);
	body += "}\n";
	io_text.functions += body.as_string();
}

/* Particle functions. */

// A body in braces, one level deeper than the node code is written.
static String _braced_block(const String &in_body) {
	return "\t{\n" + in_body.replace("\n\t", "\n\t\t") + "\t}\n";
}

static String _particle_start_function(const String &in_start, const String &in_custom) {
	String code = "void start() {\n\tuint __seed = __hash(NUMBER + uint(1) + RANDOM_SEED);\n\n";
	code += _braced_block(in_start);
	if (!in_custom.is_empty()) {
		code += "\t\n" + _braced_block(in_custom);
	}
	return code + "}\n\n";
}

// The collision body runs instead of the process body while a particle touches something.
static String _particle_motion_block(const String &in_process, const String &in_collide) {
	if (in_collide.is_empty()) {
		return in_process.is_empty() ? String() : _braced_block(in_process);
	}
	String code = "\t{\n\t\tif (COLLIDED) {\n\n" + in_collide.replace("\n\t", "\n\t\t\t");
	if (!in_process.is_empty()) {
		code += "\t\t} else {\n\n" + in_process.replace("\n\t", "\n\t\t\t");
	}
	return code + "\t\t}\n\t}\n";
}

static String _particle_process_function(const String &in_process, const String &in_collide, const String &in_custom) {
	const String motion = _particle_motion_block(in_process, in_collide);
	if (motion.is_empty() && in_custom.is_empty()) {
		return String();
	}
	String code = "void process() {\n\tuint __seed = __hash(NUMBER + uint(1) + RANDOM_SEED);\n\n" + motion;
	if (!in_custom.is_empty()) {
		code += motion.is_empty() ? "" : "\t\n";
		code += _braced_block(in_custom);
	}
	return code + "}\n\n";
}

// Random numbers and rotations that particle nodes call.
static const char *const PARTICLE_HELPERS = R"(float __rand_from_seed(inout uint seed) {
	int k;
	int s = int(seed);
	if (s == 0)
	s = 305420679;
	k = s / 127773;
	s = 16807 * (s - k * 127773) - 2836 * k;
	if (s < 0)
		s += 2147483647;
	seed = uint(s);
	return float(seed % uint(65536)) / 65535.0;
}

float __rand_from_seed_m1_p1(inout uint seed) {
	return __rand_from_seed(seed) * 2.0 - 1.0;
}

float __randf_range(inout uint seed, float from, float to) {
	return __rand_from_seed(seed) * (to - from) + from;
}

uint __hash(uint x) {
	x = ((x >> uint(16)) ^ x) * uint(73244475);
	x = ((x >> uint(16)) ^ x) * uint(73244475);
	x = (x >> uint(16)) ^ x;
	return x;
}

mat3 __build_rotation_mat3(vec3 axis, float angle) {
	axis = normalize(axis);
	float s = sin(angle);
	float c = cos(angle);
	float oc = 1.0 - c;
	return mat3(vec3(oc * axis.x * axis.x + c, oc * axis.x * axis.y - axis.z * s, oc * axis.z * axis.x + axis.y * s), vec3(oc * axis.x * axis.y + axis.z * s, oc * axis.y * axis.y + c, oc * axis.y * axis.z - axis.x * s), vec3(oc * axis.z * axis.x - axis.y * s, oc * axis.y * axis.z + axis.x * s, oc * axis.z * axis.z + c));
}

mat4 __build_rotation_mat4(vec3 axis, float angle) {
	axis = normalize(axis);
	float s = sin(angle);
	float c = cos(angle);
	float oc = 1.0 - c;
	return mat4(vec4(oc * axis.x * axis.x + c, oc * axis.x * axis.y - axis.z * s, oc * axis.z * axis.x + axis.y * s, 0), vec4(oc * axis.x * axis.y + axis.z * s, oc * axis.y * axis.y + c, oc * axis.y * axis.z - axis.x * s, 0), vec4(oc * axis.z * axis.x - axis.y * s, oc * axis.y * axis.z + axis.x * s, oc * axis.z * axis.z + c, 0), vec4(0, 0, 0, 1));
}

vec2 __get_random_unit_vec2(inout uint seed) {
	return normalize(vec2(__rand_from_seed_m1_p1(seed), __rand_from_seed_m1_p1(seed)));
}

vec3 __get_random_unit_vec3(inout uint seed) {
	return normalize(vec3(__rand_from_seed_m1_p1(seed), __rand_from_seed_m1_p1(seed), __rand_from_seed_m1_p1(seed)));
}

)";

/* Assembly. */

// Puts each function's shared per function code at the top of its body.
String VisualShader::_with_per_function_code(ShaderText &io_text) const {
	String text = io_text.functions.as_string();
	String added_functions;
	// Last first, so that an insertion never moves an offset that is still to be used.
	for (int i = TYPE_MAX - 1; i >= 0; i--) {
		if (!_has_function(i)) {
			continue;
		}
		const String block = io_text.per_function[ShaderGraph::Type(i)].as_string();
		if (block.is_empty()) {
			continue;
		}
		if (io_text.empty_functions.has(i)) {
			added_functions += "\nvoid " + String(CODE_FUNCTION_NAMES[i]) + "() {\n" + block + "}\n";
		} else {
			text = text.insert(io_text.body_offsets[i], block);
		}
	}
	return added_functions + text;
}

String VisualShader::_assemble_code(const NodeUses &in_uses, ShaderText &io_text) const {
	String text = io_text.global.as_string() + "\n\n";
	if (shader_mode == Shader::MODE_PARTICLES) {
		text += PARTICLE_HELPERS;
	}
	text += io_text.per_node.as_string();
	text += in_uses.global_expressions;
	text += _with_per_function_code(io_text);
	return text;
}

// Updating is const because Shader calls it from queries.
void VisualShader::_publish_code(const String &in_code, const Vector<ShaderGraph::DefaultTextureParam> &in_default_textures) const {
	VisualShader *self = const_cast<VisualShader *>(this);
	self->set_code(in_code);
	for (const ShaderGraph::DefaultTextureParam &param : in_default_textures) {
		int index = 0;
		for (const Ref<Texture> &texture : param.params) {
			self->set_default_texture_parameter(param.name, texture, index++);
		}
	}
	if (previous_code != in_code) {
		self->emit_changed();
	}
	previous_code = in_code;
}

void VisualShader::_update_shader() const {
	if (!dirty.is_set()) {
		return;
	}
	dirty.clear();

	const NodeUses uses = _collect_node_uses();
	ShaderText text;
	text.global += _shader_header();
	_write_referenced_parameters(uses, text.global);
	_write_varyings(text.global);
	for (int i = 0; i < TYPE_MAX; i++) {
		if (_has_function(i)) {
			_write_function(i, uses, text);
		}
	}
	if (shader_mode == Shader::MODE_PARTICLES) {
		HashMap<int, String> &bodies = text.particle_bodies;
		text.functions += _particle_start_function(bodies[TYPE_START], bodies[TYPE_START_CUSTOM]);
		text.functions += _particle_process_function(bodies[TYPE_PROCESS], bodies[TYPE_COLLIDE], bodies[TYPE_PROCESS_CUSTOM]);
	}
	_publish_code(_assemble_code(uses, text), text.default_textures);
}

void VisualShader::_queue_update() {
	if (dirty.is_set()) {
		return;
	}

	dirty.set();
	call_deferred(CACHED_NAME("_update_shader"));
}

void VisualShader::rebuild() {
	dirty.set();
	_update_shader();
}

void VisualShader::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &VisualShader::set_mode);

	ClassRegistry::bind_method(D_METHOD("add_node", "type", "node", "position", "id"), &VisualShader::add_node);
	ClassRegistry::bind_method(D_METHOD("get_node", "type", "id"), &VisualShader::get_node);

	ClassRegistry::bind_method(D_METHOD("set_node_position", "type", "id", "position"), &VisualShader::set_node_position);
	ClassRegistry::bind_method(D_METHOD("get_node_position", "type", "id"), &VisualShader::get_node_position);

	ClassRegistry::bind_method(D_METHOD("get_node_list", "type"), &VisualShader::get_node_list);
	ClassRegistry::bind_method(D_METHOD("get_valid_node_id", "type"), &VisualShader::get_valid_node_id);

	ClassRegistry::bind_method(D_METHOD("remove_node", "type", "id"), &VisualShader::remove_node);
	ClassRegistry::bind_method(D_METHOD("replace_node", "type", "id", "new_class"), &VisualShader::replace_node);

	ClassRegistry::bind_method(D_METHOD("is_node_connection", "type", "from_node", "from_port", "to_node", "to_port"), &VisualShader::is_node_connection);
	ClassRegistry::bind_method(D_METHOD("can_connect_nodes", "type", "from_node", "from_port", "to_node", "to_port"), &VisualShader::can_connect_nodes);

	ClassRegistry::bind_method(D_METHOD("connect_nodes", "type", "from_node", "from_port", "to_node", "to_port"), &VisualShader::connect_nodes);
	ClassRegistry::bind_method(D_METHOD("disconnect_nodes", "type", "from_node", "from_port", "to_node", "to_port"), &VisualShader::disconnect_nodes);
	ClassRegistry::bind_method(D_METHOD("connect_nodes_forced", "type", "from_node", "from_port", "to_node", "to_port"), &VisualShader::connect_nodes_forced);

	ClassRegistry::bind_method(D_METHOD("get_node_connections", "type"), &VisualShader::_get_node_connections);

	ClassRegistry::bind_method(D_METHOD("attach_node_to_frame", "type", "id", "frame"), &VisualShader::attach_node_to_frame);
	ClassRegistry::bind_method(D_METHOD("detach_node_from_frame", "type", "id"), &VisualShader::detach_node_from_frame);

	ClassRegistry::bind_method(D_METHOD("add_varying", "name", "mode", "type"), &VisualShader::add_varying);
	ClassRegistry::bind_method(D_METHOD("remove_varying", "name"), &VisualShader::remove_varying);
	ClassRegistry::bind_method(D_METHOD("has_varying", "name"), &VisualShader::has_varying);

	ClassRegistry::bind_method(D_METHOD("_set_preview_shader_parameter", "name", "value"), &VisualShader::_set_preview_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("_get_preview_shader_parameter", "name"), &VisualShader::_get_preview_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("_has_preview_shader_parameter", "name"), &VisualShader::_has_preview_shader_parameter);

	ClassRegistry::bind_method(D_METHOD("_update_shader"), &VisualShader::_update_shader);

	ADD_PROPERTY_DEFAULT("code", ""); // Inherited from Shader, prevents showing default code as override in docs.

	BIND_ENUM_VALUE(TYPE_VERTEX);
	BIND_ENUM_VALUE(TYPE_FRAGMENT);
	BIND_ENUM_VALUE(TYPE_LIGHT);
	BIND_ENUM_VALUE(TYPE_START);
	BIND_ENUM_VALUE(TYPE_PROCESS);
	BIND_ENUM_VALUE(TYPE_COLLIDE);
	BIND_ENUM_VALUE(TYPE_START_CUSTOM);
	BIND_ENUM_VALUE(TYPE_PROCESS_CUSTOM);
	BIND_ENUM_VALUE(TYPE_SKY);
	BIND_ENUM_VALUE(TYPE_FOG);
	BIND_ENUM_VALUE(TYPE_TEXTURE_BLIT);
	BIND_ENUM_VALUE(TYPE_MAX);

	BIND_ENUM_VALUE(VARYING_MODE_VERTEX_TO_FRAG_LIGHT);
	BIND_ENUM_VALUE(VARYING_MODE_FRAG_TO_LIGHT);
	BIND_ENUM_VALUE(VARYING_MODE_MAX);

	BIND_ENUM_VALUE(VARYING_TYPE_FLOAT);
	BIND_ENUM_VALUE(VARYING_TYPE_INT);
	BIND_ENUM_VALUE(VARYING_TYPE_UINT);
	BIND_ENUM_VALUE(VARYING_TYPE_VECTOR_2D);
	BIND_ENUM_VALUE(VARYING_TYPE_VECTOR_3D);
	BIND_ENUM_VALUE(VARYING_TYPE_VECTOR_4D);
	BIND_ENUM_VALUE(VARYING_TYPE_BOOLEAN);
	BIND_ENUM_VALUE(VARYING_TYPE_TRANSFORM);
	BIND_ENUM_VALUE(VARYING_TYPE_MAX);

	BIND_CONSTANT(ShaderGraph::NODE_ID_INVALID);
	BIND_CONSTANT(ShaderGraph::NODE_ID_OUTPUT);
}

VisualShader::VisualShader() {
	dirty.set();
	for (int i = 0; i < TYPE_MAX; i++) {
		Ref<VisualShaderNodeOutput> output;
		if (i > (int)TYPE_LIGHT && i < (int)TYPE_SKY) {
			Ref<VisualShaderNodeParticleOutput> particle_output;
			particle_output.instantiate();
			output = particle_output;
		} else {
			output.instantiate();
		}
		output->shader_type = Type(i);
		output->shader_mode = shader_mode;

		graph[i].instantiate();
		graph[i]->add_node(output, Vector2(400, 150), ShaderGraph::NODE_ID_OUTPUT);
		graph[i]->connect("graph_changed", member_callable(this, &VisualShader::_queue_update));
	}
}

/* The built-in inputs of each shader mode and function. */

const VisualShaderNodeInput::Port VisualShaderNodeInput::ports[] = {
	// Spatial

	// Entity3D, Vertex
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "binormal", "BINORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "camera_direction_world", "CAMERA_DIRECTION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "camera_position_world", "CAMERA_POSITION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "camera_visible_layers", "CAMERA_VISIBLE_LAYERS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "clip_space_far", "CLIP_SPACE_FAR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom0", "CUSTOM0" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom1", "CUSTOM1" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom2", "CUSTOM2" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom3", "CUSTOM3" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "exposure", "EXPOSURE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "eye_offset", "EYE_OFFSET" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_BOOLEAN, "in_shadow_pass", "IN_SHADOW_PASS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "instance_custom", "INSTANCE_CUSTOM" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "instance_id", "INSTANCE_ID" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_projection_matrix", "INV_PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_view_matrix", "INV_VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "model_matrix", "MODEL_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "modelview_matrix", "MODELVIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "node_position_view", "NODE_POSITION_VIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "node_position_world", "NODE_POSITION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "NORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_BOOLEAN, "output_is_srgb", "OUTPUT_IS_SRGB" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "point_size", "POINT_SIZE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "projection_matrix", "PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "roughness", "ROUGHNESS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "tangent", "TANGENT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV2" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "vertex", "VERTEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "vertex_id", "VERTEX_ID" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_BOOLEAN, "is_multiview", "IS_MULTIVIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_index", "VIEW_INDEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "view_matrix", "VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_mono_left", "VIEW_MONO_LEFT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_right", "VIEW_RIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "VIEWPORT_SIZE" },

	// Entity3D, Fragment
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "binormal", "BINORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "camera_direction_world", "CAMERA_DIRECTION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "camera_position_world", "CAMERA_POSITION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "camera_visible_layers", "CAMERA_VISIBLE_LAYERS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "clip_space_far", "CLIP_SPACE_FAR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "exposure", "EXPOSURE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "eye_offset", "EYE_OFFSET" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_BOOLEAN, "front_facing", "FRONT_FACING" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_BOOLEAN, "in_shadow_pass", "IN_SHADOW_PASS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_projection_matrix", "INV_PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_view_matrix", "INV_VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_TRANSFORM, "model_matrix", "MODEL_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "node_position_view", "NODE_POSITION_VIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "node_position_world", "NODE_POSITION_WORLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "NORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_BOOLEAN, "output_is_srgb", "OUTPUT_IS_SRGB" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "point_coord", "POINT_COORD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_TRANSFORM, "projection_matrix", "PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "tangent", "TANGENT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV2" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "vertex", "VERTEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light_vertex", "LIGHT_VERTEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "view", "VIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_BOOLEAN, "is_multiview", "IS_MULTIVIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_index", "VIEW_INDEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_TRANSFORM, "view_matrix", "VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_mono_left", "VIEW_MONO_LEFT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR_INT, "view_right", "VIEW_RIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "VIEWPORT_SIZE" },

	// Entity3D, Light
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "albedo", "ALBEDO" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "alpha", "ALPHA" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "attenuation", "ATTENUATION" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "backlight", "BACKLIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "clip_space_far", "CLIP_SPACE_FAR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "diffuse", "DIFFUSE_LIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "exposure", "EXPOSURE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_BOOLEAN, "in_shadow_pass", "IN_SHADOW_PASS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_projection_matrix", "INV_PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_TRANSFORM, "inv_view_matrix", "INV_VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light", "LIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light_color", "LIGHT_COLOR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_BOOLEAN, "light_is_directional", "LIGHT_IS_DIRECTIONAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "metallic", "METALLIC" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_TRANSFORM, "model_matrix", "MODEL_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "NORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_BOOLEAN, "output_is_srgb", "OUTPUT_IS_SRGB" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_TRANSFORM, "projection_matrix", "PROJECTION_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "roughness", "ROUGHNESS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "specular", "SPECULAR_LIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "specular_amount", "SPECULAR_AMOUNT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV2" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "view", "VIEW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_TRANSFORM, "view_matrix", "VIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "VIEWPORT_SIZE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_BOOLEAN, "is_multiview", "IS_MULTIVIEW" },

	// Canvas Item

	// Canvas Item, Vertex
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_BOOLEAN, "at_light_pass", "AT_LIGHT_PASS" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "canvas_matrix", "CANVAS_MATRIX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom0", "CUSTOM0" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom1", "CUSTOM1" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "instance_custom", "INSTANCE_CUSTOM" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "instance_id", "INSTANCE_ID" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "model_matrix", "MODEL_MATRIX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "point_size", "POINT_SIZE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "screen_matrix", "SCREEN_MATRIX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "texture_pixel_size", "TEXTURE_PIXEL_SIZE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "vertex", "VERTEX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR_INT, "vertex_id", "VERTEX_ID" },

	// Canvas Item, Fragment
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_BOOLEAN, "at_light_pass", "AT_LIGHT_PASS" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SAMPLER, "normal_texture", "NORMAL_TEXTURE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "point_coord", "POINT_COORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "region_rect", "REGION_RECT" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_pixel_size", "SCREEN_PIXEL_SIZE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "specular_shininess", "SPECULAR_SHININESS" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SAMPLER, "specular_shininess_texture", "SPECULAR_SHININESS_TEXTURE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SAMPLER, "texture", "TEXTURE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "texture_pixel_size", "TEXTURE_PIXEL_SIZE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "vertex", "VERTEX" },

	// Canvas Item, Light
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "light", "LIGHT" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "light_color", "LIGHT_COLOR" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light_direction", "LIGHT_DIRECTION" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "light_energy", "LIGHT_ENERGY" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_BOOLEAN, "light_is_directional", "LIGHT_IS_DIRECTIONAL" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light_position", "LIGHT_POSITION" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light_vertex", "LIGHT_VERTEX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "NORMAL" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "point_coord", "POINT_COORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "shadow", "SHADOW_MODULATE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "specular_shininess", "SPECULAR_SHININESS" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SAMPLER, "texture", "TEXTURE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "texture_pixel_size", "TEXTURE_PIXEL_SIZE" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },

	// Particles, Start
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_BOOLEAN, "active", "ACTIVE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom", "CUSTOM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR, "delta", "DELTA" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_TRANSFORM, "emission_transform", "EMISSION_TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "index", "INDEX" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR, "lifetime", "LIFETIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "number", "NUMBER" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "random_seed", "RANDOM_SEED" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_TRANSFORM, "transform", "TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_VECTOR_3D, "velocity", "VELOCITY" },

	// Particles, Start (Custom)
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_BOOLEAN, "active", "ACTIVE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom", "CUSTOM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "delta", "DELTA" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_TRANSFORM, "emission_transform", "EMISSION_TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "index", "INDEX" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "lifetime", "LIFETIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "number", "NUMBER" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "random_seed", "RANDOM_SEED" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_TRANSFORM, "transform", "TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_3D, "velocity", "VELOCITY" },

	// Particles, Process
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_BOOLEAN, "active", "ACTIVE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_VECTOR_3D, "attractor_force", "ATTRACTOR_FORCE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom", "CUSTOM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR, "delta", "DELTA" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_TRANSFORM, "emission_transform", "EMISSION_TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "index", "INDEX" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR, "lifetime", "LIFETIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "number", "NUMBER" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "random_seed", "RANDOM_SEED" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_BOOLEAN, "restart", "RESTART" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_TRANSFORM, "transform", "TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_VECTOR_3D, "velocity", "VELOCITY" },

	// Particles, Process (Custom)
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_BOOLEAN, "active", "ACTIVE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_3D, "attractor_force", "ATTRACTOR_FORCE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom", "CUSTOM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "delta", "DELTA" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_TRANSFORM, "emission_transform", "EMISSION_TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "index", "INDEX" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "lifetime", "LIFETIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "number", "NUMBER" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "random_seed", "RANDOM_SEED" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_BOOLEAN, "restart", "RESTART" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_TRANSFORM, "transform", "TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_VECTOR_3D, "velocity", "VELOCITY" },

	// Particles, Collide
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_BOOLEAN, "active", "ACTIVE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_VECTOR_3D, "attractor_force", "ATTRACTOR_FORCE" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR, "collision_depth", "COLLISION_DEPTH" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_VECTOR_3D, "collision_normal", "COLLISION_NORMAL" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "COLOR" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_VECTOR_4D, "custom", "CUSTOM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR, "delta", "DELTA" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_TRANSFORM, "emission_transform", "EMISSION_TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "index", "INDEX" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR, "lifetime", "LIFETIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "number", "NUMBER" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR_UINT, "random_seed", "RANDOM_SEED" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_BOOLEAN, "restart", "RESTART" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_TRANSFORM, "transform", "TRANSFORM" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_VECTOR_3D, "velocity", "VELOCITY" },

	// Sky, Sky
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "at_cubemap_pass", "AT_CUBEMAP_PASS" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "at_half_res_pass", "AT_HALF_RES_PASS" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "at_quarter_res_pass", "AT_QUARTER_RES_PASS" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "eyedir", "EYEDIR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_4D, "half_res_color", "HALF_RES_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light0_color", "LIGHT0_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light0_direction", "LIGHT0_DIRECTION" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "light0_enabled", "LIGHT0_ENABLED" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "light0_energy", "LIGHT0_ENERGY" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light1_color", "LIGHT1_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light1_direction", "LIGHT1_DIRECTION" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "light1_enabled", "LIGHT1_ENABLED" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "light1_energy", "LIGHT1_ENERGY" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light2_color", "LIGHT2_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light2_direction", "LIGHT2_DIRECTION" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "light2_enabled", "LIGHT2_ENABLED" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "light2_energy", "LIGHT2_ENERGY" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light3_color", "LIGHT3_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "light3_direction", "LIGHT3_DIRECTION" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_BOOLEAN, "light3_enabled", "LIGHT3_ENABLED" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "light3_energy", "LIGHT3_ENERGY" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "position", "POSITION" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_4D, "quarter_res_color", "QUARTER_RES_COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SAMPLER, "radiance", "RADIANCE" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_2D, "sky_coords", "SKY_COORDS" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },

	// Fog, Fog
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "object_position", "OBJECT_POSITION" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_SCALAR, "sdf", "SDF" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "size", "SIZE" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "uvw", "UVW" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "world_position", "WORLD_POSITION" },

	// Blit, Blit
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "modulate", "MODULATE" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_SAMPLER, "source_texture0", "source_texture0" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_SAMPLER, "source_texture1", "source_texture1" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_SAMPLER, "source_texture2", "source_texture2" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_SAMPLER, "source_texture3", "source_texture3" },

	{ Shader::MODE_MAX, VisualShader::TYPE_MAX, VisualShaderNode::PORT_TYPE_TRANSFORM, nullptr, nullptr },
};

const VisualShaderNodeInput::Port VisualShaderNodeInput::preview_ports[] = {
	// Spatial, Vertex

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "binormal", "vec3(1.0, 0.0, 0.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "vec4(1.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "vec3(0.0, 0.0, 1.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "tangent", "vec3(0.0, 1.0, 0.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "vec2(1.0)" },

	// Spatial, Fragment

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "binormal", "vec3(1.0, 0.0, 0.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "vec4(1.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "vec3(0.0, 0.0, 1.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "region_rect", "REGION_RECT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "SCREEN_UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "tangent", "vec3(0.0, 1.0, 0.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "vec2(1.0)" },

	// Spatial, Light

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "vec3(0.0, 0.0, 1.0)" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv2", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "viewport_size", "vec2(1.0)" },

	// Canvas Item, Vertex

	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "vec4(1.0)" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "vertex", "VERTEX" },

	// Canvas Item, Fragment

	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "vec4(1.0)" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "region_rect", "REGION_RECT" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },

	// Canvas Item, Light

	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "color", "vec4(1.0)" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "fragcoord", "FRAGCOORD" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "normal", "vec3(0.0, 0.0, 1.0)" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },

	// Particles

	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_COLLIDE, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_START_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },
	{ Shader::MODE_PARTICLES, VisualShader::TYPE_PROCESS_CUSTOM, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },

	// Sky

	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_2D, "screen_uv", "UV" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },

	// Fog

	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_SCALAR, "time", "TIME" },

	// Blit
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "modulate", "MODULATE" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "uv", "UV" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_SAMPLER, "source_texture", "source_texture" },

	{ Shader::MODE_MAX, VisualShader::TYPE_MAX, VisualShaderNode::PORT_TYPE_TRANSFORM, nullptr, nullptr },
};

int VisualShaderNodeInput::get_input_port_count() const {
	return 0;
}

VisualShaderNodeInput::PortType VisualShaderNodeInput::get_input_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeInput::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeInput::get_output_port_count() const {
	return 1;
}

VisualShaderNodeInput::PortType VisualShaderNodeInput::get_output_port_type(int in_port_arg) const {
	return in_port_arg == 0 ? get_input_type_by_name(input_name) : PORT_TYPE_SCALAR;
}

String VisualShaderNodeInput::get_output_port_name(int in_port_arg) const {
	return "";
}

String VisualShaderNodeInput::get_caption() const {
	return "Input";
}

bool VisualShaderNodeInput::is_output_port_expandable(int in_port_arg) const {
	if (in_port_arg == 0) {
		switch (get_input_type_by_name(input_name)) {
			case PORT_TYPE_VECTOR_2D:
				return true;
			case PORT_TYPE_VECTOR_3D:
				return true;
			case PORT_TYPE_VECTOR_4D:
				return true;
			default:
				return false;
		}
	}
	return false;
}

bool VisualShaderNodeInput::_is_global_built_in(Shader::Mode in_mode, const char *in_glsl_string) {
	RETURN_VALUE_IF_BAD_INDEX(in_mode, Shader::MODE_MAX, false);
	const HashMap<StringName, ShaderLanguage::FunctionInfo> &functions = ShaderTypes::get_singleton()->get_functions(RenderingSystemEnums::ShaderMode(in_mode));
	HashMap<StringName, ShaderLanguage::FunctionInfo>::ConstIterator it = functions.find("global");
	return it != functions.end() && it->value.built_ins.has(in_glsl_string);
}

LocalVector<int> VisualShaderNodeInput::_get_filtered_port_indices() const {
	LocalVector<int> filtered_indices;
	int idx = 0;

	// In groups show only global built-ins.
	if (shader_mode != Shader::MODE_MAX && shader_type == VisualShader::TYPE_MAX) {
		HashSet<String> seen_names; // ports[] can contain duplicate entries for the same builtin, e.g. TIME (fragment and vertex).
		while (ports[idx].mode != Shader::MODE_MAX) {
			if (ports[idx].mode == shader_mode && _is_global_built_in(shader_mode, ports[idx].string)) {
				const String port_name = ports[idx].name;
				if (!seen_names.has(port_name)) {
					seen_names.insert(port_name);
					filtered_indices.push_back(idx);
				}
			}
			idx++;
		}
		return filtered_indices;
	}

	while (ports[idx].mode != Shader::MODE_MAX) {
		if (ports[idx].mode == shader_mode && ports[idx].shader_type == shader_type) {
			filtered_indices.push_back(idx);
		}
		idx++;
	}
	return filtered_indices;
}

int VisualShaderNodeInput::_find_port_by_name(const String &in_name_arg, const Port *in_port_array) const {
	int idx = 0;

	while (in_port_array[idx].mode != Shader::MODE_MAX) {
		if (in_port_array[idx].mode == shader_mode && in_port_array[idx].shader_type == shader_type && in_port_array[idx].name == in_name_arg) {
			return idx;
		}
		idx++;
	}

	// Fallback for global builtins.
	if (shader_mode != Shader::MODE_MAX && shader_type == VisualShader::TYPE_MAX) {
		idx = 0;
		while (in_port_array[idx].mode != Shader::MODE_MAX) {
			if (in_port_array[idx].mode == shader_mode && in_port_array[idx].name == in_name_arg) {
				return idx;
			}
			idx++;
		}
	}

	return -1;
}

String VisualShaderNodeInput::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	if (get_output_port_type(0) == PORT_TYPE_SAMPLER) {
		return "";
	}

	if (in_for_preview) {
		String code;

		const int found = _find_port_by_name(input_name, preview_ports);
		if (found != -1) {
			code = "	" + in_output_vars[0] + " = " + preview_ports[found].string + ";\n";
		}

		if (code.is_empty()) {
			switch (get_output_port_type(0)) {
				case PORT_TYPE_SCALAR: {
					code = "	" + in_output_vars[0] + " = 0.0;\n";
				} break;
				case PORT_TYPE_SCALAR_INT: {
					code = "	" + in_output_vars[0] + " = 0;\n";
				} break;
				case PORT_TYPE_SCALAR_UINT: {
					code = "	" + in_output_vars[0] + " = 0u;\n";
				} break;
				case PORT_TYPE_VECTOR_2D: {
					code = "	" + in_output_vars[0] + " = vec2(0.0);\n";
				} break;
				case PORT_TYPE_VECTOR_3D: {
					code = "	" + in_output_vars[0] + " = vec3(0.0);\n";
				} break;
				case PORT_TYPE_VECTOR_4D: {
					code = "	" + in_output_vars[0] + " = vec4(0.0);\n";
				} break;
				case PORT_TYPE_BOOLEAN: {
					code = "	" + in_output_vars[0] + " = false;\n";
				} break;
				case PORT_TYPE_TRANSFORM: {
					code = "	" + in_output_vars[0] + " = mat4(1.0);\n";
				} break;
				default:
					break;
			}
		}

		return code;

	} else {
		String code;

		const int found = _find_port_by_name(input_name, ports);
		if (found != -1) {
			code = "	" + in_output_vars[0] + " = " + ports[found].string + ";\n";
		}

		if (code.is_empty()) {
			code = "	" + in_output_vars[0] + " = 0.0;\n"; //default (none found) is scalar
		}

		return code;
	}
}

void VisualShaderNodeInput::set_input_name(String in_name_arg) {
	PortType prev_type = get_input_type_by_name(input_name);
	input_name = in_name_arg;
	emit_changed();
	if (get_input_type_by_name(input_name) != prev_type) {
		emit_signal(CACHED_NAME("input_type_changed"));
	}
}

String VisualShaderNodeInput::get_input_name() const {
	return input_name;
}

String VisualShaderNodeInput::get_input_real_name() const {
	const int idx = _find_port_by_name(input_name, ports);
	if (idx != -1) {
		return String(ports[idx].string);
	}
	return "";
}

VisualShaderNodeInput::PortType VisualShaderNodeInput::get_input_type_by_name(String in_name_arg) const {
	const int idx = _find_port_by_name(in_name_arg, ports);
	if (idx != -1) {
		return ports[idx].type;
	}
	return PORT_TYPE_SCALAR;
}

int VisualShaderNodeInput::get_input_index_count() const {
	return _get_filtered_port_indices().size();
}

VisualShaderNodeInput::PortType VisualShaderNodeInput::get_input_index_type(int in_index) const {
	const LocalVector<int> indices = _get_filtered_port_indices();
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)indices.size(), PORT_TYPE_SCALAR);
	return ports[indices[in_index]].type;
}

String VisualShaderNodeInput::get_input_index_name(int in_index) const {
	const LocalVector<int> indices = _get_filtered_port_indices();
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)indices.size(), "");
	return ports[indices[in_index]].name;
}

void VisualShaderNodeInput::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "input_name") {
		String port_list;

		const LocalVector<int> indices = _get_filtered_port_indices();
		for (const int i : indices) {
			if (!port_list.is_empty()) {
				port_list += ",";
			}
			port_list += ports[i].name;
		}

		if (port_list.is_empty()) {
			port_list = RTR("None");
		}
		in_property.hint_string = port_list;
	}
}

Vector<StringName> VisualShaderNodeInput::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("input_name");
	return props;
}

void VisualShaderNodeInput::set_shader_type(VisualShader::Type in_shader_type) {
	shader_type = in_shader_type;
}

void VisualShaderNodeInput::set_shader_mode(Shader::Mode in_shader_mode) {
	shader_mode = in_shader_mode;
}

void VisualShaderNodeInput::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_input_name", "name"), &VisualShaderNodeInput::set_input_name);
	ClassRegistry::bind_method(D_METHOD("get_input_name"), &VisualShaderNodeInput::get_input_name);
	ClassRegistry::bind_method(D_METHOD("get_input_real_name"), &VisualShaderNodeInput::get_input_real_name);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "input_name", PROPERTY_HINT_ENUM, ""), "set_input_name", "get_input_name");
	ADD_SIGNAL(MethodInfo("input_type_changed"));
}

////////////// ParameterRef

RBMap<RID, List<VisualShaderNodeParameterRef::Parameter>> VisualShaderNodeParameterRef::parameters;

void VisualShaderNodeParameterRef::add_parameter(RID in_shader_rid, const String &in_name_arg, ParameterType in_type_arg) {
	parameters[in_shader_rid].push_back({ in_name_arg, in_type_arg });
}

void VisualShaderNodeParameterRef::clear_parameters(RID in_shader_rid) {
	parameters[in_shader_rid].clear();
}

bool VisualShaderNodeParameterRef::has_parameter(RID in_shader_rid, const String &in_name_arg) {
	for (const VisualShaderNodeParameterRef::Parameter &E : parameters[in_shader_rid]) {
		if (E.name == in_name_arg) {
			return true;
		}
	}
	return false;
}

String VisualShaderNodeParameterRef::get_caption() const {
	return "ParameterRef";
}

int VisualShaderNodeParameterRef::get_input_port_count() const {
	return 0;
}

VisualShaderNodeParameterRef::PortType VisualShaderNodeParameterRef::get_input_port_type(int in_port_arg) const {
	return PortType::PORT_TYPE_SCALAR;
}

String VisualShaderNodeParameterRef::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeParameterRef::get_output_port_count() const {
	switch (param_type) {
		case PARAMETER_TYPE_FLOAT:
			return 1;
		case PARAMETER_TYPE_INT:
			return 1;
		case PARAMETER_TYPE_UINT:
			return 1;
		case PARAMETER_TYPE_BOOLEAN:
			return 1;
		case PARAMETER_TYPE_VECTOR2:
			return 1;
		case PARAMETER_TYPE_VECTOR3:
			return 1;
		case PARAMETER_TYPE_VECTOR4:
			return 1;
		case PARAMETER_TYPE_TRANSFORM:
			return 1;
		case PARAMETER_TYPE_COLOR:
			return 2;
		case UNIFORM_TYPE_SAMPLER:
			return 1;
		default:
			break;
	}
	return 1;
}

VisualShaderNodeParameterRef::PortType VisualShaderNodeParameterRef::get_output_port_type(int in_port_arg) const {
	switch (param_type) {
		case PARAMETER_TYPE_FLOAT:
			return PortType::PORT_TYPE_SCALAR;
		case PARAMETER_TYPE_INT:
			return PortType::PORT_TYPE_SCALAR_INT;
		case PARAMETER_TYPE_UINT:
			return PortType::PORT_TYPE_SCALAR_UINT;
		case PARAMETER_TYPE_BOOLEAN:
			return PortType::PORT_TYPE_BOOLEAN;
		case PARAMETER_TYPE_VECTOR2:
			return PortType::PORT_TYPE_VECTOR_2D;
		case PARAMETER_TYPE_VECTOR3:
			return PortType::PORT_TYPE_VECTOR_3D;
		case PARAMETER_TYPE_VECTOR4:
			return PortType::PORT_TYPE_VECTOR_4D;
		case PARAMETER_TYPE_TRANSFORM:
			return PortType::PORT_TYPE_TRANSFORM;
		case PARAMETER_TYPE_COLOR:
			if (in_port_arg == 0) {
				return PortType::PORT_TYPE_VECTOR_3D;
			} else if (in_port_arg == 1) {
				return PORT_TYPE_SCALAR;
			}
			break;
		case UNIFORM_TYPE_SAMPLER:
			return PortType::PORT_TYPE_SAMPLER;
		default:
			break;
	}
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeParameterRef::get_output_port_name(int in_port_arg) const {
	switch (param_type) {
		case PARAMETER_TYPE_FLOAT:
			return "";
		case PARAMETER_TYPE_INT:
			return "";
		case PARAMETER_TYPE_UINT:
			return "";
		case PARAMETER_TYPE_BOOLEAN:
			return "";
		case PARAMETER_TYPE_VECTOR2:
			return "";
		case PARAMETER_TYPE_VECTOR3:
			return "";
		case PARAMETER_TYPE_VECTOR4:
			return "";
		case PARAMETER_TYPE_TRANSFORM:
			return "";
		case PARAMETER_TYPE_COLOR:
			if (in_port_arg == 0) {
				return "rgb";
			} else if (in_port_arg == 1) {
				return "alpha";
			}
			break;
		case UNIFORM_TYPE_SAMPLER:
			return "";
			break;
		default:
			break;
	}
	return "";
}

bool VisualShaderNodeParameterRef::is_shader_valid() const {
	return shader_rid.is_valid();
}

void VisualShaderNodeParameterRef::set_shader_rid(const RID &in_shader_rid) {
	shader_rid = in_shader_rid;
}

void VisualShaderNodeParameterRef::set_parameter_name(const String &in_name_arg) {
	parameter_name = in_name_arg;
	if (shader_rid.is_valid()) {
		update_parameter_type();
	}
	emit_changed();
}

void VisualShaderNodeParameterRef::update_parameter_type() {
	if (parameter_name != "[None]") {
		param_type = get_parameter_type_by_name(parameter_name);
	} else {
		param_type = PARAMETER_TYPE_FLOAT;
	}
}

String VisualShaderNodeParameterRef::get_parameter_name() const {
	return parameter_name;
}

int VisualShaderNodeParameterRef::get_parameters_count() const {
	RETURN_VALUE_IF(!shader_rid.is_valid(), 0);

	return parameters[shader_rid].size();
}

String VisualShaderNodeParameterRef::get_parameter_name_by_index(int in_idx_arg) const {
	RETURN_VALUE_IF(!shader_rid.is_valid(), String());

	if (in_idx_arg >= 0 && in_idx_arg < parameters[shader_rid].size()) {
		return parameters[shader_rid].get(in_idx_arg).name;
	}
	return "";
}

VisualShaderNodeParameterRef::ParameterType VisualShaderNodeParameterRef::get_parameter_type_by_name(const String &in_name_arg) const {
	RETURN_VALUE_IF(!shader_rid.is_valid(), PARAMETER_TYPE_FLOAT);

	for (const VisualShaderNodeParameterRef::Parameter &parameter : parameters[shader_rid]) {
		if (parameter.name == in_name_arg) {
			return parameter.type;
		}
	}
	return PARAMETER_TYPE_FLOAT;
}

VisualShaderNodeParameterRef::ParameterType VisualShaderNodeParameterRef::get_parameter_type_by_index(int in_idx_arg) const {
	RETURN_VALUE_IF(!shader_rid.is_valid(), PARAMETER_TYPE_FLOAT);

	if (in_idx_arg >= 0 && in_idx_arg < parameters[shader_rid].size()) {
		return parameters[shader_rid].get(in_idx_arg).type;
	}
	return PARAMETER_TYPE_FLOAT;
}

VisualShaderNodeParameterRef::PortType VisualShaderNodeParameterRef::get_port_type_by_index(int in_idx_arg) const {
	RETURN_VALUE_IF(!shader_rid.is_valid(), PORT_TYPE_SCALAR);

	if (in_idx_arg >= 0 && in_idx_arg < parameters[shader_rid].size()) {
		switch (parameters[shader_rid].get(in_idx_arg).type) {
			case PARAMETER_TYPE_FLOAT:
				return PORT_TYPE_SCALAR;
			case PARAMETER_TYPE_INT:
				return PORT_TYPE_SCALAR_INT;
			case PARAMETER_TYPE_UINT:
				return PORT_TYPE_SCALAR_UINT;
			case UNIFORM_TYPE_SAMPLER:
				return PORT_TYPE_SAMPLER;
			case PARAMETER_TYPE_VECTOR2:
				return PORT_TYPE_VECTOR_2D;
			case PARAMETER_TYPE_VECTOR3:
				return PORT_TYPE_VECTOR_3D;
			case PARAMETER_TYPE_VECTOR4:
				return PORT_TYPE_VECTOR_4D;
			case PARAMETER_TYPE_TRANSFORM:
				return PORT_TYPE_TRANSFORM;
			case PARAMETER_TYPE_COLOR:
				return PORT_TYPE_VECTOR_3D;
			default:
				break;
		}
	}
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeParameterRef::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	switch (param_type) {
		case PARAMETER_TYPE_FLOAT:
			if (parameter_name == "[None]") {
				return "	" + in_output_vars[0] + " = 0.0;\n";
			}
			break;
		case PARAMETER_TYPE_COLOR: {
			String code = "	" + in_output_vars[0] + " = " + get_parameter_name() + ".rgb;\n";
			code += "	" + in_output_vars[1] + " = " + get_parameter_name() + ".a;\n";
			return code;
		} break;
		case UNIFORM_TYPE_SAMPLER:
			return String();
		default:
			break;
	}

	return "	" + in_output_vars[0] + " = " + get_parameter_name() + ";\n";
}

void VisualShaderNodeParameterRef::_set_parameter_type(int in_type_arg) {
	param_type = (ParameterType)in_type_arg;
}

int VisualShaderNodeParameterRef::_get_parameter_type() const {
	return (int)param_type;
}

void VisualShaderNodeParameterRef::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_parameter_name", "name"), &VisualShaderNodeParameterRef::set_parameter_name);
	ClassRegistry::bind_method(D_METHOD("get_parameter_name"), &VisualShaderNodeParameterRef::get_parameter_name);

	ClassRegistry::bind_method(D_METHOD("_set_parameter_type", "type"), &VisualShaderNodeParameterRef::_set_parameter_type);
	ClassRegistry::bind_method(D_METHOD("_get_parameter_type"), &VisualShaderNodeParameterRef::_get_parameter_type);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "parameter_name", PROPERTY_HINT_ENUM, ""), "set_parameter_name", "get_parameter_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "param_type", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_parameter_type", "_get_parameter_type");
}

Vector<StringName> VisualShaderNodeParameterRef::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("parameter_name");
	props.push_back("param_type");
	return props;
}

////////////////////////////////////////////

const VisualShaderNodeOutput::Port VisualShaderNodeOutput::ports[] = {
	////////////////////////////////////////////////////////////////////////
	// Spatial.
	////////////////////////////////////////////////////////////////////////
	// Spatial, Vertex.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Vertex", "VERTEX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Normal", "NORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Tangent", "TANGENT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Binormal", "BINORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "UV", "UV" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "UV2", "UV2" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Color", "COLOR.rgb" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "COLOR.a" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "Roughness", "ROUGHNESS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "Point Size", "POINT_SIZE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "Model View Matrix", "MODELVIEW_MATRIX" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_TRANSFORM, "Projection Matrix", "PROJECTION_MATRIX" },
	////////////////////////////////////////////////////////////////////////
	// Spatial, Fragment.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Albedo", "ALBEDO" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "ALPHA" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Metallic", "METALLIC" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Roughness", "ROUGHNESS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Specular", "SPECULAR" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Emission", "EMISSION" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "AO", "AO" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "AO Light Affect", "AO_LIGHT_AFFECT" },

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Normal", "NORMAL" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Normal Map", "NORMAL_MAP" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Normal Map Depth", "NORMAL_MAP_DEPTH" },

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Rim", "RIM" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Rim Tint", "RIM_TINT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Clearcoat", "CLEARCOAT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Clearcoat Roughness", "CLEARCOAT_ROUGHNESS" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Anisotropy", "ANISOTROPY" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "Anisotropy Flow", "ANISOTROPY_FLOW" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Subsurf Scatter", "SSS_STRENGTH" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Backlight", "BACKLIGHT" },

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha Scissor Threshold", "ALPHA_SCISSOR_THRESHOLD" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha Hash Scale", "ALPHA_HASH_SCALE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha AA Edge", "ALPHA_ANTIALIASING_EDGE" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "Alpha UV", "ALPHA_TEXTURE_COORDINATE" },

	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Depth", "DEPTH" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Bent Normal Map", "BENT_NORMAL_MAP" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Light Vertex", "LIGHT_VERTEX" },

	////////////////////////////////////////////////////////////////////////
	// Spatial, Light.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Diffuse", "DIFFUSE_LIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Specular", "SPECULAR_LIGHT" },
	{ Shader::MODE_SPATIAL, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "ALPHA" },

	////////////////////////////////////////////////////////////////////////
	// Canvas Item.
	////////////////////////////////////////////////////////////////////////
	// Canvas Item, Vertex.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "Vertex", "VERTEX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_2D, "UV", "UV" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Color", "COLOR.rgb" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "COLOR.a" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShaderNode::PORT_TYPE_SCALAR, "Point Size", "POINT_SIZE" },
	////////////////////////////////////////////////////////////////////////
	// Canvas Item, Fragment.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Color", "COLOR.rgb" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "COLOR.a" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Normal", "NORMAL" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Normal Map", "NORMAL_MAP" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_SCALAR, "Normal Map Depth", "NORMAL_MAP_DEPTH" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Light Vertex", "LIGHT_VERTEX" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_FRAGMENT, VisualShaderNode::PORT_TYPE_VECTOR_2D, "Shadow Vertex", "SHADOW_VERTEX" },
	////////////////////////////////////////////////////////////////////////
	// Canvas Item, Light.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Light", "LIGHT.rgb" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_SCALAR, "Light Alpha", "LIGHT.a" },
	{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_LIGHT, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Shadow Modulate", "SHADOW_MODULATE.rgb" },

	////////////////////////////////////////////////////////////////////////
	// Sky, Sky.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Color", "COLOR" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "Alpha", "ALPHA" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Fog", "FOG.rgb" },
	{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShaderNode::PORT_TYPE_SCALAR, "Fog Alpha", "FOG.a" },

	////////////////////////////////////////////////////////////////////////
	// Fog, Fog.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_SCALAR, "Density", "DENSITY" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Albedo", "ALBEDO" },
	{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShaderNode::PORT_TYPE_VECTOR_3D, "Emission", "EMISSION" },

	////////////////////////////////////////////////////////////////////////
	// Blit, Blit.
	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "Color0", "COLOR0" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "Color1", "COLOR1" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "Color2", "COLOR2" },
	{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShaderNode::PORT_TYPE_VECTOR_4D, "Color3", "COLOR3" },

	////////////////////////////////////////////////////////////////////////
	{ Shader::MODE_MAX, VisualShader::TYPE_MAX, VisualShaderNode::PORT_TYPE_TRANSFORM, nullptr, nullptr },
};

int VisualShaderNodeOutput::get_input_port_count() const {
	int idx = 0;
	int count = 0;

	while (ports[idx].mode != Shader::MODE_MAX) {
		if (ports[idx].mode == shader_mode && ports[idx].shader_type == shader_type) {
			count++;
		}
		idx++;
	}

	return count;
}

VisualShaderNodeOutput::PortType VisualShaderNodeOutput::get_input_port_type(int in_port_arg) const {
	int idx = 0;
	int count = 0;

	while (ports[idx].mode != Shader::MODE_MAX) {
		if (ports[idx].mode == shader_mode && ports[idx].shader_type == shader_type) {
			if (count == in_port_arg) {
				return ports[idx].type;
			}
			count++;
		}
		idx++;
	}

	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeOutput::get_input_port_name(int in_port_arg) const {
	int idx = 0;
	int count = 0;

	while (ports[idx].mode != Shader::MODE_MAX) {
		if (ports[idx].mode == shader_mode && ports[idx].shader_type == shader_type) {
			if (count == in_port_arg) {
				return String(ports[idx].name);
			}
			count++;
		}
		idx++;
	}

	return String();
}

Variant VisualShaderNodeOutput::get_input_port_default_value(int in_port_arg) const {
	return Variant();
}

int VisualShaderNodeOutput::get_output_port_count() const {
	return 0;
}

VisualShaderNodeOutput::PortType VisualShaderNodeOutput::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeOutput::get_output_port_name(int in_port_arg) const {
	return String();
}

bool VisualShaderNodeOutput::is_port_separator(int in_index) const {
	if (shader_mode == Shader::MODE_SPATIAL && shader_type == VisualShader::TYPE_VERTEX) {
		String port_name = get_input_port_name(in_index);
		return bool(port_name == "Model View Matrix");
	}
	if (shader_mode == Shader::MODE_SPATIAL && shader_type == VisualShader::TYPE_FRAGMENT) {
		String port_name = get_input_port_name(in_index);
		return bool(port_name == "AO" || port_name == "Normal" || port_name == "Rim" || port_name == "Clearcoat" || port_name == "Anisotropy" || port_name == "Subsurf Scatter" || port_name == "Alpha Scissor Threshold" || port_name == "Depth");
	}
	return false;
}

String VisualShaderNodeOutput::get_caption() const {
	return "Output";
}

String VisualShaderNodeOutput::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	int idx = 0;
	int count = 0;

	String shader_code;
	while (ports[idx].mode != Shader::MODE_MAX) {
		if (ports[idx].mode == shader_mode && ports[idx].shader_type == shader_type) {
			if (!in_input_vars[count].is_empty()) {
				String s = ports[idx].string;
				if (s.contains_char(':')) {
					shader_code += "	" + s.get_slicec(':', 0) + " = " + in_input_vars[count] + "." + s.get_slicec(':', 1) + ";\n";
				} else {
					shader_code += "	" + s + " = " + in_input_vars[count] + ";\n";
				}
			}
			count++;
		}
		idx++;
	}

	return shader_code;
}

VisualShaderNodeOutput::VisualShaderNodeOutput() {
	// The output node is created by the shader itself and must always be present.
	set_deletable(false);
}

///////////////////////////

void VisualShaderNodeParameter::set_parameter_name(const String &in_name_arg) {
	parameter_name = in_name_arg;
	emit_signal(CACHED_NAME("name_changed"));
	emit_changed();
}

String VisualShaderNodeParameter::get_parameter_name() const {
	return parameter_name;
}

void VisualShaderNodeParameter::set_qualifier(VisualShaderNodeParameter::Qualifier in_qual) {
	RETURN_IF_BAD_INDEX(int(in_qual), int(QUAL_MAX));
	if (qualifier == in_qual) {
		return;
	}

	qualifier = in_qual;
	emit_changed();
}

VisualShaderNodeParameter::Qualifier VisualShaderNodeParameter::get_qualifier() const {
	return qualifier;
}

void VisualShaderNodeParameter::set_instance_index(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, 16);
	instance_index = in_index;
	emit_changed();
}

int VisualShaderNodeParameter::get_instance_index() const {
	return instance_index;
}

void VisualShaderNodeParameter::set_global_code_generated(bool in_enabled) {
	global_code_generated = in_enabled;
}

bool VisualShaderNodeParameter::is_global_code_generated() const {
	return global_code_generated;
}

void VisualShaderNodeParameter::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_parameter_name", "name"), &VisualShaderNodeParameter::set_parameter_name);
	ClassRegistry::bind_method(D_METHOD("get_parameter_name"), &VisualShaderNodeParameter::get_parameter_name);

	ClassRegistry::bind_method(D_METHOD("set_qualifier", "qualifier"), &VisualShaderNodeParameter::set_qualifier);
	ClassRegistry::bind_method(D_METHOD("get_qualifier"), &VisualShaderNodeParameter::get_qualifier);

	ClassRegistry::bind_method(D_METHOD("set_instance_index", "instance_index"), &VisualShaderNodeParameter::set_instance_index);
	ClassRegistry::bind_method(D_METHOD("get_instance_index"), &VisualShaderNodeParameter::get_instance_index);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "parameter_name"), "set_parameter_name", "get_parameter_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "qualifier", PROPERTY_HINT_ENUM, "None,Global,Instance,Instance + Index"), "set_qualifier", "get_qualifier");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "instance_index", PROPERTY_HINT_RANGE, "0,15,1"), "set_instance_index", "get_instance_index");

	BIND_ENUM_VALUE(QUAL_NONE);
	BIND_ENUM_VALUE(QUAL_GLOBAL);
	BIND_ENUM_VALUE(QUAL_INSTANCE);
	BIND_ENUM_VALUE(QUAL_INSTANCE_INDEX);
	BIND_ENUM_VALUE(QUAL_MAX);
}

String VisualShaderNodeParameter::_get_qual_str() const {
	if (is_qualifier_supported(qualifier)) {
		switch (qualifier) {
			case QUAL_NONE:
				break;
			case QUAL_GLOBAL:
				return "global ";
			case QUAL_INSTANCE_INDEX:
			case QUAL_INSTANCE:
				return "instance ";
			default:
				break;
		}
	}
	return String();
}

String VisualShaderNodeParameter::get_warning(Shader::Mode in_mode, VisualShader::Type in_type_arg) const {
	List<String> keyword_list;
	ShaderLanguage::get_keyword_list(&keyword_list);
	if (keyword_list.find(parameter_name)) {
		return RTR("Shader keywords cannot be used as parameter names.\nChoose another name.");
	}
	if (!is_qualifier_supported(qualifier)) {
		String qualifier_str;
		switch (qualifier) {
			case QUAL_NONE:
				break;
			case QUAL_GLOBAL:
				qualifier_str = "global";
				break;
			case QUAL_INSTANCE_INDEX:
			case QUAL_INSTANCE:
				qualifier_str = "instance";
				break;
			default:
				break;
		}
		return vformat(RTR("This parameter type does not support the '%s' qualifier."), qualifier_str);
	} else if (qualifier == Qualifier::QUAL_GLOBAL) {
		RenderingSystemEnums::GlobalShaderParameterType gvt = RS::get_singleton()->global_shader_parameter_get_type(parameter_name);
		if (gvt == RenderingSystemEnums::GLOBAL_VAR_TYPE_MAX) {
			return vformat(RTR("Global parameter '%s' does not exist.\nCreate it in the Project Settings."), parameter_name);
		}
		bool incompatible_type = false;
		switch (gvt) {
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_FLOAT: {
				if (!Object::cast_to<VisualShaderNodeFloatParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_INT: {
				if (!Object::cast_to<VisualShaderNodeIntParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_BOOL: {
				if (!Object::cast_to<VisualShaderNodeBooleanParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_COLOR: {
				if (!Object::cast_to<VisualShaderNodeColorParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC3: {
				if (!Object::cast_to<VisualShaderNodeVec3Parameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4: {
				if (!Object::cast_to<VisualShaderNodeVec4Parameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_TRANSFORM: {
				if (!Object::cast_to<VisualShaderNodeTransformParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2D: {
				if (!Object::cast_to<VisualShaderNodeTextureParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER3D: {
				if (!Object::cast_to<VisualShaderNodeTexture3DParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLER2DARRAY: {
				if (!Object::cast_to<VisualShaderNodeTexture2DArrayParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			case RenderingSystemEnums::GLOBAL_VAR_TYPE_SAMPLERCUBE: {
				if (!Object::cast_to<VisualShaderNodeCubemapParameter>(this)) {
					incompatible_type = true;
				}
			} break;
			default:
				break;
		}
		if (incompatible_type) {
			return vformat(RTR("Global parameter '%s' has an incompatible type for this kind of node.\nChange it in the Project Settings."), parameter_name);
		}
	}

	return String();
}

Vector<StringName> VisualShaderNodeParameter::get_editable_properties() const {
	Vector<StringName> props;
	props.push_back("qualifier");
	if (qualifier == QUAL_INSTANCE_INDEX) {
		props.push_back("instance_index");
	}
	return props;
}

////////////// ResizeableBase

void VisualShaderNodeResizableBase::set_size(const Size2 &in_size_arg) {
	size = in_size_arg;
}

Size2 VisualShaderNodeResizableBase::get_size() const {
	return size;
}

void VisualShaderNodeResizableBase::set_allow_v_resize(bool in_enabled) {
	allow_v_resize = in_enabled;
}

bool VisualShaderNodeResizableBase::is_allow_v_resize() const {
	return allow_v_resize;
}

void VisualShaderNodeResizableBase::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &VisualShaderNodeResizableBase::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &VisualShaderNodeResizableBase::get_size);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "size"), "set_size", "get_size");
}

VisualShaderNodeResizableBase::VisualShaderNodeResizableBase() {
	set_allow_v_resize(true);
}

////////////// Frame

String VisualShaderNodeFrame::get_caption() const {
	return title;
}

int VisualShaderNodeFrame::get_input_port_count() const {
	return 0;
}

VisualShaderNodeFrame::PortType VisualShaderNodeFrame::get_input_port_type(int in_port_arg) const {
	return PortType::PORT_TYPE_SCALAR;
}

String VisualShaderNodeFrame::get_input_port_name(int in_port_arg) const {
	return String();
}

int VisualShaderNodeFrame::get_output_port_count() const {
	return 0;
}

VisualShaderNodeFrame::PortType VisualShaderNodeFrame::get_output_port_type(int in_port_arg) const {
	return PortType::PORT_TYPE_SCALAR;
}

String VisualShaderNodeFrame::get_output_port_name(int in_port_arg) const {
	return String();
}

void VisualShaderNodeFrame::set_title(const String &in_title) {
	title = in_title;
}

String VisualShaderNodeFrame::get_title() const {
	return title;
}

void VisualShaderNodeFrame::set_tint_color_enabled(bool in_enabled) {
	tint_color_enabled = in_enabled;
}

bool VisualShaderNodeFrame::is_tint_color_enabled() const {
	return tint_color_enabled;
}

void VisualShaderNodeFrame::set_tint_color(const Color &in_color) {
	tint_color = in_color;
}

Color VisualShaderNodeFrame::get_tint_color() const {
	return tint_color;
}

void VisualShaderNodeFrame::set_autoshrink_enabled(bool in_enable) {
	autoshrink = in_enable;
}

bool VisualShaderNodeFrame::is_autoshrink_enabled() const {
	return autoshrink;
}

String VisualShaderNodeFrame::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return String();
}

void VisualShaderNodeFrame::add_attached_node(int in_node_arg) {
	attached_nodes.insert(in_node_arg);
}

void VisualShaderNodeFrame::remove_attached_node(int in_node_arg) {
	attached_nodes.erase(in_node_arg);
}

void VisualShaderNodeFrame::set_attached_nodes(const PackedInt32Array &in_attached_nodes) {
	attached_nodes.clear();
	for (const int &node_id : in_attached_nodes) {
		attached_nodes.insert(node_id);
	}
}

PackedInt32Array VisualShaderNodeFrame::get_attached_nodes() const {
	PackedInt32Array attached_nodes_arr;
	for (const int &node_id : attached_nodes) {
		attached_nodes_arr.push_back(node_id);
	}
	return attached_nodes_arr;
}

void VisualShaderNodeFrame::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_title", "title"), &VisualShaderNodeFrame::set_title);
	ClassRegistry::bind_method(D_METHOD("get_title"), &VisualShaderNodeFrame::get_title);

	ClassRegistry::bind_method(D_METHOD("set_tint_color_enabled", "enable"), &VisualShaderNodeFrame::set_tint_color_enabled);
	ClassRegistry::bind_method(D_METHOD("is_tint_color_enabled"), &VisualShaderNodeFrame::is_tint_color_enabled);

	ClassRegistry::bind_method(D_METHOD("set_tint_color", "color"), &VisualShaderNodeFrame::set_tint_color);
	ClassRegistry::bind_method(D_METHOD("get_tint_color"), &VisualShaderNodeFrame::get_tint_color);

	ClassRegistry::bind_method(D_METHOD("set_autoshrink_enabled", "enable"), &VisualShaderNodeFrame::set_autoshrink_enabled);
	ClassRegistry::bind_method(D_METHOD("is_autoshrink_enabled"), &VisualShaderNodeFrame::is_autoshrink_enabled);

	ClassRegistry::bind_method(D_METHOD("add_attached_node", "node"), &VisualShaderNodeFrame::add_attached_node);
	ClassRegistry::bind_method(D_METHOD("remove_attached_node", "node"), &VisualShaderNodeFrame::remove_attached_node);
	ClassRegistry::bind_method(D_METHOD("set_attached_nodes", "attached_nodes"), &VisualShaderNodeFrame::set_attached_nodes);
	ClassRegistry::bind_method(D_METHOD("get_attached_nodes"), &VisualShaderNodeFrame::get_attached_nodes);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tint_color_enabled"), "set_tint_color_enabled", "is_tint_color_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "tint_color"), "set_tint_color", "get_tint_color");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autoshrink"), "set_autoshrink_enabled", "is_autoshrink_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "attached_nodes", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_attached_nodes", "get_attached_nodes");
}

////////////// GroupBase

void VisualShaderNodeGroupBase::set_inputs(const String &in_inputs) {
	if (inputs == in_inputs) {
		return;
	}

	clear_input_ports();

	inputs = in_inputs;

	Vector<String> input_strings = inputs.split(";", false);

	int input_port_count = input_strings.size();

	for (int i = 0; i < input_port_count; i++) {
		Vector<String> arr = input_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		int port_idx = arr[0].to_int();
		int port_type = arr[1].to_int();
		String port_name = arr[2];

		Port port;
		port.type = (PortType)port_type;
		port.name = port_name;
		input_ports[port_idx] = port;
	}
}

String VisualShaderNodeGroupBase::get_inputs() const {
	return inputs;
}

void VisualShaderNodeGroupBase::set_outputs(const String &in_outputs) {
	if (outputs == in_outputs) {
		return;
	}

	clear_output_ports();

	outputs = in_outputs;

	Vector<String> output_strings = outputs.split(";", false);

	int output_port_count = output_strings.size();

	for (int i = 0; i < output_port_count; i++) {
		Vector<String> arr = output_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		int port_idx = arr[0].to_int();
		int port_type = arr[1].to_int();
		String port_name = arr[2];

		Port port;
		port.type = (PortType)port_type;
		port.name = port_name;
		output_ports[port_idx] = port;
	}
}

String VisualShaderNodeGroupBase::get_outputs() const {
	return outputs;
}

bool VisualShaderNodeGroupBase::is_valid_port_name(const String &in_name_arg) const {
	if (!in_name_arg.is_valid_ascii_identifier()) {
		return false;
	}
	for (int i = 0; i < get_input_port_count(); i++) {
		if (get_input_port_name(i) == in_name_arg) {
			return false;
		}
	}
	for (int i = 0; i < get_output_port_count(); i++) {
		if (get_output_port_name(i) == in_name_arg) {
			return false;
		}
	}
	return true;
}

void VisualShaderNodeGroupBase::add_input_port(int in_id_arg, int in_type_arg, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, int(PORT_TYPE_MAX));
	RETURN_IF(!is_valid_port_name(in_name_arg));

	String str = itos(in_id_arg) + "," + itos(in_type_arg) + "," + in_name_arg + ";";
	Vector<String> inputs_strings = inputs.split(";", false);
	int index = 0;
	if (in_id_arg < inputs_strings.size()) {
		for (int i = 0; i < inputs_strings.size(); i++) {
			if (i == in_id_arg) {
				inputs = inputs.insert(index, str);
				break;
			}
			index += inputs_strings[i].size();
		}
	} else {
		inputs += str;
	}

	inputs_strings = inputs.split(";", false);
	index = 0;

	for (int i = 0; i < inputs_strings.size(); i++) {
		int count = 0;
		for (int j = 0; j < inputs_strings[i].size(); j++) {
			if (inputs_strings[i][j] == ',') {
				break;
			}
			count++;
		}

		inputs = inputs.left(index) + inputs.substr(index + count);
		inputs = inputs.insert(index, itos(i));
		index += inputs_strings[i].size();
	}

	_apply_port_changes();
	emit_changed();
}

void VisualShaderNodeGroupBase::remove_input_port(int in_id_arg) {
	RETURN_IF(!has_input_port(in_id_arg));

	Vector<String> inputs_strings = inputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < inputs_strings.size(); i++) {
		if (inputs_strings[i].get_slicec(',', 0).to_int() == in_id_arg) {
			count = inputs_strings[i].size();
			break;
		}
		index += inputs_strings[i].size();
	}
	inputs = inputs.left(index) + inputs.substr(index + count);

	inputs_strings = inputs.split(";", false);
	inputs = inputs.substr(0, index);

	for (int i = in_id_arg; i < inputs_strings.size(); i++) {
		inputs += inputs_strings[i].replace_first(inputs_strings[i].get_slicec(',', 0), itos(i)) + ";";
	}

	_apply_port_changes();
	emit_changed();
}

int VisualShaderNodeGroupBase::get_input_port_count() const {
	return input_ports.size();
}

bool VisualShaderNodeGroupBase::has_input_port(int in_id_arg) const {
	return input_ports.has(in_id_arg);
}

void VisualShaderNodeGroupBase::add_output_port(int in_id_arg, int in_type_arg, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, int(PORT_TYPE_MAX));
	RETURN_IF(!is_valid_port_name(in_name_arg));

	String str = itos(in_id_arg) + "," + itos(in_type_arg) + "," + in_name_arg + ";";
	Vector<String> outputs_strings = outputs.split(";", false);
	int index = 0;
	if (in_id_arg < outputs_strings.size()) {
		for (int i = 0; i < outputs_strings.size(); i++) {
			if (i == in_id_arg) {
				outputs = outputs.insert(index, str);
				break;
			}
			index += outputs_strings[i].size();
		}
	} else {
		outputs += str;
	}

	outputs_strings = outputs.split(";", false);
	index = 0;

	for (int i = 0; i < outputs_strings.size(); i++) {
		int count = 0;
		for (int j = 0; j < outputs_strings[i].size(); j++) {
			if (outputs_strings[i][j] == ',') {
				break;
			}
			count++;
		}

		outputs = outputs.left(index) + outputs.substr(index + count);
		outputs = outputs.insert(index, itos(i));
		index += outputs_strings[i].size();
	}

	_apply_port_changes();
	emit_changed();
}

void VisualShaderNodeGroupBase::remove_output_port(int in_id_arg) {
	RETURN_IF(!has_output_port(in_id_arg));

	Vector<String> outputs_strings = outputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < outputs_strings.size(); i++) {
		if (outputs_strings[i].get_slicec(',', 0).to_int() == in_id_arg) {
			count = outputs_strings[i].size();
			break;
		}
		index += outputs_strings[i].size();
	}
	outputs = outputs.left(index) + outputs.substr(index + count);

	outputs_strings = outputs.split(";", false);
	outputs = outputs.substr(0, index);

	for (int i = in_id_arg; i < outputs_strings.size(); i++) {
		outputs += outputs_strings[i].replace_first(outputs_strings[i].get_slicec(',', 0), itos(i)) + ";";
	}

	_apply_port_changes();
	emit_changed();
}

int VisualShaderNodeGroupBase::get_output_port_count() const {
	return output_ports.size();
}

bool VisualShaderNodeGroupBase::has_output_port(int in_id_arg) const {
	return output_ports.has(in_id_arg);
}

void VisualShaderNodeGroupBase::clear_input_ports() {
	input_ports.clear();
}

void VisualShaderNodeGroupBase::clear_output_ports() {
	output_ports.clear();
}

void VisualShaderNodeGroupBase::set_input_port_type(int in_id_arg, int in_type_arg) {
	RETURN_IF(!has_input_port(in_id_arg));
	RETURN_IF_BAD_INDEX(in_type_arg, int(PORT_TYPE_MAX));

	if (input_ports[in_id_arg].type == in_type_arg) {
		return;
	}

	Vector<String> inputs_strings = inputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < inputs_strings.size(); i++) {
		Vector<String> arr = inputs_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		if (arr[0].to_int() == in_id_arg) {
			index += arr[0].size();
			count = arr[1].size() - 1;
			break;
		}
		index += inputs_strings[i].size();
	}

	inputs = inputs.left(index) + inputs.substr(index + count);
	inputs = inputs.insert(index, itos(in_type_arg));

	_apply_port_changes();
	emit_changed();
}

VisualShaderNodeGroupBase::PortType VisualShaderNodeGroupBase::get_input_port_type(int in_id_arg) const {
	RETURN_VALUE_IF(!input_ports.has(in_id_arg), (PortType)0);
	return input_ports[in_id_arg].type;
}

void VisualShaderNodeGroupBase::set_input_port_name(int in_id_arg, const String &in_name_arg) {
	RETURN_IF(!has_input_port(in_id_arg));
	RETURN_IF(!is_valid_port_name(in_name_arg));

	if (input_ports[in_id_arg].name == in_name_arg) {
		return;
	}

	Vector<String> inputs_strings = inputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < inputs_strings.size(); i++) {
		Vector<String> arr = inputs_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		if (arr[0].to_int() == in_id_arg) {
			index += arr[0].size() + arr[1].size();
			count = arr[2].size() - 1;
			break;
		}
		index += inputs_strings[i].size();
	}

	inputs = inputs.left(index) + inputs.substr(index + count);
	inputs = inputs.insert(index, in_name_arg);

	_apply_port_changes();
	emit_changed();
}

String VisualShaderNodeGroupBase::get_input_port_name(int in_id_arg) const {
	RETURN_VALUE_IF(!input_ports.has(in_id_arg), "");
	return input_ports[in_id_arg].name;
}

void VisualShaderNodeGroupBase::set_output_port_type(int in_id_arg, int in_type_arg) {
	RETURN_IF(!has_output_port(in_id_arg));
	RETURN_IF_BAD_INDEX(in_type_arg, int(PORT_TYPE_MAX));

	if (output_ports[in_id_arg].type == in_type_arg) {
		return;
	}

	Vector<String> output_strings = outputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < output_strings.size(); i++) {
		Vector<String> arr = output_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		if (arr[0].to_int() == in_id_arg) {
			index += arr[0].size();
			count = arr[1].size() - 1;
			break;
		}
		index += output_strings[i].size();
	}

	outputs = outputs.left(index) + outputs.substr(index + count);

	outputs = outputs.insert(index, itos(in_type_arg));

	_apply_port_changes();
	emit_changed();
}

VisualShaderNodeGroupBase::PortType VisualShaderNodeGroupBase::get_output_port_type(int in_id_arg) const {
	RETURN_VALUE_IF(!output_ports.has(in_id_arg), (PortType)0);
	return output_ports[in_id_arg].type;
}

void VisualShaderNodeGroupBase::set_output_port_name(int in_id_arg, const String &in_name_arg) {
	RETURN_IF(!has_output_port(in_id_arg));
	RETURN_IF(!is_valid_port_name(in_name_arg));

	if (output_ports[in_id_arg].name == in_name_arg) {
		return;
	}

	Vector<String> output_strings = outputs.split(";", false);
	int count = 0;
	int index = 0;
	for (int i = 0; i < output_strings.size(); i++) {
		Vector<String> arr = output_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		if (arr[0].to_int() == in_id_arg) {
			index += arr[0].size() + arr[1].size();
			count = arr[2].size() - 1;
			break;
		}
		index += output_strings[i].size();
	}

	outputs = outputs.left(index) + outputs.substr(index + count);

	outputs = outputs.insert(index, in_name_arg);

	_apply_port_changes();
	emit_changed();
}

String VisualShaderNodeGroupBase::get_output_port_name(int in_id_arg) const {
	RETURN_VALUE_IF(!output_ports.has(in_id_arg), "");
	return output_ports[in_id_arg].name;
}

int VisualShaderNodeGroupBase::get_free_input_port_id() const {
	return input_ports.size();
}

int VisualShaderNodeGroupBase::get_free_output_port_id() const {
	return output_ports.size();
}

void VisualShaderNodeGroupBase::set_ctrl_pressed(Control *in_control, int in_index) {
	controls[in_index] = in_control;
}

Control *VisualShaderNodeGroupBase::is_ctrl_pressed(int in_index) {
	RETURN_VALUE_IF(!controls.has(in_index), nullptr);
	return controls[in_index];
}

void VisualShaderNodeGroupBase::_apply_port_changes() {
	Vector<String> inputs_strings = inputs.split(";", false);
	Vector<String> outputs_strings = outputs.split(";", false);

	clear_input_ports();
	clear_output_ports();

	for (int i = 0; i < inputs_strings.size(); i++) {
		Vector<String> arr = inputs_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		Port port;
		port.type = (PortType)arr[1].to_int();
		port.name = arr[2];
		input_ports[i] = port;
	}
	for (int i = 0; i < outputs_strings.size(); i++) {
		Vector<String> arr = outputs_strings[i].split(",");
		RETURN_IF(arr.size() != 3);

		Port port;
		port.type = (PortType)arr[1].to_int();
		port.name = arr[2];
		output_ports[i] = port;
	}
}

void VisualShaderNodeGroupBase::set_editable(bool in_enabled) {
	editable = in_enabled;
}

bool VisualShaderNodeGroupBase::is_editable() const {
	return editable;
}

void VisualShaderNodeGroupBase::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_inputs", "inputs"), &VisualShaderNodeGroupBase::set_inputs);
	ClassRegistry::bind_method(D_METHOD("get_inputs"), &VisualShaderNodeGroupBase::get_inputs);

	ClassRegistry::bind_method(D_METHOD("set_outputs", "outputs"), &VisualShaderNodeGroupBase::set_outputs);
	ClassRegistry::bind_method(D_METHOD("get_outputs"), &VisualShaderNodeGroupBase::get_outputs);

	ClassRegistry::bind_method(D_METHOD("is_valid_port_name", "name"), &VisualShaderNodeGroupBase::is_valid_port_name);

	ClassRegistry::bind_method(D_METHOD("add_input_port", "id", "type", "name"), &VisualShaderNodeGroupBase::add_input_port);
	ClassRegistry::bind_method(D_METHOD("remove_input_port", "id"), &VisualShaderNodeGroupBase::remove_input_port);
	ClassRegistry::bind_method(D_METHOD("get_input_port_count"), &VisualShaderNodeGroupBase::get_input_port_count);
	ClassRegistry::bind_method(D_METHOD("has_input_port", "id"), &VisualShaderNodeGroupBase::has_input_port);
	ClassRegistry::bind_method(D_METHOD("clear_input_ports"), &VisualShaderNodeGroupBase::clear_input_ports);

	ClassRegistry::bind_method(D_METHOD("add_output_port", "id", "type", "name"), &VisualShaderNodeGroupBase::add_output_port);
	ClassRegistry::bind_method(D_METHOD("remove_output_port", "id"), &VisualShaderNodeGroupBase::remove_output_port);
	ClassRegistry::bind_method(D_METHOD("get_output_port_count"), &VisualShaderNodeGroupBase::get_output_port_count);
	ClassRegistry::bind_method(D_METHOD("has_output_port", "id"), &VisualShaderNodeGroupBase::has_output_port);
	ClassRegistry::bind_method(D_METHOD("clear_output_ports"), &VisualShaderNodeGroupBase::clear_output_ports);

	ClassRegistry::bind_method(D_METHOD("set_input_port_name", "id", "name"), &VisualShaderNodeGroupBase::set_input_port_name);
	ClassRegistry::bind_method(D_METHOD("set_input_port_type", "id", "type"), &VisualShaderNodeGroupBase::set_input_port_type);
	ClassRegistry::bind_method(D_METHOD("set_output_port_name", "id", "name"), &VisualShaderNodeGroupBase::set_output_port_name);
	ClassRegistry::bind_method(D_METHOD("set_output_port_type", "id", "type"), &VisualShaderNodeGroupBase::set_output_port_type);

	ClassRegistry::bind_method(D_METHOD("get_free_input_port_id"), &VisualShaderNodeGroupBase::get_free_input_port_id);
	ClassRegistry::bind_method(D_METHOD("get_free_output_port_id"), &VisualShaderNodeGroupBase::get_free_output_port_id);
}

String VisualShaderNodeGroupBase::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	return "";
}

VisualShaderNodeGroupBase::VisualShaderNodeGroupBase() {
	simple_decl = false;
}

////////////// Expression

String VisualShaderNodeExpression::get_caption() const {
	return "Expression";
}

void VisualShaderNodeExpression::set_expression(const String &in_expression) {
	expression = in_expression;
	emit_changed();
}

String VisualShaderNodeExpression::get_expression() const {
	return expression;
}

bool VisualShaderNodeExpression::_is_valid_identifier_char(char32_t in_c) const {
	return in_c == '_' || (in_c >= 'A' && in_c <= 'Z') || (in_c >= 'a' && in_c <= 'z') || (in_c >= '0' && in_c <= '9');
}

String VisualShaderNodeExpression::_replace_port_names(const Vector<Pair<String, String>> &in_pairs, const String &in_expression) const {
	String _expression = in_expression;

	for (const Pair<String, String> &pair : in_pairs) {
		String from = pair.first;
		String to = pair.second;
		int search_idx = 0;
		int len = from.length();

		while (true) {
			int index = _expression.find(from, search_idx);
			if (index == -1) {
				break;
			}

			int left_index = index - 1;
			int right_index = index + len;
			bool left_correct = left_index <= 0 || !_is_valid_identifier_char(_expression[left_index]);
			bool right_correct = right_index >= _expression.length() || !_is_valid_identifier_char(_expression[right_index]);

			if (left_correct && right_correct) {
				_expression = _expression.erase(index, len);
				_expression = _expression.insert(index, to);

				search_idx = index + to.length();
			} else {
				search_idx = index + len;
			}
		}
	}

	return _expression;
}

String VisualShaderNodeExpression::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String _expression = expression;

	_expression = _expression.insert(0, "\n");
	_expression = _expression.replace("\n", "\n		");

	Vector<Pair<String, String>> input_port_names;
	for (int i = 0; i < get_input_port_count(); i++) {
		input_port_names.push_back(Pair<String, String>(get_input_port_name(i), in_input_vars[i]));
	}
	_expression = _replace_port_names(input_port_names, _expression);

	Vector<Pair<String, String>> output_port_names;
	for (int i = 0; i < get_output_port_count(); i++) {
		output_port_names.push_back(Pair<String, String>(get_output_port_name(i), in_output_vars[i]));
	}
	_expression = _replace_port_names(output_port_names, _expression);

	String output_initializer;

	for (int i = 0; i < get_output_port_count(); i++) {
		int port_type = get_output_port_type(i);
		String tk = "";
		switch (port_type) {
			case PORT_TYPE_SCALAR:
				tk = "0.0";
				break;
			case PORT_TYPE_SCALAR_INT:
				tk = "0";
				break;
			case PORT_TYPE_VECTOR_2D:
				tk = "vec2(0.0, 0.0)";
				break;
			case PORT_TYPE_VECTOR_3D:
				tk = "vec3(0.0, 0.0, 0.0)";
				break;
			case PORT_TYPE_VECTOR_4D:
				tk = "vec4(0.0, 0.0, 0.0, 0.0)";
				break;
			case PORT_TYPE_BOOLEAN:
				tk = "false";
				break;
			case PORT_TYPE_TRANSFORM:
				tk = "mat4(1.0)";
				break;
			default:
				continue;
		}
		output_initializer += "	" + in_output_vars[i] + " = " + tk + ";\n";
	}

	String code;
	code += output_initializer;
	code += "	{";
	code += _expression;
	code += "\n	}\n";

	return code;
}

bool VisualShaderNodeExpression::is_output_port_expandable(int in_port_arg) const {
	return false;
}

void VisualShaderNodeExpression::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_expression", "expression"), &VisualShaderNodeExpression::set_expression);
	ClassRegistry::bind_method(D_METHOD("get_expression"), &VisualShaderNodeExpression::get_expression);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "expression"), "set_expression", "get_expression");
}

VisualShaderNodeExpression::VisualShaderNodeExpression() {
	set_editable(true);
}

////////////// Global Expression

String VisualShaderNodeGlobalExpression::get_caption() const {
	return "GlobalExpression";
}

String VisualShaderNodeGlobalExpression::generate_global(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg) const {
	return expression;
}

VisualShaderNodeGlobalExpression::VisualShaderNodeGlobalExpression() {
	set_editable(false);
}

////////////// Varying

RBMap<RID, List<VisualShaderNodeVarying::Varying>> varyings;

void VisualShaderNodeVarying::add_varying(RID in_shader_rid, const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg) { // static
	varyings[in_shader_rid].push_back({ in_name_arg, in_mode, in_type_arg });
}

void VisualShaderNodeVarying::clear_varyings(RID in_shader_rid) { // static
	varyings[in_shader_rid].clear();
}

bool VisualShaderNodeVarying::has_varying(RID in_shader_rid, const String &in_name_arg) { // static
	for (const VisualShaderNodeVarying::Varying &E : varyings[in_shader_rid]) {
		if (E.name == in_name_arg) {
			return true;
		}
	}
	return false;
}

void VisualShaderNodeVarying::set_shader_rid(const RID &in_shader_rid) {
	shader_rid = in_shader_rid;
}

int VisualShaderNodeVarying::get_varyings_count() const {
	return varyings[shader_rid].size();
}

String VisualShaderNodeVarying::get_varying_name_by_index(int in_idx_arg) const {
	if (in_idx_arg >= 0 && in_idx_arg < varyings[shader_rid].size()) {
		return varyings[shader_rid].get(in_idx_arg).name;
	}
	return "";
}

VisualShader::VaryingType VisualShaderNodeVarying::get_varying_type_by_name(const String &in_name_arg) const {
	for (const VisualShaderNodeVarying::Varying &varying : varyings[shader_rid]) {
		if (varying.name == in_name_arg) {
			return varying.type;
		}
	}
	return VisualShader::VARYING_TYPE_FLOAT;
}

VisualShader::VaryingType VisualShaderNodeVarying::get_varying_type_by_index(int in_idx_arg) const {
	if (in_idx_arg >= 0 && in_idx_arg < varyings[shader_rid].size()) {
		return varyings[shader_rid].get(in_idx_arg).type;
	}
	return VisualShader::VARYING_TYPE_FLOAT;
}

VisualShader::VaryingMode VisualShaderNodeVarying::get_varying_mode_by_name(const String &in_name_arg) const {
	for (const VisualShaderNodeVarying::Varying &varying : varyings[shader_rid]) {
		if (varying.name == in_name_arg) {
			return varying.mode;
		}
	}
	return VisualShader::VARYING_MODE_VERTEX_TO_FRAG_LIGHT;
}

VisualShader::VaryingMode VisualShaderNodeVarying::get_varying_mode_by_index(int in_idx_arg) const {
	if (in_idx_arg >= 0 && in_idx_arg < varyings[shader_rid].size()) {
		return varyings[shader_rid].get(in_idx_arg).mode;
	}
	return VisualShader::VARYING_MODE_VERTEX_TO_FRAG_LIGHT;
}

VisualShaderNodeVarying::PortType VisualShaderNodeVarying::get_port_type_by_index(int in_idx_arg) const {
	if (in_idx_arg >= 0 && in_idx_arg < varyings[shader_rid].size()) {
		return get_port_type(varyings[shader_rid].get(in_idx_arg).type, 0);
	}
	return PORT_TYPE_SCALAR;
}

//////////////

void VisualShaderNodeVarying::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_varying_name", "name"), &VisualShaderNodeVarying::set_varying_name);
	ClassRegistry::bind_method(D_METHOD("get_varying_name"), &VisualShaderNodeVarying::get_varying_name);

	ClassRegistry::bind_method(D_METHOD("set_varying_type", "type"), &VisualShaderNodeVarying::set_varying_type);
	ClassRegistry::bind_method(D_METHOD("get_varying_type"), &VisualShaderNodeVarying::get_varying_type);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "varying_name"), "set_varying_name", "get_varying_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "varying_type", PROPERTY_HINT_ENUM, "Float,Int,Vector2,Vector3,Vector4,Boolean,Transform"), "set_varying_type", "get_varying_type");
}

String VisualShaderNodeVarying::get_type_str() const {
	switch (varying_type) {
		case VisualShader::VARYING_TYPE_FLOAT:
			return "float";
		case VisualShader::VARYING_TYPE_INT:
			return "int";
		case VisualShader::VARYING_TYPE_UINT:
			return "uint";
		case VisualShader::VARYING_TYPE_VECTOR_2D:
			return "vec2";
		case VisualShader::VARYING_TYPE_VECTOR_3D:
			return "vec3";
		case VisualShader::VARYING_TYPE_VECTOR_4D:
			return "vec4";
		case VisualShader::VARYING_TYPE_BOOLEAN:
			return "bool";
		case VisualShader::VARYING_TYPE_TRANSFORM:
			return "mat4";
		default:
			break;
	}
	return "";
}

VisualShaderNodeVarying::PortType VisualShaderNodeVarying::get_port_type(VisualShader::VaryingType in_type_arg, int in_port_arg) const {
	switch (in_type_arg) {
		case VisualShader::VARYING_TYPE_INT:
			return PORT_TYPE_SCALAR_INT;
		case VisualShader::VARYING_TYPE_UINT:
			return PORT_TYPE_SCALAR_UINT;
		case VisualShader::VARYING_TYPE_VECTOR_2D:
			return in_port_arg == 0 ? PORT_TYPE_VECTOR_2D : PORT_TYPE_SCALAR;
		case VisualShader::VARYING_TYPE_VECTOR_3D:
			return in_port_arg == 0 ? PORT_TYPE_VECTOR_3D : PORT_TYPE_SCALAR;
		case VisualShader::VARYING_TYPE_VECTOR_4D:
			return in_port_arg == 0 ? PORT_TYPE_VECTOR_4D : PORT_TYPE_SCALAR;
		case VisualShader::VARYING_TYPE_BOOLEAN:
			return PORT_TYPE_BOOLEAN;
		case VisualShader::VARYING_TYPE_TRANSFORM:
			return PORT_TYPE_TRANSFORM;
		default:
			break;
	}
	return PORT_TYPE_SCALAR;
}

void VisualShaderNodeVarying::set_varying_name(String in_varying_name) {
	if (varying_name == in_varying_name) {
		return;
	}
	varying_name = in_varying_name;
	emit_changed();
}

String VisualShaderNodeVarying::get_varying_name() const {
	return varying_name;
}

void VisualShaderNodeVarying::set_varying_type(VisualShader::VaryingType in_varying_type) {
	RETURN_IF_BAD_INDEX(in_varying_type, VisualShader::VARYING_TYPE_MAX);
	if (varying_type == in_varying_type) {
		return;
	}
	varying_type = in_varying_type;
	emit_changed();
}

VisualShader::VaryingType VisualShaderNodeVarying::get_varying_type() const {
	return varying_type;
}

////////////// Varying Setter

String VisualShaderNodeVaryingSetter::get_caption() const {
	return "VaryingSetter";
}

int VisualShaderNodeVaryingSetter::get_input_port_count() const {
	return 1;
}

VisualShaderNodeVaryingSetter::PortType VisualShaderNodeVaryingSetter::get_input_port_type(int in_port_arg) const {
	return get_port_type(varying_type, in_port_arg);
}

String VisualShaderNodeVaryingSetter::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeVaryingSetter::get_output_port_count() const {
	return 0;
}

VisualShaderNodeVaryingSetter::PortType VisualShaderNodeVaryingSetter::get_output_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVaryingSetter::get_output_port_name(int in_port_arg) const {
	return "";
}

String VisualShaderNodeVaryingSetter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String code;
	if (varying_name == "[None]") {
		return code;
	}
	code += vformat("	var_%s = %s;\n", varying_name, in_input_vars[0]);
	return code;
}

////////////// Varying Getter

String VisualShaderNodeVaryingGetter::get_caption() const {
	return "VaryingGetter";
}

int VisualShaderNodeVaryingGetter::get_input_port_count() const {
	return 0;
}

VisualShaderNodeVaryingGetter::PortType VisualShaderNodeVaryingGetter::get_input_port_type(int in_port_arg) const {
	return PORT_TYPE_SCALAR;
}

String VisualShaderNodeVaryingGetter::get_input_port_name(int in_port_arg) const {
	return "";
}

int VisualShaderNodeVaryingGetter::get_output_port_count() const {
	return 1;
}

VisualShaderNodeVaryingGetter::PortType VisualShaderNodeVaryingGetter::get_output_port_type(int in_port_arg) const {
	return get_port_type(varying_type, in_port_arg);
}

String VisualShaderNodeVaryingGetter::get_output_port_name(int in_port_arg) const {
	return "";
}

bool VisualShaderNodeVaryingGetter::has_output_port_preview(int in_port_arg) const {
	return false;
}

String VisualShaderNodeVaryingGetter::generate_code(Shader::Mode in_mode, VisualShader::Type in_type_arg, int in_id_arg, const String *in_input_vars, const String *in_output_vars, bool in_for_preview) const {
	String from = varying_name;

	if (varying_name == "[None]" || in_for_preview) {
		switch (varying_type) {
			case VisualShader::VARYING_TYPE_FLOAT:
				from = "0.0";
				break;
			case VisualShader::VARYING_TYPE_INT:
				from = "0";
				break;
			case VisualShader::VARYING_TYPE_UINT:
				from = "0u";
				break;
			case VisualShader::VARYING_TYPE_VECTOR_2D:
				from = "vec2(0.0)";
				break;
			case VisualShader::VARYING_TYPE_VECTOR_3D:
				from = "vec3(0.0)";
				break;
			case VisualShader::VARYING_TYPE_VECTOR_4D:
				from = "vec4(0.0)";
				break;
			case VisualShader::VARYING_TYPE_BOOLEAN:
				from = "false";
				break;
			case VisualShader::VARYING_TYPE_TRANSFORM:
				from = "mat4(1.0)";
				break;
			default:
				break;
		}
		return vformat("	%s = %s;\n", in_output_vars[0], from);
	}
	return vformat("	%s = var_%s;\n", in_output_vars[0], from);
}

VisualShaderNodeVaryingGetter::VisualShaderNodeVaryingGetter() {
	varying_name = "[None]";
}
