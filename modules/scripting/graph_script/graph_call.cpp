/**************************************************************************/
/*  graph_call.cpp                                                        */

#include "graph_call.h"

#include "graph_debug.h"
#include "graph_script_language.h"

#include "core/object/class_registry.h"

GraphCall::GraphCall(GraphScriptInstance *in_instance, const GraphCompiledFunction *in_function, int64_t in_step_limit) :
		instance(in_instance), function(in_function), limit(in_step_limit) {
	slots.resize(function->slot_count);
}

void GraphCall::register_members() {
	ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "_woken", &GraphCall::_woken, MethodInfo("_woken"));
	ADD_SIGNAL(MethodInfo("completed", PropertyInfo(Variant::NIL, "result", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT)));
}

int GraphCall::_target(int in_step_arg, int in_port_arg) const {
	return in_port_arg == GraphFlow::END ? -1 : function->steps[in_step_arg].next[in_port_arg];
}

int GraphCall::_resume() {
	GraphPending &frame = stack.write[stack.size() - 1];
	const int step = frame.step;
	const int port = frame.resume(*this, frame);
	if (frame.done) {
		stack.remove_at(stack.size() - 1);
	}
	return _target(step, port);
}

int GraphCall::_advance(int in_current) {
	if (in_current < 0) {
		return _resume();
	}
	const GraphCompiledStep &step = get_step(in_current);
	return _target(in_current, step.kind->run(*this, step));
}

// An argument fills the output after "then" that its name sits on. A declared local starts as
// the default of its type.
void GraphCall::_begin(const Vector<Variant> &in_arguments) {
	if (function->start >= 0) {
		const int first = get_step(function->start).slot + 1;
		for (int i = 0; i < in_arguments.size(); i++) {
			slots.write[first + i] = in_arguments[i];
		}
	}
	for (const GraphTyped &local : function->signature.locals) {
		locals[local.name] = GraphSignatures::make_default(local.type);
	}
}

Variant GraphCall::run(const Vector<Variant> &in_arguments) {
	_begin(in_arguments);
	current = function->start < 0 ? -1 : _target(function->start, 0);
	_loop();
	return result;
}

// The step budget counts from each resume, so a loop that waits on every round is not cut off
// by the rounds before it.
void GraphCall::_loop() {
	const GraphDebug::Scope listed(*this);
	ran = 0;
	while (!suspended && !returned && !failed && (current >= 0 || !stack.is_empty())) {
		// A resume has no step of its own to stop at, so only a step the call moves to can stop.
		if (current >= 0) {
			GraphDebug::before_step(*this);
		}
		const GraphCompiledStep &at = get_running_step();
		if (++ran > limit) {
			fail(at, vformat("stopped after %d steps. A loop may never end.", limit));
			break;
		}
		current = _advance(current);
	}
}

void GraphCall::wait_for(Object *in_emitter, const StringName &in_signal, const GraphPending &in_frame_arg) {
	stack.push_back(in_frame_arg);
	emitter = in_emitter->get_instance_id();
	wake_signal = in_signal;
	suspended = true;
	instance->add_waiting(Ref<GraphCall>(this));
	in_emitter->connect(in_signal, Callable(this, "_woken"), CONNECT_ONE_SHOT);
}

// What the signal sent goes to the frame on top, which is the step that waited.
void GraphCall::_woken(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	// The instance held the last reference, and it lets go of it here.
	const Ref<GraphCall> keep(this);
	emitter = ObjectID();
	if (!suspended) {
		return;
	}
	Array heard;
	for (int i = 0; i < in_argcount; i++) {
		heard.push_back(*in_args[i]);
	}
	stack.write[stack.size() - 1].container = heard;
	instance->remove_waiting(this);
	suspended = false;
	_loop();
	if (!suspended) {
		emit_signal("completed", result);
	}
}

void GraphCall::drop() {
	if (Object *source = ObjectRegistry::get_instance(emitter)) {
		const Callable wake(this, "_woken");
		if (source->is_connected(wake_signal, wake)) {
			source->disconnect(wake_signal, wake);
		}
	}
	emitter = ObjectID();
	suspended = false;
	instance = nullptr;
	function = nullptr;
	slots.clear();
	locals.clear();
	stack.clear();
}

Variant GraphCall::_read_pure(const GraphCompiledStep &in_step_arg, int in_port_arg) {
	const Variant value = in_step_arg.kind->eval(*this, in_step_arg);
	if (in_step_arg.next.size() <= 1) {
		return value;
	}
	const Array outputs = value;
	return in_port_arg < outputs.size() ? outputs[in_port_arg] : Variant();
}

