/**************************************************************************/
/*  graph_function.cpp                                                    */

#include "graph_function.h"

#include "core/containers/hash_map.h"
#include "core/variant/array.h"

int GraphFunction::_find_step_index(int in_id_arg) const {
	for (int i = 0; i < steps.size(); i++) {
		if (steps[i].id == in_id_arg) {
			return i;
		}
	}
	return -1;
}

int GraphFunction::_find_wire_index(const GraphWire &in_wire) const {
	for (int i = 0; i < wires.size(); i++) {
		if (wires[i] == in_wire) {
			return i;
		}
	}
	return -1;
}

bool GraphFunction::_is_input_wired(int in_step_arg, int in_port_arg) const {
	for (const GraphWire &wire : wires) {
		if (wire.to_step == in_step_arg && wire.to_port == in_port_arg) {
			return true;
		}
	}
	return false;
}

void GraphFunction::_remove_wires_from_output(int in_step_arg, int in_port_arg) {
	for (int i = wires.size() - 1; i >= 0; i--) {
		if (wires[i].from_step == in_step_arg && wires[i].from_port == in_port_arg) {
			wires.remove_at(i);
		}
	}
}

const GraphStep *GraphFunction::get_step(int in_id_arg) const {
	const int index = _find_step_index(in_id_arg);
	return index < 0 ? nullptr : &steps[index];
}

int GraphFunction::get_valid_step_id() const {
	int next = 1;
	for (const GraphStep &step : steps) {
		next = MAX(next, step.id + 1);
	}
	return next;
}

bool GraphFunction::has_wire(const GraphWire &in_wire) const {
	return _find_wire_index(in_wire) >= 0;
}

bool GraphFunction::has_step_of_kind(const StringName &in_kind) const {
	for (const GraphStep &step : steps) {
		if (step.kind == in_kind) {
			return true;
		}
	}
	return false;
}

Error GraphFunction::add_step(int in_id_arg, const StringName &in_kind) {
	if (in_id_arg < 1 || !GraphStepKinds::find(in_kind)) {
		return ERR_INVALID_PARAMETER;
	}
	if (_find_step_index(in_id_arg) >= 0) {
		return ERR_ALREADY_EXISTS;
	}
	GraphStep step;
	step.id = in_id_arg;
	step.kind = in_kind;
	steps.push_back(step);
	return OK;
}

Error GraphFunction::remove_step(int in_id_arg) {
	const int index = _find_step_index(in_id_arg);
	if (index < 0) {
		return ERR_DOES_NOT_EXIST;
	}
	steps.remove_at(index);
	for (int i = wires.size() - 1; i >= 0; i--) {
		if (wires[i].from_step == in_id_arg || wires[i].to_step == in_id_arg) {
			wires.remove_at(i);
		}
	}
	return OK;
}

Error GraphFunction::move_step(int in_id_arg, const Vector2 &in_position) {
	const int index = _find_step_index(in_id_arg);
	if (index < 0) {
		return ERR_DOES_NOT_EXIST;
	}
	steps.write[index].position = in_position;
	return OK;
}

namespace {

bool holds_name(const Dictionary &in_parameters, const char *in_parameter, const StringName &in_name_arg) {
	const Variant value = in_parameters.get(in_parameter, Variant());
	const bool is_text = value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME;
	return is_text && StringName(String(value)) == in_name_arg;
}

} // namespace

bool GraphFunction::_acts_on_owner(const GraphStep &in_step_arg, int in_target_port) const {
	if (in_target_port >= 0 && _is_input_wired(in_step_arg.id, in_target_port)) {
		return false;
	}
	// A signal received step names its emitter by a path in this parameter.
	const Variant target = in_step_arg.parameters.get("target", Variant());
	return target.get_type() == Variant::NIL || String(target).is_empty();
}

