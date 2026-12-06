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

Dictionary _port(const Dictionary &p_port, int p_index) {
	Dictionary shaped;
	shaped["index"] = p_index;
	shaped["name"] = p_port["name"];
	shaped["sort"] = p_port["sort"];
	shaped["type"] = AiGraphShapes::get_type_name(p_port["type"]);
	if (!String(p_port.get("parameter", String())).is_empty()) {
		shaped["parameter"] = p_port["parameter"];
	}
	if (bool(p_port.get("optional", false))) {
		shaped["optional"] = true;
	}
	return shaped;
}

Array _ports(const Array &p_ports) {
	Array shaped;
	for (int i = 0; i < p_ports.size(); i++) {
		shaped.push_back(_port(p_ports[i], i));
	}
	return shaped;
}

Dictionary _typed(const Dictionary &p_typed) {
	Dictionary shaped;
	shaped["name"] = p_typed["name"];
	shaped["type"] = AiGraphShapes::get_type_name(p_typed["type"]);
	return shaped;
}

Dictionary _signal(const Dictionary &p_signal) {
	Array arguments;
	for (const Variant &argument : Array(p_signal["arguments"])) {
		arguments.push_back(_typed(argument));
	}
	Dictionary shaped;
	shaped["name"] = p_signal["name"];
	shaped["arguments"] = arguments;
	return shaped;
}

Dictionary _function_head(const Dictionary &p_function) {
	Dictionary shaped;
	shaped["name"] = p_function["name"];
	shaped["steps"] = Array(p_function["steps"]).size();
	if (!String(p_function["error"]).is_empty()) {
		shaped["error"] = p_function["error"];
	}
	return shaped;
}

// A wire holds port numbers. The name of the port is what an assistant can read and give back.
String _port_name(const Dictionary &p_function, int p_step, const String &p_side, int p_port) {
	const Array ports = AiGraphShapes::find_step(p_function, p_step).get(p_side, Array());
	if (p_port < 0 || p_port >= ports.size()) {
		return itos(p_port);
	}
	return Dictionary(ports[p_port])["name"];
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

String get_type_name(int p_type) {
	if (p_type < 0 || p_type >= int(std::size(TYPE_NAMES))) {
		return vformat("Type %d", p_type);
	}
	return TYPE_NAMES[p_type];
}

int find_type(const String &p_name) {
	for (int i = 0; i < int(std::size(TYPE_NAMES)); i++) {
		if (p_name.nocasecmp_to(TYPE_NAMES[i]) == 0) {
			return i;
		}
	}
	return -1;
}

Dictionary find_step(const Dictionary &p_function, int p_id) {
	for (const Variant &step : Array(p_function["steps"])) {
		if (int(Dictionary(step)["id"]) == p_id) {
			return step;
		}
	}
	return Dictionary();
}

Dictionary shape_variable(const Dictionary &p_variable) {
	Dictionary shaped;
	shaped["name"] = p_variable["name"];
	shaped["type"] = get_type_name(p_variable["type"]);
	shaped["default"] = p_variable["default"];
	shaped["exported"] = p_variable["exported"];
	shaped["category"] = p_variable["category"];
	shaped["description"] = p_variable["description"];
	return shaped;
}

Dictionary shape_summary(const Dictionary &p_document) {
	Dictionary shaped;
	shaped["base_type"] = p_document["base_type"];
	if (!String(p_document["error"]).is_empty()) {
		shaped["error"] = p_document["error"];
	}
	Array variables;
	for (const Variant &variable : Array(p_document["variables"])) {
		variables.push_back(shape_variable(variable));
	}
	Array signals;
	for (const Variant &declared : Array(p_document["signals"])) {
		signals.push_back(_signal(declared));
	}
	Array functions;
	for (const Variant &function : Array(p_document["functions"])) {
		functions.push_back(_function_head(function));
	}
	shaped["variables"] = variables;
	shaped["signals"] = signals;
	shaped["functions"] = functions;
	return shaped;
}

Dictionary shape_step(const Dictionary &p_step) {
	Dictionary shaped;
	shaped["id"] = int(p_step["id"]);
	shaped["kind"] = p_step["kind"];
	shaped["x"] = p_step["x"];
	shaped["y"] = p_step["y"];
	shaped["parameters"] = p_step["parameters"];
	shaped["inputs"] = _ports(p_step["inputs"]);
	shaped["outputs"] = _ports(p_step["outputs"]);
	if (!bool(p_step["known"])) {
		shaped["known"] = false;
	}
	if (!String(p_step["problem"]).is_empty()) {
		shaped["problem"] = p_step["problem"];
	}
	const Dictionary growth = p_step["growth"];
	if (String(growth.get("side", "none")) != "none") {
		shaped["growth"] = growth;
	}
	return shaped;
}

Dictionary shape_entry(const Dictionary &p_entry) {
	Dictionary shaped;
	shaped["kind"] = p_entry["kind"];
	shaped["group"] = p_entry["group"];
	shaped["label"] = p_entry["label"];
	shaped["parameters"] = p_entry["parameters"];
	shaped["inputs"] = _ports(p_entry["inputs"]);
	shaped["outputs"] = _ports(p_entry["outputs"]);
	return shaped;
}

Dictionary shape_wire(const Dictionary &p_function, const Dictionary &p_wire) {
	const int from = p_wire["from_step"];
	const int to = p_wire["to_step"];
	Dictionary shaped;
	shaped["from_step"] = from;
	shaped["from_port"] = _port_name(p_function, from, "outputs", p_wire["from_port"]);
	shaped["to_step"] = to;
	shaped["to_port"] = _port_name(p_function, to, "inputs", p_wire["to_port"]);
	return shaped;
}

Dictionary shape_function(const Dictionary &p_function) {
	Array steps;
	for (const Variant &step : Array(p_function["steps"])) {
		steps.push_back(shape_step(step));
	}
	Array wires;
	for (const Variant &wire : Array(p_function["wires"])) {
		wires.push_back(shape_wire(p_function, wire));
	}
	Dictionary shaped = _function_head(p_function);
	shaped["steps"] = steps;
	shaped["wires"] = wires;
	shaped["frames"] = p_function["frames"];
	return shaped;
}

Array list_problems(const Dictionary &p_document) {
	Array problems;
	if (!String(p_document["error"]).is_empty()) {
		Dictionary problem;
		problem["problem"] = p_document["error"];
		problems.push_back(problem);
	}
	for (const Variant &entry : Array(p_document["functions"])) {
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
