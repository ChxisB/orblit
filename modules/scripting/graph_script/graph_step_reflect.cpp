/**************************************************************************/
/*  graph_step_reflect.cpp                                                */

#include "graph_step_reflect.h"

#include "graph_call.h"
#include "graph_signature.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

namespace {

// These numbers follow the port lists in graph_step_kinds.cpp and the ports the derive
// functions add.
constexpr int THEN = 0;
constexpr int RESULT = 1;
constexpr int SET_TARGET = 1;
constexpr int SET_VALUE = 2;
constexpr int EMIT_FIRST_ARGUMENT = 1;
constexpr int EMIT_ON_TARGET = 1;
constexpr int EMIT_ON_FIRST_ARGUMENT = 2;
constexpr int CONNECT_TARGET = 1;
constexpr int NEW_OBJECT = 1;
constexpr int FREE_OBJECT = 1;

// What a resolve function keeps in the values of a call step.
constexpr int NAME = 0;
constexpr int OWNER = 1;
constexpr int IS_STATIC = 2;

struct Member {
	StringName owner;
	StringName name;
};

// A text parameter, or an empty string when it is missing or not text.
String text_of(const Dictionary &in_parameters, const char *in_key) {
	const Variant value = in_parameters.get(in_key, Variant());
	const bool is_text = value.get_type() == Variant::STRING || value.get_type() == Variant::STRING_NAME;
	return is_text ? String(value) : String();
}

String read_text(const Dictionary &in_parameters, const char *in_key, StringName &out_text) {
	out_text = text_of(in_parameters, in_key);
	return out_text.is_empty() ? vformat("the step needs a '%s' parameter.", in_key) : String();
}

String read_class(const Dictionary &in_parameters, StringName &out_class) {
	const String problem = read_text(in_parameters, "class", out_class);
	return !problem.is_empty() || ClassRegistry::class_exists(out_class) ? problem : vformat("there is no class named '%s'.", out_class);
}

String read_class_member(const Dictionary &in_parameters, const char *in_key, Member &out_member) {
	const String problem = read_class(in_parameters, out_member.owner);
	return problem.is_empty() ? read_text(in_parameters, in_key, out_member.name) : problem;
}

String find_class_method(const Dictionary &in_parameters, Member &out_member, MethodInfo &out_info_arg) {
	const String problem = read_class_member(in_parameters, "method", out_member);
	if (!problem.is_empty()) {
		return problem;
	}
	return ClassRegistry::get_method_info(out_member.owner, out_member.name, &out_info_arg) ? String() : vformat("the class '%s' has no method named '%s'.", out_member.owner, out_member.name);
}

String find_builtin_method(const Dictionary &in_parameters, Variant::Type &out_type_arg, MethodInfo &out_info_arg) {
	StringName type_name;
	StringName method;
	String problem = read_text(in_parameters, "type", type_name);
	if (problem.is_empty()) {
		problem = read_text(in_parameters, "method", method);
	}
	if (!problem.is_empty()) {
		return problem;
	}
	out_type_arg = Variant::get_type_by_name(type_name);
	if (out_type_arg == Variant::VARIANT_MAX || !Variant::has_builtin_method(out_type_arg, method)) {
		return vformat("the type '%s' has no method named '%s'.", type_name, method);
	}
	out_info_arg = Variant::get_builtin_method_info(out_type_arg, method);
	return String();
}

String find_utility_function(const Dictionary &in_parameters, MethodInfo &out_info_arg) {
	StringName function;
	const String problem = read_text(in_parameters, "function", function);
	if (!problem.is_empty()) {
		return problem;
	}
	if (!Variant::has_utility_function(function)) {
		return vformat("there is no utility function named '%s'.", function);
	}
	out_info_arg = Variant::get_utility_function_info(function);
	return String();
}

String find_property(const Dictionary &in_parameters, Member &out_member, PropertyInfo &out_info_arg) {
	const String problem = read_class_member(in_parameters, "property", out_member);
	if (!problem.is_empty()) {
		return problem;
	}
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(out_member.owner, &properties);
	const String wanted = out_member.name;
	for (const PropertyInfo &property : properties) {
		if (property.name == wanted) {
			out_info_arg = property;
			return String();
		}
	}
	return vformat("the class '%s' has no property named '%s'.", out_member.owner, out_member.name);
}

// An argument with a default may stay unwired. Its value then is the default.
void add_arguments(const MethodInfo &in_info, Vector<GraphPort> &out_inputs) {
	const int required = in_info.arguments.size() - in_info.default_arguments.size();
	for (int i = 0; i < in_info.arguments.size(); i++) {
		GraphPort port;
		port.name = in_info.arguments[i].name;
		port.type = in_info.arguments[i].type;
		// The name of an argument may be a parameter the step has, and a release build gives
		// arguments other names, so the value of an unwired argument goes by its position.
		port.parameter = vformat("argument_%d", i);
		port.optional = i >= required;
		if (port.optional) {
			port.fallback = in_info.default_arguments[i - required];
		}
		out_inputs.push_back(port);
	}
}

void add_signature(const MethodInfo &in_info, GraphDerivedPorts &out_ports) {
	add_arguments(in_info, out_ports.inputs);
	if (GraphStepReflect::returns_value(in_info)) {
		out_ports.outputs.push_back({ "result", GraphPortSort::DATA, in_info.return_val.type });
	}
}

// A release build does not list virtual methods, so the entry that offers a step for one keeps
// its arguments. The ports then do not depend on the build. Every argument may stay unwired,
// because the engine's own virtual method has no body to read them.
String derive_virtual_arguments(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Vector<GraphTyped> arguments;
	const String problem = GraphSignatures::parse_typed_list(in_parameters["arguments"], arguments);
	if (!problem.is_empty()) {
		return "arguments: " + problem;
	}
	for (int i = 0; i < arguments.size(); i++) {
		GraphPort port;
		port.name = String(arguments[i].name);
		port.type = arguments[i].type;
		port.parameter = vformat("argument_%d", i);
		port.optional = true;
		port.fallback = GraphSignatures::make_default(arguments[i].type);
		out_ports.inputs.push_back(port);
	}
	return String();
}

// A value type is copied into the step, so a method that changes it would change nothing the
// graph can see. These types share their data between copies.
bool shares_data(Variant::Type in_type_arg) {
	return in_type_arg == Variant::ARRAY || in_type_arg == Variant::DICTIONARY || (in_type_arg >= Variant::PACKED_BYTE_ARRAY && in_type_arg <= Variant::PACKED_VECTOR4_ARRAY);
}

// A query step runs each time something reads its output, so it must not change anything.
String check_shape(const GraphCompiledStep &in_step_arg, const MethodInfo &in_info, bool in_checks_const) {
	if (GraphStepKinds::get_pin_count(*in_step_arg.kind, in_step_arg.parameters) > 0 && !(in_info.flags & METHOD_FLAG_VARARG)) {
		return vformat("'%s' takes a fixed number of arguments, so the step cannot have extra ones.", in_info.name);
	}
	if (!in_step_arg.kind->is_pure()) {
		return String();
	}
	if (!GraphStepReflect::returns_value(in_info)) {
		return vformat("a query step needs a method that gives a value, and '%s' gives none.", in_info.name);
	}
	if (in_checks_const && !(in_info.flags & (METHOD_FLAG_CONST | METHOD_FLAG_STATIC))) {
		return vformat("a query step may run more than once, so '%s' must not change anything.", in_info.name);
	}
	return String();
}

// Keeps the name of what to call, then its owner, and the port where the arguments begin.
void keep_call(GraphCompiledStep &in_step_arg, const StringName &in_name_arg, const Variant &in_owner, int in_first_argument) {
	in_step_arg.values.push_back(in_name_arg);
	in_step_arg.values.push_back(in_owner);
	in_step_arg.operation = in_first_argument;
}

Object *live_object(GraphCall &in_call, const GraphCompiledStep &in_step_arg, const Variant &in_value) {
	Object *object = in_value.get_validated_object();
	if (!object) {
		in_call.fail(in_step_arg, "needs an object that exists.");
	}
	return object;
}

// The values on the argument ports of one call, as the array of pointers a call needs.
class Invocation {
	GraphCall &call;
	const GraphCompiledStep &step;
	LocalVector<Variant> values;
	LocalVector<const Variant *> pointers;

public:
	Callable::CallError error;