void GraphFunction::rename_references(const GraphReference &in_reference, const StringName &in_old, const StringName &in_new) {
	for (int i = 0; i < steps.size(); i++) {
		const GraphStep &step = steps[i];
		if (step.kind == in_reference.kind && holds_name(step.parameters, in_reference.parameter, in_old) && _acts_on_owner(step, in_reference.target_port)) {
			steps.write[i].parameters[in_reference.parameter] = String(in_new);
		}
	}
}

GraphFunction GraphFunction::extract(const Vector<int> &in_ids) const {
	GraphFunction copy;
	for (const GraphStep &step : steps) {
		// A function has one start step, so a copy never carries one of any kind.
		const GraphStepKind *kind = GraphStepKinds::find(step.kind);
		if (in_ids.has(step.id) && !(kind && kind->is_start())) {
			GraphStep taken = step;
			taken.parameters = step.parameters.duplicate(true);
			copy.steps.push_back(taken);
		}
	}
	for (const GraphWire &wire : wires) {
		if (copy._find_step_index(wire.from_step) >= 0 && copy._find_step_index(wire.to_step) >= 0) {
			copy.wires.push_back(wire);
		}
	}
	return copy;
}

Vector<StringName> GraphFunction::get_references(const GraphReference &in_reference) const {
	Vector<StringName> names;
	for (const GraphStep &step : steps) {
		const Variant value = step.parameters.get(in_reference.parameter, Variant());
		const bool is_text = value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME;
		const StringName referenced_name = is_text ? StringName(String(value)) : StringName();
		if (step.kind == in_reference.kind && referenced_name != StringName() && _acts_on_owner(step, in_reference.target_port)) {
			names.push_back(referenced_name);
		}
	}
	return names;
}

void GraphFunction::paste(const GraphFunction &in_source, const Vector2 &in_corner, Vector<int> &out_ids) {
	Vector2 corner = in_source.steps.is_empty() ? Vector2() : in_source.steps[0].position;
	for (const GraphStep &step : in_source.steps) {
		corner = corner.min(step.position);
	}
	HashMap<int, int> new_ids;
	int next = get_valid_step_id();
	for (const GraphStep &source : in_source.steps) {
		GraphStep copy = source;
		copy.id = next++;
		copy.position = source.position - corner + in_corner;
		copy.parameters = source.parameters.duplicate(true);
		new_ids[source.id] = copy.id;
		steps.push_back(copy);
		out_ids.push_back(copy.id);
	}
	for (const GraphWire &source : in_source.wires) {
		wires.push_back({ new_ids[source.from_step], source.from_port, new_ids[source.to_step], source.to_port });
	}
}

Error GraphFunction::set_step_parameter(int in_id_arg, const StringName &in_parameter, const Variant &in_value) {
	const int index = _find_step_index(in_id_arg);
	if (index < 0) {
		return ERR_DOES_NOT_EXIST;
	}
	if (in_parameter == StringName() || in_parameter == StringName("pins")) {
		return ERR_INVALID_PARAMETER;
	}
	steps.write[index].parameters[in_parameter] = in_value;
	_remove_broken_wires(in_id_arg);
	return OK;
}

void GraphFunction::_remove_wires_beyond(int in_step_arg, GraphPinSide in_side, int in_port_count) {
	for (int i = wires.size() - 1; i >= 0; i--) {
		const GraphWire &wire = wires[i];
		const bool beyond = in_side == GraphPinSide::INPUT ? (wire.to_step == in_step_arg && wire.to_port >= in_port_count) : (wire.from_step == in_step_arg && wire.from_port >= in_port_count);
		if (beyond) {
			wires.remove_at(i);
		}
	}
}

