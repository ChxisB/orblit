/**************************************************************************/
/*  graph_warnings.cpp                                                    */

#include "graph_warnings.h"

#include "graph_names.h"
#include "graph_script.h"

#include "core/containers/hash_set.h"
#include "core/object/class_registry.h"

namespace {

constexpr const char *UNUSED_VARIABLE = "unused_variable";
constexpr const char *UNUSED_LOCAL = "unused_local";
constexpr const char *UNREACHABLE_STEP = "unreachable_step";
constexpr const char *SHADOWED_NAME = "shadowed_name";
constexpr const char *SHADOWED_MEMBER = "shadowed_member";
constexpr const char *UNWAITED_CALL = "unwaited_call";
constexpr const char *UNKNOWN_GROUP = "unknown_group";
constexpr const char *UNKNOWN_ACTION = "unknown_action";

// A name that starts with an underscore says it is meant to go unused.
bool is_quiet(const StringName &in_name_arg) {
	return String(in_name_arg).begins_with("_");
}

bool is_ignored(const GraphCompiledFunction &in_function, const char *in_kind) {
	return in_function.signature.ignored_warnings.has(StringName(in_kind));
}

// Adds the "name" parameter of every step of the two kinds.
void collect_names(const GraphFunction &in_function, const char *in_read_kind, const char *in_write_kind, HashSet<StringName> &out_names) {
	for (int i = 0; i < in_function.get_step_count(); i++) {
		const GraphStep &step = in_function.get_step_at(i);
		if (step.kind == in_read_kind || step.kind == in_write_kind) {
			out_names.insert(StringName(String(step.parameters.get("name", String()))));
		}
	}
}

void find_unused_locals(const GraphCompiledFunction &in_function, const GraphFunction &in_source, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, UNUSED_LOCAL)) {
		return;
	}
	HashSet<StringName> used;
	collect_names(in_source, "local", "set_local", used);
	for (const GraphTyped &local : in_function.signature.locals) {
		if (!used.has(local.name) && !is_quiet(local.name)) {
			out_found.push_back({ UNUSED_LOCAL, in_function.name, -1, local.name, vformat("The local '%s' of '%s' is never used.", local.name, in_function.name) });
		}
	}
}

// The steps a run can reach from the start by following flow wires.
HashSet<int> find_reached(const GraphCompiledFunction &in_function) {
	HashSet<int> reached;
	Vector<int> pending;
	pending.push_back(in_function.start);
	reached.insert(in_function.start);
	while (!pending.is_empty()) {
		const int index = pending[pending.size() - 1];
		pending.remove_at(pending.size() - 1);
		for (const int next : in_function.steps[index].next) {
			if (next >= 0 && !reached.has(next)) {
				reached.insert(next);
				pending.push_back(next);
			}
		}
	}
	return reached;
}

// A step that only gives a value runs when something asks for it, so only steps that run count.
void find_unreachable_steps(const GraphCompiledFunction &in_function, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, UNREACHABLE_STEP)) {
		return;
	}
	const HashSet<int> reached = find_reached(in_function);
	for (const GraphCompiledStep &step : in_function.steps) {
		if (step.kind->run && !reached.has(step.index)) {
			out_found.push_back({ UNREACHABLE_STEP, in_function.name, step.id, String(), vformat("Step %d of '%s' cannot be reached from the start.", step.id, in_function.name) });
		}
	}
}

void add_shadowed(const GraphCompiledFunction &in_function, const StringName &in_name_arg, Vector<GraphWarning> &out_found) {
	out_found.push_back({ SHADOWED_NAME, in_function.name, -1, in_name_arg, vformat("The name '%s' in '%s' hides another of the same name.", in_name_arg, in_function.name) });
}

