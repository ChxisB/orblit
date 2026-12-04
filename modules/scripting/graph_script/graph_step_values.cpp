/**************************************************************************/
/*  graph_step_values.cpp                                                 */

#include "graph_step_values.h"

#include "graph_call.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/core_constants.h"
#include "core/object/class_registry.h"

namespace {

constexpr int VALUE = 0;

// A constant reader finds the value a constant step gives. It returns the problem, or an
// empty string.
using ConstantReader = String (*)(const Dictionary &in_parameters, Variant &out_value_arg);

String read_literal(const Dictionary &in_parameters, Variant &out_value_arg) {
	if (!in_parameters.has("value")) {
		return "the constant has no 'value' parameter.";
	}
	out_value_arg = in_parameters["value"];
	return String();
}

String read_type_constant(const Dictionary &in_parameters, Variant &out_value_arg) {
	const String type_name = in_parameters.get("type", "");
	const String name = in_parameters.get("name", "");
	const Variant::Type type = Variant::get_type_by_name(type_name);
	if (type == Variant::VARIANT_MAX) {
		return vformat("the type '%s' is not known.", type_name);
	}
	if (!Variant::has_constant(type, name)) {
		return vformat("%s has no constant named '%s'.", type_name, name);
	}
	out_value_arg = Variant::get_constant_value(type, name);
	return String();
}

struct MathConstant {
	const char *name;
	double value;
};

constexpr MathConstant MATH_CONSTANTS[] = {
	{ "pi", Math::PI },
	{ "tau", Math::TAU },
	{ "e", Math::E },
	{ "sqrt2", Math::SQRT2 },
	{ "inf", Math::INF },
	{ "nan", Math::NaN },
};

String read_math_constant(const Dictionary &in_parameters, Variant &out_value_arg) {
	const String name = in_parameters.get("name", "");
	for (const MathConstant &constant : MATH_CONSTANTS) {
		if (name == constant.name) {
			out_value_arg = constant.value;
			return String();
		}
	}
	return vformat("there is no math constant named '%s'. Use pi, tau, e, sqrt2, inf or nan.", name);
}

String read_global_constant(const Dictionary &in_parameters, Variant &out_value_arg) {
	const String name = in_parameters.get("name", "");
	if (!CoreConstants::is_global_constant(name)) {
		return vformat("there is no global constant named '%s'.", name);
	}
	out_value_arg = CoreConstants::get_global_constant_value(CoreConstants::get_global_constant_index(name));
	return String();
}

String read_class_constant_of(const StringName &in_class, const String &in_name_arg, Variant &out_value_arg) {
	if (!ClassRegistry::has_integer_constant(in_class, in_name_arg)) {
		return vformat("%s has no constant named '%s'.", in_class, in_name_arg);
	}
	out_value_arg = ClassRegistry::get_integer_constant(in_class, in_name_arg);
	return String();
}

String read_class_constant(const Dictionary &in_parameters, Variant &out_value_arg) {
	const String class_name = in_parameters.get("class", "");
	if (!ClassRegistry::class_exists(class_name)) {
		return vformat("the class '%s' is not known.", class_name);
	}
	return read_class_constant_of(class_name, in_parameters.get("name", ""), out_value_arg);
}

String read_singleton_constant(const Dictionary &in_parameters, Variant &out_value_arg) {
	const String singleton_name = in_parameters.get("singleton", "");
	// get_singleton_object prints an engine error for a name it does not know, and a half-edited
	// step reaches this with an empty name.
	const Engine *engine = Engine::get_singleton();
	const Object *singleton = engine->has_singleton(singleton_name) ? engine->get_singleton_object(singleton_name) : nullptr;
	if (!singleton) {
		return vformat("there is no singleton named '%s'.", singleton_name);
	}
	return read_class_constant_of(singleton->get_class_name(), in_parameters.get("name", ""), out_value_arg);
}

struct ConstantSource {
	const char *name;
	ConstantReader read;
};

// A list of cases is data.
constexpr ConstantSource CONSTANT_SOURCES[] = {
	{ "literal", read_literal },
	{ "type", read_type_constant },
	{ "math", read_math_constant },
	{ "global", read_global_constant },
	{ "class", read_class_constant },
	{ "singleton", read_singleton_constant },
};

// Reads the "type" parameter into the operation of the step. The problem is empty when it is fine.
String resolve_type(GraphCompiledStep &in_step_arg, const char *in_parameter) {
	const String type_name = in_step_arg.parameters.get(in_parameter, "");
	const Variant::Type type = Variant::get_type_by_name(type_name);
	if (type == Variant::VARIANT_MAX) {
		return vformat("the type '%s' is not known.", type_name);
	}
	in_step_arg.operation = type;
	return String();
}

} // namespace