Error GraphFunction::set_pin_count(int in_id_arg, int in_count) {
	const int index = _find_step_index(in_id_arg);
	if (index < 0) {
		return ERR_DOES_NOT_EXIST;
	}
	const GraphStepKind *kind = GraphStepKinds::find(steps[index].kind);
	if (!kind) {
		return ERR_UNAVAILABLE;
	}
	if (kind->growth.side == GraphPinSide::NONE || in_count < kind->growth.minimum || in_count > kind->growth.maximum) {
		return ERR_INVALID_PARAMETER;
	}
	steps.write[index].parameters["pins"] = in_count;
	// A kind can derive ports from its pins, so the other side may shrink too.
	for (const GraphPinSide side : { GraphPinSide::INPUT, GraphPinSide::OUTPUT }) {
		_remove_wires_beyond(in_id_arg, side, GraphStepKinds::get_port_count(*kind, steps[index].parameters, side));
	}
	return OK;
}

// A step whose kind is unknown or whose parameters name nothing real has an incomplete port list,
// so a wire that does not fit it may still fit once the step is fixed.
bool GraphFunction::_has_complete_ports(const GraphStep &in_step_arg) const {
	const GraphStepKind *kind = GraphStepKinds::find(in_step_arg.kind);
	return kind && GraphStepKinds::get_ports_problem(*kind, in_step_arg.parameters).is_empty();
}

bool GraphFunction::_ports_fit(const GraphStep &in_from, const GraphStep &in_to, const GraphWire &in_wire) const {
	const GraphStepKind &from_kind = *GraphStepKinds::find(in_from.kind);
	const GraphStepKind &to_kind = *GraphStepKinds::find(in_to.kind);
	const int outputs = GraphStepKinds::get_port_count(from_kind, in_from.parameters, GraphPinSide::OUTPUT);
	const int inputs = GraphStepKinds::get_port_count(to_kind, in_to.parameters, GraphPinSide::INPUT);
	if (in_wire.from_port < 0 || in_wire.from_port >= outputs || in_wire.to_port < 0 || in_wire.to_port >= inputs) {
		return false;
	}
	const GraphPort output = GraphStepKinds::get_port(from_kind, in_from.parameters, GraphPinSide::OUTPUT, in_wire.from_port);
	const GraphPort input = GraphStepKinds::get_port(to_kind, in_to.parameters, GraphPinSide::INPUT, in_wire.to_port);
	return output.sort == input.sort;
}

// A parameter may change the ports of its step, such as the method a call step names.
void GraphFunction::_remove_broken_wires(int in_step_arg) {
	for (int i = wires.size() - 1; i >= 0; i--) {
		const GraphStep *from = get_step(wires[i].from_step);
		const GraphStep *to = get_step(wires[i].to_step);
		const bool touches = wires[i].from_step == in_step_arg || wires[i].to_step == in_step_arg;
		if (touches && from && to && _has_complete_ports(*from) && _has_complete_ports(*to) && !_ports_fit(*from, *to, wires[i])) {
			wires.remove_at(i);
		}
	}
}

Error GraphFunction::_check_ports(const GraphStep &in_from, const GraphStep &in_to, const GraphWire &in_wire) const {
	if (!_ports_fit(in_from, in_to, in_wire)) {
		return _has_complete_ports(in_from) && _has_complete_ports(in_to) ? ERR_INVALID_PARAMETER : ERR_UNAVAILABLE;
	}
	const GraphStepKind &to_kind = *GraphStepKinds::find(in_to.kind);
	if (has_wire(in_wire)) {
		return ERR_ALREADY_EXISTS;
	}
	if (GraphStepKinds::get_port(to_kind, in_to.parameters, GraphPinSide::INPUT, in_wire.to_port).sort == GraphPortSort::DATA && _is_input_wired(in_wire.to_step, in_wire.to_port)) {
		return ERR_ALREADY_IN_USE;
	}
	return OK;
}

// A step of an unknown kind has no ports to check, so its wires come back as unavailable.
Error GraphFunction::_check_wire(const GraphWire &in_wire) const {
	const GraphStep *from = get_step(in_wire.from_step);
	const GraphStep *to = get_step(in_wire.to_step);
	if (!from || !to) {
		return ERR_DOES_NOT_EXIST;
	}
	if (in_wire.from_step == in_wire.to_step) {
		return ERR_INVALID_PARAMETER;
	}
	if (!GraphStepKinds::find(from->kind) || !GraphStepKinds::find(to->kind)) {
		return ERR_UNAVAILABLE;
	}
	return _check_ports(*from, *to, in_wire);
}

