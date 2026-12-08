/**************************************************************************/
/*  graph_document.cpp                                                    */

#include "graph_document.h"

#include "graph_names.h"
#include "graph_script.h"
#include "graph_warnings.h"

#include "core/io/json.h"
#include "core/variant/variant_parser.h"

namespace GraphDocument {

namespace {

String text_of(const Variant &in_value) {
	String text;
	VariantWriter::write_to_string(in_value, text);
	return text;
}

Dictionary texts_of(const Dictionary &in_values_arg) {
	Dictionary texts;
	const Array keys = in_values_arg.keys();
	for (const Variant &key : keys) {
		texts[key] = text_of(in_values_arg[key]);
	}
	return texts;
}

String sort_name(GraphPortSort in_sort) {
	return in_sort == GraphPortSort::FLOW ? "flow" : "data";
}

Array ports_of(const GraphStepKind &in_kind, const Dictionary &in_parameters, GraphPinSide in_side) {
	Array ports;
	const int count = GraphStepKinds::get_port_count(in_kind, in_parameters, in_side);
	for (int i = 0; i < count; i++) {
		const GraphPort port = GraphStepKinds::get_port(in_kind, in_parameters, in_side, i);
		Dictionary entry;
		entry["name"] = port.name;
		entry["sort"] = sort_name(port.sort);
		entry["type"] = int(port.type);
		entry["parameter"] = port.parameter;
		entry["optional"] = port.optional;
		ports.push_back(entry);
	}
	return ports;
}

String side_name(GraphPinSide in_side) {
	if (in_side == GraphPinSide::INPUT) {
		return "input";
	}
	return in_side == GraphPinSide::OUTPUT ? "output" : "none";
}

// What an editor needs to offer a plus and a minus on a step that grows pins.
Dictionary growth_of(const GraphStepKind *in_kind, const Dictionary &in_parameters) {
	Dictionary growth;
	growth["side"] = side_name(in_kind ? in_kind->growth.side : GraphPinSide::NONE);
	growth["minimum"] = in_kind ? in_kind->growth.minimum : 0;
	growth["count"] = in_kind && in_kind->growth.side != GraphPinSide::NONE ? GraphStepKinds::get_pin_count(*in_kind, in_parameters) : 0;
	growth["maximum"] = in_kind ? in_kind->growth.maximum : GraphStepKinds::MAX_PINS;
	return growth;
}

// Each parameter that holds a name, and where its names come from.
Dictionary names_of(const GraphStepKind *in_kind) {
	Dictionary names;
	for (int i = 0; in_kind && i < in_kind->names.count; i++) {
		const GraphNamedParameter &named = in_kind->names.items[i];
		names[named.key] = GraphNames::get_source_name(named.source);
	}
	return names;
}

Dictionary step_to_dictionary(const GraphStep &in_step_arg) {
	const GraphStepKind *kind = GraphStepKinds::find(in_step_arg.kind);
	Dictionary entry;
	entry["id"] = in_step_arg.id;
	entry["kind"] = String(in_step_arg.kind);
	entry["known"] = kind != nullptr;
	entry["category"] = kind ? String(kind->category) : String();
	entry["x"] = in_step_arg.position.x;
	entry["y"] = in_step_arg.position.y;
	entry["parameters"] = texts_of(in_step_arg.parameters);
	// The problem is what the parameters name wrongly, such as a class the engine does not have.
	entry["problem"] = kind ? GraphStepKinds::get_ports_problem(*kind, in_step_arg.parameters) : String();
	entry["inputs"] = kind ? ports_of(*kind, in_step_arg.parameters, GraphPinSide::INPUT) : Array();
	entry["outputs"] = kind ? ports_of(*kind, in_step_arg.parameters, GraphPinSide::OUTPUT) : Array();
	entry["growth"] = growth_of(kind, in_step_arg.parameters);
	entry["names"] = names_of(kind);
	return entry;
}

Dictionary wire_to_dictionary(const GraphWire &in_wire) {
	Dictionary entry;
	entry["from_step"] = in_wire.from_step;
	entry["from_port"] = in_wire.from_port;
	entry["to_step"] = in_wire.to_step;
	entry["to_port"] = in_wire.to_port;
	return entry;
}

Dictionary function_to_dictionary(const GraphScript &in_script, const GraphFunction &in_function) {
	Array steps;
	for (int i = 0; i < in_function.get_step_count(); i++) {
		steps.push_back(step_to_dictionary(in_function.get_step_at(i)));
	}
	Array wires;
	for (int i = 0; i < in_function.get_wire_count(); i++) {
		wires.push_back(wire_to_dictionary(in_function.get_wire_at(i)));
	}
	Array frames;
	for (int i = 0; i < in_function.get_frame_count(); i++) {
		frames.push_back(in_function.get_frame_at(i).to_dictionary());
	}
	const GraphCompiledFunction *compiled = in_script.get_compiled(in_function.get_name());
	Dictionary entry;
	entry["name"] = in_function.get_name();
	entry["error"] = compiled ? compiled->error : String();
	entry["steps"] = steps;
	entry["wires"] = wires;
	entry["frames"] = frames;
	return entry;
}

Dictionary variable_to_dictionary(const GraphVariable &in_variable) {
	Dictionary entry;
	entry["name"] = String(in_variable.name);
	entry["type"] = int(in_variable.type);
	entry["default"] = text_of(in_variable.default_value);
	entry["exported"] = in_variable.exported;
	entry["hint"] = int(in_variable.hint);
	entry["hint_string"] = in_variable.hint_string;
	entry["category"] = in_variable.category;
	entry["description"] = in_variable.description;
	return entry;
}

// A signal with no arguments is stored as a name. The document always gives the list.
Dictionary signal_to_dictionary(const GraphSignal &in_signal) {
	Dictionary entry;
	entry["name"] = String(in_signal.name);
	entry["arguments"] = GraphSignatures::typed_list_to_array(in_signal.arguments);
	return entry;
}

Dictionary warning_to_dictionary(const GraphWarning &in_warning) {
	Dictionary entry;
	entry["kind"] = in_warning.kind;
	entry["function"] = in_warning.function;
	entry["step"] = in_warning.step;
	entry["name"] = in_warning.name;
	entry["text"] = in_warning.text;
	return entry;
}

} // namespace

String write(const GraphScript &in_script) {
	Array variables;
	for (const GraphVariable &variable : in_script.get_declared_variables()) {
		variables.push_back(variable_to_dictionary(variable));
	}
	Array signals;
	for (const GraphSignal &declared : in_script.get_declared_signals()) {
		signals.push_back(signal_to_dictionary(declared));
	}
	Array functions;
	for (const GraphFunction &function : in_script.get_declared_functions()) {
		functions.push_back(function_to_dictionary(in_script, function));
	}
	Array warnings;
	for (const GraphWarning &warning : GraphWarnings::find(in_script)) {
		warnings.push_back(warning_to_dictionary(warning));
	}

	Dictionary document;
	document["base_type"] = String(in_script.get_base_type());
	document["error"] = in_script.get_error();
	document["variables"] = variables;
	document["signals"] = signals;
	document["functions"] = functions;
	document["warnings"] = warnings;
	return JSON::stringify(document);
}

String write_entries(const Vector<GraphStepEntry> &in_entries) {
	Array entries;
	for (const GraphStepEntry &entry : in_entries) {
		const GraphStepKind *kind = GraphStepKinds::find(entry.kind);
		Dictionary shown;
		shown["kind"] = String(entry.kind);
		shown["group"] = entry.group;
		shown["label"] = entry.label;
		shown["parameters"] = texts_of(entry.parameters);
		// The ports the new step will have, so the palette can draw it before it is added.
		shown["inputs"] = kind ? ports_of(*kind, entry.parameters, GraphPinSide::INPUT) : Array();
		shown["outputs"] = kind ? ports_of(*kind, entry.parameters, GraphPinSide::OUTPUT) : Array();
		entries.push_back(shown);
	}
	return JSON::stringify(entries);
}

} // namespace GraphDocument
