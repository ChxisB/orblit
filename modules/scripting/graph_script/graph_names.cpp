/**************************************************************************/
/*  graph_names.cpp                                                       */

#include "graph_names.h"

#include "graph_script.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/local_vector.h"
#include "core/object/class_registry.h"

namespace {

// In the order of GraphNameSource.
constexpr const char *SOURCE_NAMES[] = { "input_action", "autoload", "group", "singleton", "class", "method", "property", "signal", "function", "variable", "local", "file" };
static_assert(sizeof(SOURCE_NAMES) / sizeof(SOURCE_NAMES[0]) == size_t(GraphNameSource::RESOURCE_PATH) + 1);

// InputMap suggests an action at this similarity or more, so a graph does the same.
constexpr float CLOSE_ENOUGH = 0.4f;

constexpr const char *ACTION_PREFIX = "input/";

PackedStringArray sorted(Vector<String> in_names) {
	in_names.sort();
	PackedStringArray unique;
	for (const String &name : in_names) {
		if (unique.is_empty() || unique[unique.size() - 1] != name) {
			unique.push_back(name);
		}
	}
	return unique;
}

// The project and the built-in ui_ actions are both settings, so this lists them together, as
// InputMap does when it loads them.
Vector<String> action_names() {
	List<PropertyInfo> properties;
	ProjectSettings::get_singleton()->get_property_list(&properties);
	Vector<String> names;
	for (const PropertyInfo &info : properties) {
		if (info.name.begins_with(ACTION_PREFIX)) {
			names.push_back(info.name.substr(strlen(ACTION_PREFIX)));
		}
	}
	return names;
}

Vector<String> autoload_names() {
	Vector<String> names;
	for (const KeyValue<StringName, ProjectSettings::AutoloadInfo> &autoload : ProjectSettings::get_singleton()->get_autoload_list()) {
		names.push_back(autoload.key);
	}
	return names;
}

Vector<String> group_names() {
	Vector<String> names;
	for (const KeyValue<StringName, String> &group : ProjectSettings::get_singleton()->get_global_groups_list()) {
		names.push_back(group.key);
	}
	return names;
}

Vector<String> singleton_names() {
	List<Engine::Singleton> singletons;
	Engine::get_singleton()->get_singletons(&singletons);
	Vector<String> names;
	for (const Engine::Singleton &singleton : singletons) {
		names.push_back(singleton.name);
	}
	return names;
}

Vector<String> class_names() {
	LocalVector<StringName> classes;
	ClassRegistry::get_class_list(classes);
	Vector<String> names;
	for (const StringName &name : classes) {
		names.push_back(name);
	}
	return names;
}

Vector<String> names_of(const List<MethodInfo> &in_members) {
	Vector<String> names;
	for (const MethodInfo &member : in_members) {
		names.push_back(member.name);
	}
	return names;
}

Vector<String> method_names(const StringName &in_class) {
	List<MethodInfo> methods;
	ClassRegistry::get_method_list(in_class, &methods);
	return names_of(methods);
}

Vector<String> signal_names(const StringName &in_class) {
	List<MethodInfo> signals;
	ClassRegistry::get_signal_list(in_class, &signals);
	return names_of(signals);
}

Vector<String> property_names(const StringName &in_class) {
	List<PropertyInfo> properties;
	ClassRegistry::get_property_list(in_class, &properties);
	Vector<String> names;
	for (const PropertyInfo &info : properties) {
		// Categories and groups head the inspector's sections and hold no value.
		if (!(info.usage & (PROPERTY_USAGE_CATEGORY | PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP))) {
			names.push_back(info.name);
		}
	}
	return names;
}

Vector<String> member_names(GraphNameSource in_source, const StringName &in_class) {
	if (!ClassRegistry::class_exists(in_class)) {
		return Vector<String>();
	}
	if (in_source == GraphNameSource::METHOD) {
		return method_names(in_class);
	}
	return in_source == GraphNameSource::PROPERTY ? property_names(in_class) : signal_names(in_class);
}

Vector<String> function_names(const GraphScript &in_script) {
	Vector<String> names;
	for (const GraphFunction &function : in_script.get_declared_functions()) {
		names.push_back(function.get_name());
	}
	return names;
}

Vector<String> variable_names(const GraphScript &in_script) {
	Vector<String> names;
	for (const GraphVariable &variable : in_script.get_declared_variables()) {
		names.push_back(variable.name);
	}
	return names;
}

Vector<String> local_names(const GraphScript &in_script, const String &in_function) {
	const GraphCompiledFunction *compiled = in_script.get_compiled(in_function);
	Vector<String> names;
	if (!compiled) {
		return names;
	}
	for (const GraphTyped &local : compiled->signature.locals) {
		names.push_back(local.name);
	}
	return names;
}

bool names_class(const GraphStepKind &in_kind) {
	return GraphStepKinds::find_named(in_kind, "class") != nullptr;
}

// The class whose members a step names. A step with a class parameter cannot compile without a
// class, so an empty one lists nothing. A step without one acts on the owner of the script.
StringName member_class(const GraphScript &in_script, const GraphStepKind &in_kind, const Dictionary &in_parameters) {
	if (names_class(in_kind)) {
		return String(in_parameters.get("class", String()));
	}
	return in_script.get_base_type() == StringName() ? StringName("Object") : in_script.get_base_type();
}

// The input named "target", or -1 for a step with none.
int find_target_port(const GraphStepKind &in_kind, const Dictionary &in_parameters) {
	for (int i = 0; i < GraphStepKinds::get_port_count(in_kind, in_parameters, GraphPinSide::INPUT); i++) {
		if (GraphStepKinds::get_port(in_kind, in_parameters, GraphPinSide::INPUT, i).name == "target") {
			return i;
		}
	}
	return -1;
}

// The owner of the script has its own signals as well as those of its base type. A step that acts
// on another object lists none, because the type of that object is only known when it runs.
Vector<String> signal_names_of(const GraphScript &in_script, const GraphFunction &in_function, const GraphStep &in_step_arg, const GraphStepKind &in_kind) {
	if (names_class(in_kind)) {
		return member_names(GraphNameSource::SIGNAL, member_class(in_script, in_kind, in_step_arg.parameters));
	}
	if (!in_function.acts_on_owner(in_step_arg, find_target_port(in_kind, in_step_arg.parameters))) {
		return Vector<String>();
	}
	Vector<String> names = member_names(GraphNameSource::SIGNAL, member_class(in_script, in_kind, in_step_arg.parameters));
	for (const GraphSignal &signal : in_script.get_declared_signals()) {
		names.push_back(signal.name);
	}
	return names;
}

} // namespace