namespace GraphStepValues {

// An array or dictionary is shared between copies of a variant. A step that changes one would change
// the constant for every later run, so each read gets its own.
Variant eval_stored(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return in_step_arg.values[0].duplicate(true);
}

Variant eval_make_array(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Array items;
	for (int i = 0; i < in_step_arg.inputs.size(); i++) {
		items.push_back(in_call.input(in_step_arg, i));
	}
	return items;
}

Variant eval_make_dictionary(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Dictionary entries;
	for (int i = 0; i + 1 < in_step_arg.inputs.size(); i += 2) {
		entries[in_call.input(in_step_arg, i)] = in_call.input(in_step_arg, i + 1);
	}
	return entries;
}

Variant eval_compose(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	LocalVector<Variant> arguments;
	LocalVector<const Variant *> pointers;
	arguments.reserve(in_step_arg.inputs.size());
	for (int i = 0; i < in_step_arg.inputs.size(); i++) {
		arguments.push_back(in_call.input(in_step_arg, i));
	}
	for (const Variant &argument : arguments) {
		pointers.push_back(&argument);
	}
	Variant made;
	Callable::CallError error;
	Variant::construct(Variant::Type(in_step_arg.operation), made, pointers.ptr(), pointers.size(), error);
	if (error.error != Callable::CallError::CALL_OK) {
		in_call.fail(in_step_arg, vformat("cannot build a %s from these arguments.", Variant::get_type_name(Variant::Type(in_step_arg.operation))));
	}
	return made;
}

Variant eval_decompose(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant value = in_call.input(in_step_arg, VALUE);
	if (value.get_type() != Variant::Type(in_step_arg.operation)) {
		in_call.fail(in_step_arg, vformat("needs a %s and got a %s.", Variant::get_type_name(Variant::Type(in_step_arg.operation)), Variant::get_type_name(value.get_type())));
		return Variant();
	}
	Array parts;
	for (const Variant &member : in_step_arg.values) {
		bool valid = true;
		parts.push_back(value.get_named(member, valid));
	}
	// One output gives its value. Several give an array.
	return parts.size() == 1 ? parts[0] : Variant(parts);
}

Variant eval_convert(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant value = in_call.input(in_step_arg, VALUE);
	const Variant *argument = &value;
	Variant converted;
	Callable::CallError error;
	Variant::construct(Variant::Type(in_step_arg.operation), converted, &argument, 1, error);
	if (error.error != Callable::CallError::CALL_OK) {
		in_call.fail(in_step_arg, vformat("cannot turn a %s into a %s.", Variant::get_type_name(value.get_type()), Variant::get_type_name(Variant::Type(in_step_arg.operation))));
	}
	return converted;
}

Variant eval_cast(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant value = in_call.input(in_step_arg, VALUE);
	const Object *object = value.get_type() == Variant::OBJECT ? value.get_validated_object() : nullptr;
	const bool fits = object && object->is_class(StringName(in_step_arg.values[0]));
	Array outputs;
	outputs.push_back(fits ? value : Variant(static_cast<Object *>(nullptr)));
	outputs.push_back(fits);
	return outputs;
}

String resolve_constant(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String source = in_step_arg.parameters.get("source", "literal");
	for (const ConstantSource &candidate : CONSTANT_SOURCES) {
		if (source == candidate.name) {
			Variant value;
			const String problem = candidate.read(in_step_arg.parameters, value);
			in_step_arg.values.push_back(value);
			return problem;
		}
	}
	return vformat("the source '%s' is not known. Use literal, type, math, global, class or singleton.", source);
}

String resolve_compose(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = resolve_type(in_step_arg, "type");
	if (!problem.is_empty()) {
		return problem;
	}
	const Variant::Type type = Variant::Type(in_step_arg.operation);
	const int count = GraphStepKinds::get_pin_count(*in_step_arg.kind, in_step_arg.parameters);
	for (int i = 0; i < Variant::get_constructor_count(type); i++) {
		if (Variant::get_constructor_argument_count(type, i) == count) {
			return String();
		}
	}
	return vformat("%s has no constructor with %d arguments.", Variant::get_type_name(type), count);
}

String resolve_decompose(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = resolve_type(in_step_arg, "type");
	if (!problem.is_empty()) {
		return problem;
	}
	const Variant::Type type = Variant::Type(in_step_arg.operation);
	List<StringName> members;
	Variant::get_member_list(type, &members);
	const int count = GraphStepKinds::get_pin_count(*in_step_arg.kind, in_step_arg.parameters);
	if (count > members.size()) {
		return vformat("%s has %d members and the step reads %d.", Variant::get_type_name(type), members.size(), count);
	}
	for (const StringName &member : members) {
		if (in_step_arg.values.size() < count) {
			in_step_arg.values.push_back(member);
		}
	}
	return String();
}

String resolve_convert(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	return resolve_type(in_step_arg, "to");
}

String resolve_cast(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String class_name = in_step_arg.parameters.get("class", "");
	if (!ClassRegistry::class_exists(class_name)) {
		return vformat("the class '%s' is not known.", class_name);
	}
	in_step_arg.values.push_back(StringName(class_name));
	return String();
}

} // namespace GraphStepValues