Error GraphFunction::connect_steps(const GraphWire &in_wire) {
	const Error err = _check_wire(in_wire);
	if (err != OK) {
		return err;
	}
	// A flow output has one wire. A new one replaces it.
	const GraphStep &from = *get_step(in_wire.from_step);
	if (GraphStepKinds::get_port(*GraphStepKinds::find(from.kind), from.parameters, GraphPinSide::OUTPUT, in_wire.from_port).sort == GraphPortSort::FLOW) {
		_remove_wires_from_output(in_wire.from_step, in_wire.from_port);
	}
	wires.push_back(in_wire);
	return OK;
}

Error GraphFunction::disconnect_steps(const GraphWire &in_wire) {
	const int index = _find_wire_index(in_wire);
	if (index < 0) {
		return ERR_DOES_NOT_EXIST;
	}
	wires.remove_at(index);
	return OK;
}

Dictionary GraphCommentFrame::to_dictionary() const {
	Dictionary entry;
	entry["id"] = id;
	entry["title"] = title;
	entry["x"] = position.x;
	entry["y"] = position.y;
	entry["width"] = size.x;
	entry["height"] = size.y;
	entry["collapsed"] = collapsed;
	return entry;
}

namespace {

bool is_number(const Variant &in_value) {
	return in_value.get_type() == Variant::INT || in_value.get_type() == Variant::FLOAT;
}

} // namespace

Error GraphCommentFrame::from_variant(const Variant &in_value, GraphCommentFrame &out_frame) {
	if (in_value.get_type() != Variant::DICTIONARY) {
		return ERR_INVALID_DATA;
	}
	const Dictionary entry = in_value;
	for (const char *key : { "id", "x", "y", "width", "height" }) {
		if (!is_number(entry.get(key, Variant()))) {
			return ERR_INVALID_DATA;
		}
	}
	if (entry.get("title", Variant()).get_type() != Variant::STRING || entry.get("collapsed", Variant()).get_type() != Variant::BOOL) {
		return ERR_INVALID_DATA;
	}
	out_frame.id = int(entry["id"]);
	out_frame.title = entry["title"];
	out_frame.position = Vector2(entry["x"], entry["y"]);
	out_frame.size = Vector2(entry["width"], entry["height"]);
	out_frame.collapsed = entry["collapsed"];
	return OK;
}

Error GraphFunction::set_frame(const GraphCommentFrame &in_frame_arg) {
	// A frame with no area cannot be seen or grabbed.
	if (in_frame_arg.id < 1 || in_frame_arg.size.x <= 0 || in_frame_arg.size.y <= 0) {
		return ERR_INVALID_PARAMETER;
	}
	for (GraphCommentFrame &frame : frames) {
		if (frame.id == in_frame_arg.id) {
			frame = in_frame_arg;
			return OK;
		}
	}
	frames.push_back(in_frame_arg);
	return OK;
}

Error GraphFunction::remove_frame(int in_id_arg) {
	for (int i = 0; i < frames.size(); i++) {
		if (frames[i].id == in_id_arg) {
			frames.remove_at(i);
			return OK;
		}
	}
	return ERR_DOES_NOT_EXIST;
}

Dictionary GraphFunction::to_dictionary() const {
	Array step_list;
	for (const GraphStep &step : steps) {
		Dictionary entry;
		entry["id"] = step.id;
		entry["kind"] = String(step.kind);
		entry["position"] = step.position;
		entry["parameters"] = step.parameters.duplicate(true);
		step_list.push_back(entry);
	}
	Array wire_list;
	for (const GraphWire &wire : wires) {
		wire_list.push_back(Array{ wire.from_step, wire.from_port, wire.to_step, wire.to_port });
	}
	Array frame_list;
	for (const GraphCommentFrame &frame : frames) {
		frame_list.push_back(frame.to_dictionary());
	}
	Dictionary result;
	result["name"] = name;
	result["steps"] = step_list;
	result["wires"] = wire_list;
	result["frames"] = frame_list;
	return result;
}