Variant GraphCall::input(const GraphCompiledStep &in_step_arg, int in_port_arg) {
	const GraphCompiledInput &source = in_step_arg.inputs[in_port_arg];
	if (source.step < 0) {
		// The same reason as a stored constant: a step may change an array or dictionary it is given.
		return source.value.duplicate(true);
	}
	const GraphCompiledStep &from = get_step(source.step);
	// shortcut: a pure step is not cached, so a value read twice runs twice. Cache per call if
	// a graph shows it costs time.
	return from.kind->is_pure() ? _read_pure(from, source.port) : slots[from.slot + source.port];
}

void GraphCall::store(const GraphCompiledStep &in_step_arg, int in_port_arg, const Variant &in_value) {
	slots.write[in_step_arg.slot + in_port_arg] = in_value;
}

// shortcut: only the call's own random state is restored. A pure step that changes something outside
// the call, such as a const method that keeps its own state, runs once more. Fix if one shows up.
Variant GraphCall::peek(const GraphCompiledStep &in_step_arg, int in_port_arg) {
	RandomNumberGenerator &random = get_random();
	const uint64_t random_state = random.get_state();
	const bool was_failed = failed;
	// fail does nothing once a call has failed, so a failing read reports no error and stops no one.
	failed = true;
	const Variant value = input(in_step_arg, in_port_arg);
	failed = was_failed;
	random.set_state(random_state);
	return value;
}

void GraphCall::push(const GraphPending &in_frame_arg) {
	stack.push_back(in_frame_arg);
}

bool GraphCall::has_loop() const {
	for (const GraphPending &frame : stack) {
		if (frame.loop) {
			return true;
		}
	}
	return false;
}

// Drops the frames above the nearest loop. Its next resume ends it.
void GraphCall::stop_loop() {
	while (!stack.is_empty() && !stack[stack.size() - 1].loop) {
		stack.remove_at(stack.size() - 1);
	}
	if (!stack.is_empty()) {
		stack.write[stack.size() - 1].stopped = true;
	}
}

void GraphCall::finish(const GraphCompiledStep &in_step_arg, const Variant &in_value) {
	returned = true;
	if (!GraphSignatures::convert(function->signature.returns, in_value, result)) {
		fail(in_step_arg, vformat("cannot return a %s from a function that gives a %s.", Variant::get_type_name(in_value.get_type()), Variant::get_type_name(function->signature.returns)));
	}
}

void GraphCall::fail(const GraphCompiledStep &in_step_arg, const String &in_message) {
	if (failed) {
		return;
	}
	failed = true;
	failed_step = in_step_arg.id;
	GraphScriptLanguage::get_singleton()->report_error(vformat("Function '%s', step %d: %s", function->name, in_step_arg.id, in_message));
	GraphDebug::on_error();
}

void GraphCall::list_locals(List<String> *out_names, List<Variant> *out_values) const {
	if (function->start >= 0) {
		const int first = get_step(function->start).slot + 1;
		for (int i = 0; i < function->signature.arguments.size(); i++) {
			out_names->push_back(function->signature.arguments[i].name);
			out_values->push_back(slots[first + i]);
		}
	}
	for (const GraphTyped &local : function->signature.locals) {
		const HashMap<StringName, Variant>::ConstIterator found = locals.find(local.name);
		out_names->push_back(local.name);
		out_values->push_back(found ? found->value : Variant());
	}
}

Variant GraphCall::read_variable(const GraphCompiledStep &in_step_arg) {
	Variant value;
	instance->get(in_step_arg.parameters["name"], value);
	return value;
}

void GraphCall::write_variable(const GraphCompiledStep &in_step_arg, const Variant &in_value) {
	if (!instance->set(in_step_arg.parameters["name"], in_value)) {
		fail(in_step_arg, vformat("cannot store a %s in the variable '%s'.", Variant::get_type_name(in_value.get_type()), String(in_step_arg.parameters["name"])));
	}
}

Variant GraphCall::read_local(const GraphCompiledStep &in_step_arg) {
	const StringName name = in_step_arg.parameters["name"];
	const HashMap<StringName, Variant>::ConstIterator found = locals.find(name);
	if (!found) {
		fail(in_step_arg, vformat("the local '%s' has no value yet.", name));
		return Variant();
	}
	return found->value;
}

void GraphCall::write_local(const GraphCompiledStep &in_step_arg, const Variant &in_value) {
	const StringName name = in_step_arg.parameters["name"];
	const GraphTyped *declared = function->signature.find_local(name);
	Variant stored = in_value;
	if (declared && !GraphSignatures::convert(declared->type, in_value, stored)) {
		fail(in_step_arg, vformat("cannot store a %s in the local '%s', which holds a %s.", Variant::get_type_name(in_value.get_type()), name, Variant::get_type_name(declared->type)));
		return;
	}
	locals[name] = stored;
}