	Invocation(GraphCall &in_call, const GraphCompiledStep &in_step_arg, int in_first_argument) :
			call(in_call), step(in_step_arg) {
		for (int port = in_first_argument; port < in_step_arg.inputs.size(); port++) {
			values.push_back(in_call.input(in_step_arg, port));
		}
		for (const Variant &value : values) {
			pointers.push_back(&value);
		}
	}

	Invocation(const Invocation &) = delete;

	const Variant **arguments() { return pointers.ptr(); }
	int count() const { return values.size(); }

	// Fails the call when the engine says it did not work.
	void report(Object *in_base) {
		if (error.error == Callable::CallError::CALL_OK) {
			return;
		}
		const StringName name = step.values[NAME];
		call.fail(step, in_base ? Variant::get_call_error_text(in_base, name, arguments(), count(), error) : Variant::get_call_error_text(name, arguments(), count(), error));
	}
};

// A flow step keeps the result of its call on the port after "then", when it has one.
int keep_result(GraphCall &in_call, const GraphCompiledStep &in_step_arg, const Variant &in_result) {
	if (in_step_arg.next.size() > 1) {
		in_call.store(in_step_arg, RESULT, in_result);
	}
	return THEN;
}

int run_with_result(GraphEvalFn in_call_it, GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return keep_result(in_call, in_step_arg, in_call_it(in_call, in_step_arg));
}

// The callee gave its value with the "completed" signal, as the only argument.
int resume_call_result(GraphCall &in_call, GraphPending &in_frame_arg) {
	const Array heard = in_frame_arg.container;
	in_frame_arg.done = true;
	return keep_result(in_call, in_call.get_step(in_frame_arg.step), heard.is_empty() ? Variant() : heard[0]);
}

Variant call_static(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const MethodBind *method = ClassRegistry::get_method(in_step_arg.values[OWNER], in_step_arg.values[NAME]);
	RETURN_VALUE_IF_NULL(method, Variant());
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	// A static method has no object to call it on.
	const Variant result = method->call(nullptr, invocation.arguments(), invocation.count(), invocation.error);
	invocation.report(nullptr);
	return result;
}

// The method the engine gave the class of the owner, called without going through the script, so
// a function of the same name does not answer. A virtual method has no body to call, and the
// result is then empty.
Variant call_parent(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *owner = in_call.get_owner();
	const StringName owner_class = in_step_arg.values[OWNER];
	if (!owner || !owner->is_class(owner_class)) {
		in_call.fail(in_step_arg, vformat("the owner is not a '%s'.", owner_class));
		return Variant();
	}
	const MethodBind *method = ClassRegistry::get_method(owner_class, in_step_arg.values[NAME]);
	if (!method) {
		return Variant();
	}
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	const Variant result = method->call(owner, invocation.arguments(), invocation.count(), invocation.error);
	invocation.report(owner);
	return result;
}

// A function of this script or of another one. The target is the owner when nothing is wired.
Variant call_function(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = GraphStepReflect::read_target(in_call, in_step_arg, in_step_arg.operation - 1);
	if (!target) {
		return Variant();
	}
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	const Variant result = target->callp(in_step_arg.values[NAME], invocation.arguments(), invocation.count(), invocation.error);
	invocation.report(target);
	return result;
}

int emit_from(GraphCall &in_call, const GraphCompiledStep &in_step_arg, Object *in_emitter, int in_first_argument) {
	const StringName signal = in_step_arg.parameters["signal"];
	if (!in_emitter->has_signal(signal)) {
		in_call.fail(in_step_arg, vformat("the object has no signal named '%s'.", signal));
		return GraphFlow::END;
	}
	Invocation invocation(in_call, in_step_arg, in_first_argument);
	// The return value says only that nothing listens, which is no fault.
	in_emitter->emit_signalp(signal, invocation.arguments(), invocation.count());
	return THEN;
}

bool is_engine_singleton(const Object *in_object) {
	List<Engine::Singleton> singletons;
	Engine::get_singleton()->get_singletons(&singletons);
	for (const Engine::Singleton &singleton : singletons) {
		if (singleton.ptr == in_object) {
			return true;
		}
	}
	return false;
}

// The object a step that names a class acts on. The class of an engine singleton, such as Input, means the singleton
// when nothing is wired, unless the owner is of that class itself.
Object *read_member_target(GraphCall &in_call, const GraphCompiledStep &in_step_arg, int in_port_arg, const StringName &in_class) {
	const GraphCompiledInput &source = in_step_arg.inputs[in_port_arg];
	const bool is_open = source.step < 0 && source.value.get_type() == Variant::NIL;
	const Object *owner = in_call.get_owner();
	if (is_open && Engine::get_singleton()->has_singleton(in_class) && !(owner && owner->is_class(in_class))) {
		return live_object(in_call, in_step_arg, Engine::get_singleton()->get_singleton_object(in_class));
	}
	return GraphStepReflect::read_target(in_call, in_step_arg, in_port_arg);
}

String free_problem(const Object *in_object, const Object *in_owner) {
	if (in_object->is_ref_counted()) {
		return "cannot free an object that counts its references. It frees itself.";
	}
	if (in_object == Stage::get_singleton() || is_engine_singleton(in_object)) {
		return "cannot free the stage or an engine singleton.";
	}
	if (in_object == in_owner && !Object::cast_to<Entity>(in_owner)) {
		return "the owner of the script is not an entity, so it cannot free itself.";
	}
	return String();
}

} // namespace