const char *GraphNames::get_source_name(GraphNameSource in_source) {
	return SOURCE_NAMES[int(in_source)];
}

PackedStringArray GraphNames::get_names(GraphNameSource in_source, const StringName &in_class) {
	switch (in_source) {
		case GraphNameSource::INPUT_ACTION:
			return sorted(action_names());
		case GraphNameSource::AUTOLOAD:
			return sorted(autoload_names());
		case GraphNameSource::GROUP:
			return sorted(group_names());
		case GraphNameSource::SINGLETON:
			return sorted(singleton_names());
		case GraphNameSource::CLASS:
			return sorted(class_names());
		case GraphNameSource::METHOD:
		case GraphNameSource::PROPERTY:
		case GraphNameSource::SIGNAL:
			return sorted(member_names(in_source, in_class));
		case GraphNameSource::FUNCTION:
		case GraphNameSource::VARIABLE:
		case GraphNameSource::LOCAL:
		case GraphNameSource::RESOURCE_PATH:
			return PackedStringArray();
	}
	return PackedStringArray();
}

PackedStringArray GraphNames::get_parameter_names(const GraphScript &in_script, const String &in_function, int in_step_arg, const String &in_parameter) {
	const GraphFunction *function = in_script.get_function(in_function);
	const GraphStep *step = function ? function->get_step(in_step_arg) : nullptr;
	const GraphStepKind *kind = step ? GraphStepKinds::find(step->kind) : nullptr;
	const GraphNamedParameter *named = kind ? GraphStepKinds::find_named(*kind, in_parameter) : nullptr;
	if (!named) {
		return PackedStringArray();
	}
	switch (named->source) {
		case GraphNameSource::FUNCTION:
			return sorted(function_names(in_script));
		case GraphNameSource::VARIABLE:
			return sorted(variable_names(in_script));
		case GraphNameSource::LOCAL:
			return sorted(local_names(in_script, in_function));
		case GraphNameSource::SIGNAL:
			return sorted(signal_names_of(in_script, *function, *step, *kind));
		default:
			return get_names(named->source, member_class(in_script, *kind, step->parameters));
	}
}

String GraphNames::find_closest(const String &in_name_arg, const PackedStringArray &in_names) {
	String closest;
	float best = 0.0f;
	for (const String &name : in_names) {
		const float similarity = in_name_arg.similarity(name);
		if (similarity >= CLOSE_ENOUGH && similarity > best) {
			closest = name;
			best = similarity;
		}
	}
	return closest;
}

String GraphNames::with_closest(const String &in_text, const String &in_name_arg, const PackedStringArray &in_names) {
	const String closest = find_closest(in_name_arg, in_names);
	return closest.is_empty() ? in_text : in_text + vformat(" Did you mean '%s'?", closest);
}
