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
bool is_quiet(const StringName &p_name) {
	return String(p_name).begins_with("_");
}

bool is_ignored(const GraphCompiledFunction &p_function, const char *p_kind) {
	return p_function.signature.ignored_warnings.has(StringName(p_kind));
}

// Adds the "name" parameter of every step of the two kinds.
void collect_names(const GraphFunction &p_function, const char *p_read_kind, const char *p_write_kind, HashSet<StringName> &r_names) {
	for (int i = 0; i < p_function.get_step_count(); i++) {
		const GraphStep &step = p_function.get_step_at(i);
		if (step.kind == p_read_kind || step.kind == p_write_kind) {
			r_names.insert(StringName(String(step.parameters.get("name", String()))));
		}
	}
}

void find_unused_locals(const GraphCompiledFunction &p_function, const GraphFunction &p_source, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, UNUSED_LOCAL)) {
		return;
	}
	HashSet<StringName> used;
	collect_names(p_source, "local", "set_local", used);
	for (const GraphTyped &local : p_function.signature.locals) {
		if (!used.has(local.name) && !is_quiet(local.name)) {
			r_found.push_back({ UNUSED_LOCAL, p_function.name, -1, local.name, vformat("The local '%s' of '%s' is never used.", local.name, p_function.name) });
		}
	}
}

// The steps a run can reach from the start by following flow wires.
HashSet<int> find_reached(const GraphCompiledFunction &p_function) {
	HashSet<int> reached;
	Vector<int> pending;
	pending.push_back(p_function.start);
	reached.insert(p_function.start);
	while (!pending.is_empty()) {
		const int index = pending[pending.size() - 1];
		pending.remove_at(pending.size() - 1);
		for (const int next : p_function.steps[index].next) {
			if (next >= 0 && !reached.has(next)) {
				reached.insert(next);
				pending.push_back(next);
			}
		}
	}
	return reached;
}

// A step that only gives a value runs when something asks for it, so only steps that run count.
void find_unreachable_steps(const GraphCompiledFunction &p_function, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, UNREACHABLE_STEP)) {
		return;
	}
	const HashSet<int> reached = find_reached(p_function);
	for (const GraphCompiledStep &step : p_function.steps) {
		if (step.kind->run && !reached.has(step.index)) {
			r_found.push_back({ UNREACHABLE_STEP, p_function.name, step.id, String(), vformat("Step %d of '%s' cannot be reached from the start.", step.id, p_function.name) });
		}
	}
}

void add_shadowed(const GraphCompiledFunction &p_function, const StringName &p_name, Vector<GraphWarning> &r_found) {
	r_found.push_back({ SHADOWED_NAME, p_function.name, -1, p_name, vformat("The name '%s' in '%s' hides another of the same name.", p_name, p_function.name) });
}

// An argument hides a script variable. A local hides a script variable or an argument.
void find_shadowed_names(const GraphScript &p_script, const GraphCompiledFunction &p_function, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, SHADOWED_NAME)) {
		return;
	}
	const GraphSignature &signature = p_function.signature;
	for (const GraphTyped &argument : signature.arguments) {
		if (p_script.get_variable(argument.name)) {
			add_shadowed(p_function, argument.name, r_found);
		}
	}
	for (const GraphTyped &local : signature.locals) {
		bool is_argument = false;
		for (const GraphTyped &argument : signature.arguments) {
			is_argument = is_argument || argument.name == local.name;
		}
		if (p_script.get_variable(local.name) || is_argument) {
			add_shadowed(p_function, local.name, r_found);
		}
	}
}

void add_shadowed_member(const char *p_what, const StringName &p_name, const StringName &p_base, Vector<GraphWarning> &r_found) {
	r_found.push_back({ SHADOWED_MEMBER, String(), -1, p_name, vformat("The %s '%s' hides the member of the same name in '%s'.", p_what, p_name, p_base) });
}

// The engine finds the script's own members first, so one named like a member of the base class
// replaces it for every caller. A virtual is not a bound method, so an override is not reported.
void find_shadowed_members(const GraphScript &p_script, Vector<GraphWarning> &r_found) {
	const StringName base = p_script.get_base_type() == StringName() ? Object::get_static_class_name() : p_script.get_base_type();
	for (const GraphVariable &variable : p_script.get_declared_variables()) {
		if (ClassRegistry::has_property(base, variable.name)) {
			add_shadowed_member("variable", variable.name, base, r_found);
		}
	}
	for (const GraphSignal &signal : p_script.get_declared_signals()) {
		if (ClassRegistry::has_signal(base, signal.name)) {
			add_shadowed_member("signal", signal.name, base, r_found);
		}
	}
	for (const GraphFunction &function : p_script.get_declared_functions()) {
		if (ClassRegistry::has_method(base, function.get_name())) {
			add_shadowed_member("function", function.get_name(), base, r_found);
		}
	}
}

// A Call function step with no target runs a function of the owner, which is this script's.
// Any other step gives an empty name.
StringName get_own_callee(const GraphCompiledStep &p_step) {
	if (StringName(p_step.kind->name) != SNAME("call_function") || p_step.inputs[p_step.operation - 1].step >= 0) {
		return StringName();
	}
	return StringName(String(p_step.parameters.get("function", String())));
}