// An argument hides a script variable. A local hides a script variable or an argument.
void find_shadowed_names(const GraphScript &in_script, const GraphCompiledFunction &in_function, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, SHADOWED_NAME)) {
		return;
	}
	const GraphSignature &signature = in_function.signature;
	for (const GraphTyped &argument : signature.arguments) {
		if (in_script.get_variable(argument.name)) {
			add_shadowed(in_function, argument.name, out_found);
		}
	}
	for (const GraphTyped &local : signature.locals) {
		bool is_argument = false;
		for (const GraphTyped &argument : signature.arguments) {
			is_argument = is_argument || argument.name == local.name;
		}
		if (in_script.get_variable(local.name) || is_argument) {
			add_shadowed(in_function, local.name, out_found);
		}
	}
}

void add_shadowed_member(const char *in_what, const StringName &in_name_arg, const StringName &in_base, Vector<GraphWarning> &out_found) {
	out_found.push_back({ SHADOWED_MEMBER, String(), -1, in_name_arg, vformat("The %s '%s' hides the member of the same name in '%s'.", in_what, in_name_arg, in_base) });
}

// The engine finds the script's own members first, so one named like a member of the base class
// replaces it for every caller. A virtual is not a bound method, so an override is not reported.
void find_shadowed_members(const GraphScript &in_script, Vector<GraphWarning> &out_found) {
	const StringName base = in_script.get_base_type() == StringName() ? Object::get_static_class_name() : in_script.get_base_type();
	for (const GraphVariable &variable : in_script.get_declared_variables()) {
		if (ClassRegistry::has_property(base, variable.name)) {
			add_shadowed_member("variable", variable.name, base, out_found);
		}
	}
	for (const GraphSignal &signal : in_script.get_declared_signals()) {
		if (ClassRegistry::has_signal(base, signal.name)) {
			add_shadowed_member("signal", signal.name, base, out_found);
		}
	}
	for (const GraphFunction &function : in_script.get_declared_functions()) {
		if (ClassRegistry::has_method(base, function.get_name())) {
			add_shadowed_member("function", function.get_name(), base, out_found);
		}
	}
}

// A Call function step with no target runs a function of the owner, which is this script's.
// Any other step gives an empty name.
StringName get_own_callee(const GraphCompiledStep &in_step_arg) {
	if (StringName(in_step_arg.kind->name) != CACHED_NAME("call_function") || in_step_arg.inputs[in_step_arg.operation - 1].step >= 0) {
		return StringName();
	}
	return StringName(String(in_step_arg.parameters.get("function", String())));
}

bool is_waited(const GraphCompiledStep &in_step_arg) {
	return in_step_arg.parameters.get("wait", false);
}

bool may_wait(const GraphCompiledFunction &in_function, const HashSet<StringName> &in_waiting) {
	for (const GraphCompiledStep &step : in_function.steps) {
		if (step.kind->waits || (is_waited(step) && in_waiting.has(get_own_callee(step)))) {
			return true;
		}
	}
	return false;
}

// A function may wait through a step of its own or through a call it waits on, so each pass
// adds the callers of the functions found so far.
HashSet<StringName> find_waiting_functions(const GraphScript &in_script) {
	HashSet<StringName> waiting;
	bool grew = true;
	while (grew) {
		grew = false;
		for (const GraphCompiledFunction &function : in_script.get_compiled_functions()) {
			if (function.error.is_empty() && !waiting.has(function.name) && may_wait(function, waiting)) {
				waiting.insert(function.name);
				grew = true;
			}
		}
	}
	return waiting;
}

// A call that does not wait runs the steps after it before the function it called has ended.
void find_unwaited_calls(const GraphCompiledFunction &in_function, const HashSet<StringName> &in_waiting, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, UNWAITED_CALL)) {
		return;
	}
	for (const GraphCompiledStep &step : in_function.steps) {
		const StringName callee = get_own_callee(step);
		if (!is_waited(step) && in_waiting.has(callee)) {
			out_found.push_back({ UNWAITED_CALL, in_function.name, step.id, callee, vformat("Step %d of '%s' runs on before '%s' ends. Set its wait to true to carry on after it.", step.id, in_function.name, callee) });
		}
	}
}

