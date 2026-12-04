/**************************************************************************/
/*  graph_step_run.cpp                                                    */

#include "graph_step_run.h"

#include "graph_call.h"

namespace {

// These numbers follow the port lists in graph_step_kinds.cpp.
constexpr int THEN = 0;
constexpr int ELSE = 1;
constexpr int BODY = 0;
constexpr int DONE = 1;
constexpr int VALUE = 1;
constexpr int CONDITION = 1;
constexpr int FROM = 1;
constexpr int TO = 2;
constexpr int COUNT_INDEX = 2;
constexpr int ITEMS = 1;
constexpr int ITEM = 2;
constexpr int EACH_INDEX = 3;
constexpr int OPERAND_A = 0;
constexpr int OPERAND_B = 1;

GraphPending loop_frame(const GraphCompiledStep &in_step_arg, int (*in_resume)(GraphCall &, GraphPending &)) {
	GraphPending frame;
	frame.step = in_step_arg.index;
	frame.loop = true;
	frame.resume = in_resume;
	return frame;
}

// A loop ends when a break marked it or its work is used up. Either way the done output follows.
int end_loop(GraphPending &in_frame_arg) {
	in_frame_arg.done = true;
	return DONE;
}

int resume_while(GraphCall &in_call, GraphPending &in_frame_arg) {
	if (in_frame_arg.stopped || !bool(in_call.input(in_call.get_step(in_frame_arg.step), CONDITION))) {
		return end_loop(in_frame_arg);
	}
	return BODY;
}

int resume_count(GraphCall &in_call, GraphPending &in_frame_arg) {
	if (in_frame_arg.stopped || in_frame_arg.position > in_frame_arg.end) {
		return end_loop(in_frame_arg);
	}
	in_call.store(in_call.get_step(in_frame_arg.step), COUNT_INDEX, in_frame_arg.position);
	// Stepping past the largest integer would wrap round and the loop would never reach its end.
	if (in_frame_arg.position == in_frame_arg.end) {
		in_frame_arg.stopped = true;
	} else {
		in_frame_arg.position++;
	}
	return BODY;
}

int resume_each(GraphCall &in_call, GraphPending &in_frame_arg) {
	if (in_frame_arg.stopped || !in_frame_arg.more) {
		return end_loop(in_frame_arg);
	}
	const GraphCompiledStep &step = in_call.get_step(in_frame_arg.step);
	bool valid = true;
	in_call.store(step, ITEM, in_frame_arg.container.iter_get(in_frame_arg.cursor, valid));
	in_call.store(step, EACH_INDEX, in_frame_arg.position++);
	in_frame_arg.more = in_frame_arg.container.iter_next(in_frame_arg.cursor, valid);
	return BODY;
}

int resume_sequence(GraphCall &in_call, GraphPending &in_frame_arg) {
	const int output = int(in_frame_arg.position++);
	in_frame_arg.done = in_frame_arg.position >= in_frame_arg.end;
	return output;
}

bool is_binary(int in_operator) {
	return in_operator != Variant::OP_NEGATE && in_operator != Variant::OP_POSITIVE && in_operator != Variant::OP_BIT_NEGATE && in_operator != Variant::OP_NOT;
}

// The operation of a Set step that stores its value as it is.
constexpr int PLAIN_SET = -1;

// Puts the step's operator to the two values and keeps the result in out_value_arg. When the operator
// does not take them, it fails the call and gives false. It fails the call itself, as the run
// functions here do, so its three callers do not each copy the message.
bool apply_operator(GraphCall &in_call, const GraphCompiledStep &in_step_arg, const Variant &in_a_arg, Variant &out_value_arg) {
	const Variant b = out_value_arg;
	bool valid = true;
	Variant::evaluate(Variant::Operator(in_step_arg.operation), in_a_arg, b, out_value_arg, valid);
	if (!valid) {
		in_call.fail(in_step_arg, vformat("cannot apply '%s' to a %s and a %s.", Variant::get_operator_name(Variant::Operator(in_step_arg.operation)), Variant::get_type_name(in_a_arg.get_type()), Variant::get_type_name(b.get_type())));
	}
	return valid;
}

// A Set with no operator, or an empty one, stores the new value as it is.
String resolve_set_operator(GraphCompiledStep &in_step_arg) {
	if (String(in_step_arg.parameters.get("operator", String())).is_empty()) {
		in_step_arg.operation = PLAIN_SET;
		return String();
	}
	const String error = GraphStepRun::resolve_operator(in_step_arg, Vector<StringName>());
	// A Set combines the way += does. A comparison or a logic operator would swap the held value for a bool.
	if (error.is_empty() && (in_step_arg.operation < Variant::OP_ADD || in_step_arg.operation > Variant::OP_BIT_XOR)) {
		return vformat("the operator '%s' cannot combine in a Set.", String(in_step_arg.parameters.get("operator", String())));
	}
	return error;
}

String missing_name(const GraphCompiledStep &in_step_arg) {
	const Variant name = in_step_arg.parameters.get("name", Variant());
	return name.get_type() == Variant::NIL || String(name).is_empty() ? String("the step needs a 'name' parameter.") : String();
}

} // namespace