namespace GraphStepReflect {

Object *read_target(GraphCall &in_call, const GraphCompiledStep &in_step_arg, int in_port_arg) {
	const Variant target = in_call.input(in_step_arg, in_port_arg);
	// Only a pin with no wire means the owner. A wire that carries nothing is a fault, or an unset
	// variable would make the step act on the owner.
	const bool wired = in_step_arg.inputs[in_port_arg].step >= 0;
	return target.get_type() == Variant::NIL && !wired ? in_call.get_owner() : live_object(in_call, in_step_arg, target);
}

bool returns_value(const MethodInfo &in_info) {
	return in_info.return_val.type != Variant::NIL || (in_info.return_val.usage & PROPERTY_USAGE_NIL_IS_VARIANT);
}

String derive_method(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Member member;
	MethodInfo info;
	const String problem = find_class_method(in_parameters, member, info);
	if (problem.is_empty()) {
		add_signature(info, out_ports);
	}
	return problem;
}

String derive_static(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Member member;
	MethodInfo info;
	String problem = find_class_method(in_parameters, member, info);
	if (problem.is_empty() && !(info.flags & METHOD_FLAG_STATIC)) {
		problem = vformat("the method '%s' is not static.", info.name);
	}
	if (problem.is_empty()) {
		add_signature(info, out_ports);
	}
	return problem;
}

String derive_parent(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	if (!in_parameters.has("arguments")) {
		return derive_method(in_parameters, out_ports);
	}
	Member member;
	const String problem = read_class_member(in_parameters, "method", member);
	return problem.is_empty() ? derive_virtual_arguments(in_parameters, out_ports) : problem;
}

String derive_builtin(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Variant::Type type = Variant::NIL;
	MethodInfo info;
	const String problem = find_builtin_method(in_parameters, type, info);
	if (!problem.is_empty()) {
		return problem;
	}
	if (!(info.flags & METHOD_FLAG_STATIC)) {
		out_ports.inputs.push_back({ "target", GraphPortSort::DATA, type, "target" });
	}
	add_signature(info, out_ports);
	return String();
}

String derive_utility(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	MethodInfo info;
	const String problem = find_utility_function(in_parameters, info);
	if (problem.is_empty()) {
		add_signature(info, out_ports);
	}
	return problem;
}

String derive_get_property(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Member member;
	PropertyInfo info;
	const String problem = find_property(in_parameters, member, info);
	if (problem.is_empty()) {
		out_ports.outputs.push_back({ "value", GraphPortSort::DATA, info.type });
	}
	return problem;
}

String derive_set_property(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Member member;
	PropertyInfo info;
	String problem = find_property(in_parameters, member, info);
	if (problem.is_empty() && ClassRegistry::get_property_setter(member.owner, member.name).is_empty()) {
		problem = vformat("the property '%s' cannot be set.", member.name);
	}
	if (problem.is_empty()) {
		out_ports.inputs.push_back({ "value", GraphPortSort::DATA, info.type, "value" });
	}
	return problem;
}

String derive_emit_on(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	Member member;
	const String problem = read_class_member(in_parameters, "signal", member);
	if (!problem.is_empty()) {
		return problem;
	}
	MethodInfo info;
	if (!ClassRegistry::get_signal(member.owner, member.name, &info)) {
		return vformat("the class '%s' has no signal named '%s'.", member.owner, member.name);
	}
	add_arguments(info, out_ports.inputs);
	return String();
}

String derive_new(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	StringName class_name;
	String problem = read_class(in_parameters, class_name);
	if (problem.is_empty() && !ClassRegistry::can_instantiate(class_name)) {
		problem = vformat("the class '%s' cannot be made.", class_name);
	}
	if (problem.is_empty()) {
		out_ports.outputs.push_back({ "object", GraphPortSort::DATA, Variant::OBJECT });
	}
	return problem;
}

String resolve_method(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	Member member;
	MethodInfo info;
	String problem = find_class_method(in_step_arg.parameters, member, info);
	if (problem.is_empty()) {
		problem = check_shape(in_step_arg, info, true);
	}
	if (problem.is_empty()) {
		keep_call(in_step_arg, member.name, member.owner, in_step_arg.kind->inputs.count);
	}
	return problem;
}

String resolve_static(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	Member member;
	MethodInfo info;
	String problem = find_class_method(in_step_arg.parameters, member, info);
	if (problem.is_empty()) {
		problem = check_shape(in_step_arg, info, false);
	}
	if (problem.is_empty()) {
		keep_call(in_step_arg, member.name, member.owner, in_step_arg.kind->inputs.count);
	}
	return problem;
}

String resolve_parent(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	Member member;
	const String problem = read_class_member(in_step_arg.parameters, "method", member);
	if (problem.is_empty()) {
		keep_call(in_step_arg, member.name, member.owner, in_step_arg.kind->inputs.count);
	}
	return problem;
}

String resolve_builtin(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	Variant::Type type = Variant::NIL;
	MethodInfo info;
	String problem = find_builtin_method(in_step_arg.parameters, type, info);
	if (problem.is_empty()) {
		problem = check_shape(in_step_arg, info, true);
	}
	const bool is_static = info.flags & METHOD_FLAG_STATIC;
	// A call step hands its target on by value, so only a type that shares its data can be changed.
	if (problem.is_empty() && !in_step_arg.kind->is_pure() && !(info.flags & (METHOD_FLAG_CONST | METHOD_FLAG_STATIC)) && !shares_data(type)) {
		problem = vformat("'%s' changes its target, and a %s is copied into the step. Use a method that gives a new value.", info.name, Variant::get_type_name(type));
	}
	if (problem.is_empty()) {
		keep_call(in_step_arg, info.name, int(type), in_step_arg.kind->inputs.count + (is_static ? 0 : 1));
		in_step_arg.values.push_back(is_static);
	}
	return problem;
}

String resolve_utility(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	MethodInfo info;
	String problem = find_utility_function(in_step_arg.parameters, info);
	if (problem.is_empty()) {
		problem = check_shape(in_step_arg, info, false);
	}
	if (problem.is_empty()) {
		keep_call(in_step_arg, info.name, Variant(), in_step_arg.kind->inputs.count);
	}
	return problem;
}

String resolve_emit(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	StringName signal;
	return read_text(in_step_arg.parameters, "signal", signal);
}

String resolve_connect(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	StringName signal;
	StringName method;
	const String problem = read_text(in_step_arg.parameters, "signal", signal);
	return problem.is_empty() ? read_text(in_step_arg.parameters, "method", method) : problem;
}

String resolve_call_function(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	StringName function;
	String problem = read_text(in_step_arg.parameters, "function", function);
	if (problem.is_empty() && in_step_arg.parameters.get("wait", false).get_type() != Variant::BOOL) {
		problem = "the 'wait' parameter must be true or false.";
	}
	if (problem.is_empty()) {
		// shortcut: the callee is looked up when the step runs, because it may be in another script.
		// Check a call to this script's own functions at compile time when that costs someone a run.
		keep_call(in_step_arg, function, Variant(), in_step_arg.kind->inputs.count);
	}
	return problem;
}

Variant eval_call_method(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = read_member_target(in_call, in_step_arg, in_step_arg.operation - 1, in_step_arg.values[OWNER]);
	if (!target) {
		return Variant();
	}
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	const StringName name = in_step_arg.values[NAME];
	const Variant result = target->callp(name, invocation.arguments(), invocation.count(), invocation.error);
	invocation.report(target);
	return result;
}

Variant eval_call_builtin(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	const StringName name = in_step_arg.values[NAME];
	const Variant::Type type = Variant::Type(int(in_step_arg.values[OWNER]));
	Variant result;
	if (in_step_arg.values[IS_STATIC]) {
		Variant::call_static(type, name, invocation.arguments(), invocation.count(), result, invocation.error);
	} else {
		Variant target = in_call.input(in_step_arg, in_step_arg.operation - 1);
		target.callp(name, invocation.arguments(), invocation.count(), result, invocation.error);
	}
	invocation.report(nullptr);
	return result;
}

Variant eval_call_utility(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Invocation invocation(in_call, in_step_arg, in_step_arg.operation);
	Variant result;
	Variant::call_utility_function(in_step_arg.values[NAME], &result, invocation.arguments(), invocation.count(), invocation.error);
	invocation.report(nullptr);
	return result;
}

Variant eval_get_property(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = read_member_target(in_call, in_step_arg, 0, in_step_arg.parameters["class"]);
	if (!target) {
		return Variant();
	}
	const StringName property = in_step_arg.parameters["property"];
	bool valid = false;
	const Variant value = target->get(property, &valid);
	if (!valid) {
		in_call.fail(in_step_arg, vformat("the object has no property named '%s'.", property));
	}
	return value;
}

int run_call_method(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return run_with_result(eval_call_method, in_call, in_step_arg);
}

int run_call_static(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return run_with_result(call_static, in_call, in_step_arg);
}

int run_call_parent(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return run_with_result(call_parent, in_call, in_step_arg);
}

int run_call_builtin(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return run_with_result(eval_call_builtin, in_call, in_step_arg);
}

int run_call_utility(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return run_with_result(eval_call_utility, in_call, in_step_arg);
}

// A step marked to wait carries on when the function it called has finished. A function that
// does not wait has finished already, so the step carries on at once.
int run_call_function(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant result = call_function(in_call, in_step_arg);
	const Ref<GraphCall> callee = result;
	if (callee.is_null() || !callee->is_waiting() || !bool(in_step_arg.parameters.get("wait", false))) {
		return keep_result(in_call, in_step_arg, result);
	}
	GraphPending frame;
	frame.step = in_step_arg.index;
	frame.resume = resume_call_result;
	in_call.wait_for(callee.ptr(), CACHED_NAME("completed"), frame);
	return GraphFlow::END;
}

int run_set_property(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = read_member_target(in_call, in_step_arg, SET_TARGET, in_step_arg.parameters["class"]);
	if (!target) {
		return GraphFlow::END;
	}
	const StringName property = in_step_arg.parameters["property"];
	bool valid = false;
	target->set(property, in_call.input(in_step_arg, SET_VALUE), &valid);
	if (!valid) {
		in_call.fail(in_step_arg, vformat("the object has no property named '%s'.", property));
		return GraphFlow::END;
	}
	return THEN;
}

int run_new(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *made = ClassRegistry::instantiate(StringName(in_step_arg.parameters["class"]));
	if (!made) {
		in_call.fail(in_step_arg, "could not make an object of that class.");
		return GraphFlow::END;
	}
	in_call.store(in_step_arg, NEW_OBJECT, made);
	return THEN;
}

int run_free(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *object = live_object(in_call, in_step_arg, in_call.input(in_step_arg, FREE_OBJECT));
	if (!object) {
		return GraphFlow::END;
	}
	const String problem = free_problem(object, in_call.get_owner());
	if (!problem.is_empty()) {
		in_call.fail(in_step_arg, problem);
		return GraphFlow::END;
	}
	// An entity may be in the middle of a frame, so the stage deletes it at the end of one.
	if (Entity *entity = Object::cast_to<Entity>(object)) {
		entity->queue_destroy();
	} else {
		heap_delete(object);
	}
	return THEN;
}

int run_emit(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return emit_from(in_call, in_step_arg, in_call.get_owner(), EMIT_FIRST_ARGUMENT);
}

int run_emit_on(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = read_member_target(in_call, in_step_arg, EMIT_ON_TARGET, in_step_arg.parameters["class"]);
	return target ? emit_from(in_call, in_step_arg, target, EMIT_ON_FIRST_ARGUMENT) : GraphFlow::END;
}

int run_connect(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Object *target = read_target(in_call, in_step_arg, CONNECT_TARGET);
	if (!target) {
		return GraphFlow::END;
	}
	Object *owner = in_call.get_owner();
	const StringName signal = in_step_arg.parameters["signal"];
	const StringName method = in_step_arg.parameters["method"];
	if (!target->has_signal(signal)) {
		in_call.fail(in_step_arg, vformat("the object has no signal named '%s'.", signal));
		return GraphFlow::END;
	}
	if (!owner->has_method(method)) {
		in_call.fail(in_step_arg, vformat("the owner of the script has no method named '%s'.", method));
		return GraphFlow::END;
	}
	const Callable callable(owner, method);
	if (!target->is_connected(signal, callable)) {
		target->connect(signal, callable);
	}
	return THEN;
}

} // namespace GraphStepReflect