// Any entity can join a group by name, so a group that is not global is allowed. It is more often
// a typo than a group made at run time, so it warns.
void find_unknown_groups(const GraphCompiledFunction &in_function, const PackedStringArray &in_groups, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, UNKNOWN_GROUP)) {
		return;
	}
	for (const GraphCompiledStep &step : in_function.steps) {
		const String group = step.parameters.get("group", String());
		if (GraphStepKinds::find_named(*step.kind, "group") && !in_groups.has(group)) {
			const String text = vformat("Step %d of '%s' names the group '%s', which is not a global group.", step.id, in_function.name, group);
			out_found.push_back({ UNKNOWN_GROUP, in_function.name, step.id, group, GraphNames::with_closest(text, group, in_groups) });
		}
	}
}

// A game can add an action while it runs, so an action the project does not declare only warns.
void find_unknown_actions(const GraphCompiledFunction &in_function, const PackedStringArray &in_actions, Vector<GraphWarning> &out_found) {
	if (is_ignored(in_function, UNKNOWN_ACTION)) {
		return;
	}
	for (const GraphCompiledStep &step : in_function.steps) {
		const String action = step.parameters.get("action", String());
		if (GraphStepKinds::find_named(*step.kind, "action") && !in_actions.has(action)) {
			const String text = vformat("Step %d of '%s' names the input action '%s', which the project does not declare.", step.id, in_function.name, action);
			out_found.push_back({ UNKNOWN_ACTION, in_function.name, step.id, action, GraphNames::with_closest(text, action, in_actions) });
		}
	}
}

void find_unused_variables(const GraphScript &in_script, const HashSet<StringName> &in_used, Vector<GraphWarning> &out_found) {
	for (const GraphVariable &variable : in_script.get_declared_variables()) {
		// An exported variable is read by the inspector and the scene file.
		if (!variable.exported && !is_quiet(variable.name) && !in_used.has(variable.name)) {
			out_found.push_back({ UNUSED_VARIABLE, String(), -1, variable.name, vformat("The variable '%s' is never used.", variable.name) });
		}
	}
}

} // namespace

// shortcut: a variable has no function to hold a flag, so listing unused_variable or
// shadowed_member on any function turns it off for the whole script. Give a member its own flag
// when someone needs one.
Vector<GraphWarning> GraphWarnings::find(const GraphScript &in_script) {
	Vector<GraphWarning> found;
	HashSet<StringName> used_variables;
	bool variables_ignored = false;
	bool members_ignored = false;
	const HashSet<StringName> waiting = find_waiting_functions(in_script);
	const PackedStringArray groups = GraphNames::get_names(GraphNameSource::GROUP, StringName());
	const PackedStringArray actions = GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName());
	for (const GraphCompiledFunction &function : in_script.get_compiled_functions()) {
		const GraphFunction *source = in_script.get_function(function.name);
		CONTINUE_IF(!source);
		// The steps count even when the function does not compile, so its error is the only noise.
		collect_names(*source, "get", "set", used_variables);
		variables_ignored = variables_ignored || is_ignored(function, UNUSED_VARIABLE);
		members_ignored = members_ignored || is_ignored(function, SHADOWED_MEMBER);
		if (function.error.is_empty() && function.start >= 0) {
			find_unused_locals(function, *source, found);
			find_unreachable_steps(function, found);
			find_shadowed_names(in_script, function, found);
			find_unwaited_calls(function, waiting, found);
			find_unknown_groups(function, groups, found);
			find_unknown_actions(function, actions, found);
		}
	}
	if (!variables_ignored) {
		find_unused_variables(in_script, used_variables, found);
	}
	if (!members_ignored) {
		find_shadowed_members(in_script, found);
	}
	return found;
}