bool is_waited(const GraphCompiledStep &p_step) {
	return p_step.parameters.get("wait", false);
}

bool may_wait(const GraphCompiledFunction &p_function, const HashSet<StringName> &p_waiting) {
	for (const GraphCompiledStep &step : p_function.steps) {
		if (step.kind->waits || (is_waited(step) && p_waiting.has(get_own_callee(step)))) {
			return true;
		}
	}
	return false;
}

// A function may wait through a step of its own or through a call it waits on, so each pass
// adds the callers of the functions found so far.
HashSet<StringName> find_waiting_functions(const GraphScript &p_script) {
	HashSet<StringName> waiting;
	bool grew = true;
	while (grew) {
		grew = false;
		for (const GraphCompiledFunction &function : p_script.get_compiled_functions()) {
			if (function.error.is_empty() && !waiting.has(function.name) && may_wait(function, waiting)) {
				waiting.insert(function.name);
				grew = true;
			}
		}
	}
	return waiting;
}

// A call that does not wait runs the steps after it before the function it called has ended.
void find_unwaited_calls(const GraphCompiledFunction &p_function, const HashSet<StringName> &p_waiting, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, UNWAITED_CALL)) {
		return;
	}
	for (const GraphCompiledStep &step : p_function.steps) {
		const StringName callee = get_own_callee(step);
		if (!is_waited(step) && p_waiting.has(callee)) {
			r_found.push_back({ UNWAITED_CALL, p_function.name, step.id, callee, vformat("Step %d of '%s' runs on before '%s' ends. Set its wait to true to carry on after it.", step.id, p_function.name, callee) });
		}
	}
}

// Any entity can join a group by name, so a group that is not global is allowed. It is more often
// a typo than a group made at run time, so it warns.
void find_unknown_groups(const GraphCompiledFunction &p_function, const PackedStringArray &p_groups, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, UNKNOWN_GROUP)) {
		return;
	}
	for (const GraphCompiledStep &step : p_function.steps) {
		const String group = step.parameters.get("group", String());
		if (GraphStepKinds::find_named(*step.kind, "group") && !p_groups.has(group)) {
			const String text = vformat("Step %d of '%s' names the group '%s', which is not a global group.", step.id, p_function.name, group);
			r_found.push_back({ UNKNOWN_GROUP, p_function.name, step.id, group, GraphNames::with_closest(text, group, p_groups) });
		}
	}
}

// A game can add an action while it runs, so an action the project does not declare only warns.
void find_unknown_actions(const GraphCompiledFunction &p_function, const PackedStringArray &p_actions, Vector<GraphWarning> &r_found) {
	if (is_ignored(p_function, UNKNOWN_ACTION)) {
		return;
	}
	for (const GraphCompiledStep &step : p_function.steps) {
		const String action = step.parameters.get("action", String());
		if (GraphStepKinds::find_named(*step.kind, "action") && !p_actions.has(action)) {
			const String text = vformat("Step %d of '%s' names the input action '%s', which the project does not declare.", step.id, p_function.name, action);
			r_found.push_back({ UNKNOWN_ACTION, p_function.name, step.id, action, GraphNames::with_closest(text, action, p_actions) });
		}
	}
}

void find_unused_variables(const GraphScript &p_script, const HashSet<StringName> &p_used, Vector<GraphWarning> &r_found) {
	for (const GraphVariable &variable : p_script.get_declared_variables()) {
		// An exported variable is read by the inspector and the scene file.
		if (!variable.exported && !is_quiet(variable.name) && !p_used.has(variable.name)) {
			r_found.push_back({ UNUSED_VARIABLE, String(), -1, variable.name, vformat("The variable '%s' is never used.", variable.name) });
		}
	}
}

} // namespace

// shortcut: a variable has no function to hold a flag, so listing unused_variable or
// shadowed_member on any function turns it off for the whole script. Give a member its own flag
// when someone needs one.
Vector<GraphWarning> GraphWarnings::find(const GraphScript &p_script) {
	Vector<GraphWarning> found;
	HashSet<StringName> used_variables;
	bool variables_ignored = false;
	bool members_ignored = false;
	const HashSet<StringName> waiting = find_waiting_functions(p_script);
	const PackedStringArray groups = GraphNames::get_names(GraphNameSource::GROUP, StringName());
	const PackedStringArray actions = GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName());
	for (const GraphCompiledFunction &function : p_script.get_compiled_functions()) {
		const GraphFunction *source = p_script.get_function(function.name);
		ERR_CONTINUE(!source);
		// The steps count even when the function does not compile, so its error is the only noise.
		collect_names(*source, "get", "set", used_variables);
		variables_ignored = variables_ignored || is_ignored(function, UNUSED_VARIABLE);
		members_ignored = members_ignored || is_ignored(function, SHADOWED_MEMBER);
		if (function.error.is_empty() && function.start >= 0) {
			find_unused_locals(function, *source, found);
			find_unreachable_steps(function, found);
			find_shadowed_names(p_script, function, found);
			find_unwaited_calls(function, waiting, found);
			find_unknown_groups(function, groups, found);
			find_unknown_actions(function, actions, found);
		}
	}
	if (!variables_ignored) {
		find_unused_variables(p_script, used_variables, found);
	}
	if (!members_ignored) {
		find_shadowed_members(p_script, found);
	}
	return found;
}
