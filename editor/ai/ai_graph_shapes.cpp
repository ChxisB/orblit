/**************************************************************************/
/*  ai_graph_shapes.cpp                                                   */

#include "ai_graph_shapes.h"

#include "core/variant/variant.h"

#include <iterator>

namespace {

const char *const TYPE_NAMES[] = {
	"Any", "Bool", "Int", "Float", "String", "Vector2", "Vector2i", "Rect2", "Rect2i", "Vector3", "Vector3i",
	"Transform2D", "Vector4", "Vector4i", "Plane", "Quaternion", "AABB", "Basis", "Transform3D", "Projection",
	"Color", "StringName", "EntityPath", "RID", "Object", "Callable", "Signal", "Dictionary", "Array",
	"PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array",
	"PackedStringArray", "PackedVector2Array", "PackedVector3Array", "PackedColorArray", "PackedVector4Array"
};

Dictionary _port(const Dictionary &in_port_arg, int in_index) {
	Dictionary shaped;
	shaped["index"] = in_index;
	shaped["name"] = in_port_arg["name"];
	shaped["sort"] = in_port_arg["sort"];
	shaped["type"] = AiGraphShapes::get_type_name(in_port_arg["type"]);
	if (!String(in_port_arg.get("parameter", String())).is_empty()) {
		shaped["parameter"] = in_port_arg["parameter"];
	}
	if (bool(in_port_arg.get("optional", false))) {
		shaped["optional"] = true;
	}
	return shaped;
}

Array _ports(const Array &in_ports) {
	Array shaped;
	for (int i = 0; i < in_ports.size(); i++) {
		shaped.push_back(_port(in_ports[i], i));
	}
	return shaped;
}

Dictionary _typed(const Dictionary &in_typed) {
	Dictionary shaped;
	shaped["name"] = in_typed["name"];
	shaped["type"] = AiGraphShapes::get_type_name(in_typed["type"]);
	return shaped;
}

Dictionary _signal(const Dictionary &in_signal) {
	Array arguments;
	for (const Variant &argument : Array(in_signal["arguments"])) {
		arguments.push_back(_typed(argument));
	}
	Dictionary shaped;
	shaped["name"] = in_signal["name"];
	shaped["arguments"] = arguments;
	return shaped;
}

Dictionary _function_head(const Dictionary &in_function) {
	Dictionary shaped;
	shaped["name"] = in_function["name"];
	shaped["steps"] = Array(in_function["steps"]).size();
	if (!String(in_function["error"]).is_empty()) {
		shaped["error"] = in_function["error"];
	}
	return shaped;
}

// A wire holds port numbers. The name of the port is what an assistant can read and give back.
String _port_name(const Dictionary &in_function, int in_step_arg, const String &in_side, int in_port_arg) {
	const Array ports = AiGraphShapes::find_step(in_function, in_step_arg).get(in_side, Array());
	if (in_port_arg < 0 || in_port_arg >= ports.size()) {
		return itos(in_port_arg);
	}
	return Dictionary(ports[in_port_arg])["name"];
}

} //namespace