namespace GraphStepRun {

Variant eval_variable(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return in_call.read_variable(in_step_arg);
}

Variant eval_local(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return in_call.read_local(in_step_arg);
}

Variant eval_operator(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant a = in_call.input(in_step_arg, OPERAND_A);
	Variant result = in_call.input(in_step_arg, OPERAND_B);
	return apply_operator(in_call, in_step_arg, a, result) ? result : Variant();
}

int run_return(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	in_call.finish(in_step_arg, in_call.input(in_step_arg, VALUE));
	return GraphFlow::END;
}

int run_branch(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return bool(in_call.input(in_step_arg, CONDITION)) ? THEN : ELSE;
}

int run_while(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	in_call.push(loop_frame(in_step_arg, resume_while));
	return GraphFlow::END;
}

int run_count_loop(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	GraphPending frame = loop_frame(in_step_arg, resume_count);
	frame.position = in_call.input(in_step_arg, FROM);
	frame.end = in_call.input(in_step_arg, TO);
	in_call.push(frame);
	return GraphFlow::END;
}

int run_each(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	GraphPending frame = loop_frame(in_step_arg, resume_each);
	frame.container = in_call.input(in_step_arg, ITEMS);
	bool valid = true;
	frame.more = frame.container.iter_init(frame.cursor, valid);
	if (!valid) {
		in_call.fail(in_step_arg, vformat("cannot go through a %s. Give it an array, a dictionary, a packed array, a string or a number.", Variant::get_type_name(frame.container.get_type())));
		return GraphFlow::END;
	}
	in_call.push(frame);
	return GraphFlow::END;
}

int run_sequence(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	GraphPending frame;
	frame.step = in_step_arg.index;
	frame.position = 1;
	frame.end = in_step_arg.next.size();
	frame.resume = resume_sequence;
	in_call.push(frame);
	return 0;
}

int run_break(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	if (!in_call.has_loop()) {
		in_call.fail(in_step_arg, "there is no loop to leave.");
		return GraphFlow::END;
	}
	in_call.stop_loop();
	return GraphFlow::END;
}

// A Set with an operator puts it between the held value and the new one, as "+=" does. A failed
// operator leaves the held value as it was.
int run_set_variable(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Variant value = in_call.input(in_step_arg, VALUE);
	if (in_step_arg.operation != PLAIN_SET && !apply_operator(in_call, in_step_arg, in_call.read_variable(in_step_arg), value)) {
		return GraphFlow::END;
	}
	in_call.write_variable(in_step_arg, value);
	return THEN;
}

int run_set_local(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Variant value = in_call.input(in_step_arg, VALUE);
	if (in_step_arg.operation != PLAIN_SET && !apply_operator(in_call, in_step_arg, in_call.read_local(in_step_arg), value)) {
		return GraphFlow::END;
	}
	in_call.write_local(in_step_arg, value);
	return THEN;
}

String resolve_variable(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = missing_name(in_step_arg);
	if (!problem.is_empty()) {
		return problem;
	}
	const String name = in_step_arg.parameters["name"];
	return in_variables.has(StringName(name)) ? String() : vformat("there is no variable named '%s'.", name);
}

String resolve_local(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	return missing_name(in_step_arg);
}

String resolve_set_variable(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = resolve_variable(in_step_arg, in_variables);
	return problem.is_empty() ? resolve_set_operator(in_step_arg) : problem;
}

String resolve_set_local(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = resolve_local(in_step_arg, in_variables);
	return problem.is_empty() ? resolve_set_operator(in_step_arg) : problem;
}

String resolve_operator(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String symbol = in_step_arg.parameters.get("operator", String());
	for (int op = Variant::OP_EQUAL; op < Variant::OP_MAX; op++) {
		if (is_binary(op) && Variant::get_operator_name(Variant::Operator(op)) == symbol) {
			in_step_arg.operation = op;
			return String();
		}
	}
	return vformat("the operator '%s' is not known.", symbol);
}

} // namespace GraphStepRun
