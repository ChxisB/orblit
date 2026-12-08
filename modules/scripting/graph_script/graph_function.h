/**************************************************************************/
/*  graph_function.h                                                      */

#pragma once

#include "graph_step_kinds.h"

#include "core/containers/vector.h"
#include "core/math/vector2.h"
#include "core/string/ustring.h"
#include "core/variant/dictionary.h"

struct GraphStep {
	int id = 0;
	// Kept as read from a file when this build does not know it. The compile reports it.
	StringName kind;
	Vector2 position;
	Dictionary parameters;
};

struct GraphWire {
	int from_step = 0;
	int from_port = 0;
	int to_step = 0;
	int to_port = 0;

	bool operator==(const GraphWire &in_other) const {
		return from_step == in_other.from_step && from_port == in_other.from_port && to_step == in_other.to_step && to_port == in_other.to_port;
	}
};

// A step parameter that names something the script declares, such as the variable a Get step reads.
struct GraphReference {
	const char *kind;
	const char *parameter;
	// The input that takes the object the step acts on, or -1 for a step with none. A step that acts
	// on another object holds a name that is not one of this script's.
	int target_port;
};

// A labeled rectangle on the canvas. It holds no steps and does not affect how the function
// runs. The editor moves the steps inside it along with it.
struct GraphCommentFrame {
	int id = 0;
	String title;
	Vector2 position;
	Vector2 size;
	bool collapsed = false;

	Dictionary to_dictionary() const;
	// Reads the shape to_dictionary writes. A number may be an int or a float, because JSON has both.
	static Error from_variant(const Variant &in_value, GraphCommentFrame &out_frame);
};

// The steps and wires of one function. Every change goes through a method here, and a
// method that returns an error leaves the function as it was.
class GraphFunction {
	String name;
	Vector<GraphStep> steps;
	Vector<GraphWire> wires;
	Vector<GraphCommentFrame> frames;

	int _find_step_index(int in_id_arg) const;
	int _find_wire_index(const GraphWire &in_wire) const;
	bool _is_input_wired(int in_step_arg, int in_port_arg) const;
	void _remove_wires_from_output(int in_step_arg, int in_port_arg);
	Error _check_wire(const GraphWire &in_wire) const;
	bool _has_complete_ports(const GraphStep &in_step_arg) const;
	bool _ports_fit(const GraphStep &in_from, const GraphStep &in_to, const GraphWire &in_wire) const;
	void _remove_broken_wires(int in_step_arg);
	Error _check_ports(const GraphStep &in_from, const GraphStep &in_to, const GraphWire &in_wire) const;
	void _remove_wires_beyond(int in_step_arg, GraphPinSide in_side, int in_port_count);

	Error _load_steps(const Array &in_steps);
	Error _load_wires(const Array &in_wires);
	Error _load_frames(const Array &in_frames);

	static Error _parse_step(const Variant &in_value, GraphStep &out_step);
	static Error _parse_wire(const Variant &in_value, GraphWire &out_wire);

public:
	GraphFunction() = default;
	explicit GraphFunction(const String &in_name_arg) :
			name(in_name_arg) {}

	const String &get_name() const { return name; }
	// The script checks the name and the calls to the function, so it is the one caller.
	void set_name(const String &in_name_arg) { name = in_name_arg; }
	int get_step_count() const { return steps.size(); }
	int get_wire_count() const { return wires.size(); }
	int get_frame_count() const { return frames.size(); }
	const GraphStep *get_step(int in_id_arg) const;
	const GraphStep &get_step_at(int in_index) const { return steps[in_index]; }
	const GraphWire &get_wire_at(int in_index) const { return wires[in_index]; }
	const GraphCommentFrame &get_frame_at(int in_index) const { return frames[in_index]; }
	int get_valid_step_id() const;
	bool has_wire(const GraphWire &in_wire) const;
	bool has_step_of_kind(const StringName &in_kind) const;

	Error add_step(int in_id_arg, const StringName &in_kind);
	Error remove_step(int in_id_arg);
	Error move_step(int in_id_arg, const Vector2 &in_position);
	// The "pins" parameter changes only here, because wires on a removed pin go with it.
	Error set_step_parameter(int in_id_arg, const StringName &in_parameter, const Variant &in_value);
	Error set_pin_count(int in_id_arg, int in_count);
	// Writes in_new into the parameter of every step the reference lists that holds in_old and acts
	// on the owner of the script.
	void rename_references(const GraphReference &in_reference, const StringName &in_old, const StringName &in_new);
	// The steps with these ids and the wires between them, in a function with no name. An id that
	// is not a step is skipped. So is the entry step, because a function has one.
	GraphFunction extract(const Vector<int> &in_ids) const;
	// The name each step of the reference's kind holds in its parameter, for the steps that act on the
	// owner. A name that two steps hold is listed twice.
	Vector<StringName> get_references(const GraphReference &in_reference) const;
	// False when a wire feeds the target input, or the step names another emitter by path.
	// in_target_port is -1 for a step with no target input.
	bool acts_on_owner(const GraphStep &in_step_arg, int in_target_port) const;
	// Adds copies of the steps and wires of in_source under new ids, with the upper left step at
	// in_corner. out_ids gets the new ids in the order of the source steps.
	void paste(const GraphFunction &in_source, const Vector2 &in_corner, Vector<int> &out_ids);
	Error connect_steps(const GraphWire &in_wire);
	Error disconnect_steps(const GraphWire &in_wire);
	// Adds the frame, or replaces the frame with the same id.
	Error set_frame(const GraphCommentFrame &in_frame_arg);
	Error remove_frame(int in_id_arg);

	Dictionary to_dictionary() const;
	// Leaves out_function half filled on an error. The caller drops it then.
	static Error from_dictionary(const Dictionary &in_dictionary, GraphFunction &out_function);
};