namespace AiGraphShapes {

Vector<String> list_type_names() {
	Vector<String> names;
	for (const char *name : TYPE_NAMES) {
		names.push_back(name);
	}
	return names;
}

String get_type_name(int in_type_arg) {
	if (in_type_arg < 0 || in_type_arg >= int(std::size(TYPE_NAMES))) {
		return vformat("Type %d", in_type_arg);
	}
	return TYPE_NAMES[in_type_arg];
}

int find_type(const String &in_name_arg) {
	for (int i = 0; i < int(std::size(TYPE_NAMES)); i++) {
		if (in_name_arg.nocasecmp_to(TYPE_NAMES[i]) == 0) {
			return i;
		}
	}
	return -1;
}

Dictionary find_step(const Dictionary &in_function, int in_id_arg) {
	for (const Variant &step : Array(in_function["steps"])) {
		if (int(Dictionary(step)["id"]) == in_id_arg) {
			return step;
		}
	}
	return Dictionary();
}

Dictionary shape_variable(const Dictionary &in_variable) {
	Dictionary shaped;
	shaped["name"] = in_variable["name"];
	shaped["type"] = get_type_name(in_variable["type"]);
	shaped["default"] = in_variable["default"];
	shaped["exported"] = in_variable["exported"];
	shaped["category"] = in_variable["category"];
	shaped["description"] = in_variable["description"];
	return shaped;
}

Dictionary shape_summary(const Dictionary &in_document) {
	Dictionary shaped;
	shaped["base_type"] = in_document["base_type"];
	if (!String(in_document["error"]).is_empty()) {
		shaped["error"] = in_document["error"];
	}
	Array variables;
	for (const Variant &variable : Array(in_document["variables"])) {
		variables.push_back(shape_variable(variable));
	}
	Array signals;
	for (const Variant &declared : Array(in_document["signals"])) {
		signals.push_back(_signal(declared));
	}
	Array functions;
	for (const Variant &function : Array(in_document["functions"])) {
		functions.push_back(_function_head(function));
	}
	shaped["variables"] = variables;
	shaped["signals"] = signals;
	shaped["functions"] = functions;
	return shaped;
}

Dictionary shape_step(const Dictionary &in_step_arg) {
	Dictionary shaped;
	shaped["id"] = int(in_step_arg["id"]);
	shaped["kind"] = in_step_arg["kind"];
	shaped["x"] = in_step_arg["x"];
	shaped["y"] = in_step_arg["y"];
	shaped["parameters"] = in_step_arg["parameters"];
	shaped["inputs"] = _ports(in_step_arg["inputs"]);
	shaped["outputs"] = _ports(in_step_arg["outputs"]);
	if (!bool(in_step_arg["known"])) {
		shaped["known"] = false;
	}
	if (!String(in_step_arg["problem"]).is_empty()) {
		shaped["problem"] = in_step_arg["problem"];
	}
	const Dictionary growth = in_step_arg["growth"];
	if (String(growth.get("side", "none")) != "none") {
		shaped["growth"] = growth;
	}
	return shaped;
}

Dictionary shape_entry(const Dictionary &in_entry) {
	Dictionary shaped;
	shaped["kind"] = in_entry["kind"];
	shaped["group"] = in_entry["group"];
	shaped["label"] = in_entry["label"];
	shaped["parameters"] = in_entry["parameters"];
	shaped["inputs"] = _ports(in_entry["inputs"]);
	shaped["outputs"] = _ports(in_entry["outputs"]);
	return shaped;
}

Dictionary shape_wire(const Dictionary &in_function, const Dictionary &in_wire) {
	const int from = in_wire["from_step"];
	const int to = in_wire["to_step"];
	Dictionary shaped;
	shaped["from_step"] = from;
	shaped["from_port"] = _port_name(in_function, from, "outputs", in_wire["from_port"]);
	shaped["to_step"] = to;
	shaped["to_port"] = _port_name(in_function, to, "inputs", in_wire["to_port"]);
	return shaped;
}

Dictionary shape_function(const Dictionary &in_function) {
	Array steps;
	for (const Variant &step : Array(in_function["steps"])) {
		steps.push_back(shape_step(step));
	}
	Array wires;
	for (const Variant &wire : Array(in_function["wires"])) {
		wires.push_back(shape_wire(in_function, wire));
	}
	Dictionary shaped = _function_head(in_function);
	shaped["steps"] = steps;
	shaped["wires"] = wires;
	shaped["frames"] = in_function["frames"];
	return shaped;
}

Array list_problems(const Dictionary &in_document) {
	Array problems;
	if (!String(in_document["error"]).is_empty()) {
		Dictionary problem;
		problem["problem"] = in_document["error"];
		problems.push_back(problem);
	}
	for (const Variant &entry : Array(in_document["functions"])) {
		const Dictionary function = entry;
		if (!String(function["error"]).is_empty()) {
			Dictionary problem;
			problem["function"] = function["name"];
			problem["problem"] = function["error"];
			problems.push_back(problem);
		}
		for (const Variant &step_entry : Array(function["steps"])) {
			const Dictionary step = step_entry;
			if (String(step["problem"]).is_empty()) {
				continue;
			}
			Dictionary problem;
			problem["function"] = function["name"];
			problem["step"] = int(step["id"]);
			problem["kind"] = step["kind"];
			problem["problem"] = step["problem"];
			problems.push_back(problem);
		}
	}
	return problems;
}

} //namespace AiGraphShapes