Error GraphFunction::_parse_step(const Variant &in_value, GraphStep &out_step) {
	if (in_value.get_type() != Variant::DICTIONARY) {
		return ERR_INVALID_DATA;
	}
	const Dictionary entry = in_value;
	if (entry.get("id", Variant()).get_type() != Variant::INT || entry.get("kind", Variant()).get_type() != Variant::STRING) {
		return ERR_INVALID_DATA;
	}
	if (entry.get("position", Variant()).get_type() != Variant::VECTOR2 || entry.get("parameters", Variant()).get_type() != Variant::DICTIONARY) {
		return ERR_INVALID_DATA;
	}
	out_step.id = entry["id"];
	out_step.kind = StringName(String(entry["kind"]));
	out_step.position = entry["position"];
	out_step.parameters = Dictionary(entry["parameters"]).duplicate(true);
	return out_step.id >= 1 && out_step.kind != StringName() ? OK : ERR_INVALID_DATA;
}

Error GraphFunction::_parse_wire(const Variant &in_value, GraphWire &out_wire) {
	if (in_value.get_type() != Variant::ARRAY) {
		return ERR_INVALID_DATA;
	}
	const Array entry = in_value;
	if (entry.size() != 4) {
		return ERR_INVALID_DATA;
	}
	for (int i = 0; i < 4; i++) {
		if (entry[i].get_type() != Variant::INT) {
			return ERR_INVALID_DATA;
		}
	}
	out_wire.from_step = entry[0];
	out_wire.from_port = entry[1];
	out_wire.to_step = entry[2];
	out_wire.to_port = entry[3];
	return OK;
}

Error GraphFunction::_load_steps(const Array &in_steps) {
	for (const Variant &value : in_steps) {
		GraphStep step;
		Error err = _parse_step(value, step);
		if (err == OK && _find_step_index(step.id) >= 0) {
			err = ERR_ALREADY_EXISTS;
		}
		if (err != OK) {
			return err;
		}
		steps.push_back(step);
	}
	return OK;
}

Error GraphFunction::_load_wires(const Array &in_wires) {
	for (const Variant &value : in_wires) {
		GraphWire wire;
		Error err = _parse_wire(value, wire);
		if (err == OK) {
			err = _check_wire(wire);
		}
		// A wire on a step of an unknown kind is kept, so a save does not lose it.
		if (err != OK && err != ERR_UNAVAILABLE) {
			return err;
		}
		wires.push_back(wire);
	}
	return OK;
}

Error GraphFunction::_load_frames(const Array &in_frames) {
	for (const Variant &value : in_frames) {
		GraphCommentFrame frame;
		Error err = GraphCommentFrame::from_variant(value, frame);
		if (err == OK) {
			err = set_frame(frame);
		}
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

Error GraphFunction::from_dictionary(const Dictionary &in_dictionary, GraphFunction &out_function) {
	if (in_dictionary.get("name", Variant()).get_type() != Variant::STRING || in_dictionary.get("steps", Variant()).get_type() != Variant::ARRAY || in_dictionary.get("wires", Variant()).get_type() != Variant::ARRAY) {
		return ERR_INVALID_DATA;
	}
	out_function.name = in_dictionary["name"];
	const Error err = out_function._load_steps(in_dictionary["steps"]);
	if (err != OK) {
		return err;
	}
	const Error wires_err = out_function._load_wires(in_dictionary["wires"]);
	if (wires_err != OK) {
		return wires_err;
	}
	// A function with no frames may leave the key out.
	const Variant frames = in_dictionary.get("frames", Array());
	return frames.get_type() == Variant::ARRAY ? out_function._load_frames(frames) : ERR_INVALID_DATA;
}
