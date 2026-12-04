/**************************************************************************/
/*  script_backtrace.cpp                                                  */

#include "script_backtrace.h"

#include "core/object/class_registry.h"
#include "core/object/script_language.h"

void ScriptBacktrace::_store_variables(const List<String> &in_names, const List<Variant> &in_values_arg, LocalVector<StackVariable> &out_variables) {
	out_variables.reserve(in_names.size());

	const List<String>::Element *name = in_names.front();
	const List<Variant>::Element *value = in_values_arg.front();

	for (int i = 0; i < in_names.size(); i++) {
		StackVariable variable;
		variable.name = name->get();
		variable.value = value->get();
		out_variables.push_back(std::move(variable));

		name = name->next();
		value = value->next();
	}
}

void ScriptBacktrace::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_language_name"), &ScriptBacktrace::get_language_name);

	ClassRegistry::bind_method(D_METHOD("is_empty"), &ScriptBacktrace::is_empty);
	ClassRegistry::bind_method(D_METHOD("get_frame_count"), &ScriptBacktrace::get_frame_count);
	ClassRegistry::bind_method(D_METHOD("get_frame_function", "index"), &ScriptBacktrace::get_frame_function);
	ClassRegistry::bind_method(D_METHOD("get_frame_file", "index"), &ScriptBacktrace::get_frame_file);
	ClassRegistry::bind_method(D_METHOD("get_frame_line", "index"), &ScriptBacktrace::get_frame_line);

	ClassRegistry::bind_method(D_METHOD("get_global_variable_count"), &ScriptBacktrace::get_global_variable_count);
	ClassRegistry::bind_method(D_METHOD("get_global_variable_name", "variable_index"), &ScriptBacktrace::get_global_variable_name);
	ClassRegistry::bind_method(D_METHOD("get_global_variable_value", "variable_index"), &ScriptBacktrace::get_global_variable_value);

	ClassRegistry::bind_method(D_METHOD("get_local_variable_count", "frame_index"), &ScriptBacktrace::get_local_variable_count);
	ClassRegistry::bind_method(D_METHOD("get_local_variable_name", "frame_index", "variable_index"), &ScriptBacktrace::get_local_variable_name);
	ClassRegistry::bind_method(D_METHOD("get_local_variable_value", "frame_index", "variable_index"), &ScriptBacktrace::get_local_variable_value);

	ClassRegistry::bind_method(D_METHOD("get_member_variable_count", "frame_index"), &ScriptBacktrace::get_member_variable_count);
	ClassRegistry::bind_method(D_METHOD("get_member_variable_name", "frame_index", "variable_index"), &ScriptBacktrace::get_member_variable_name);
	ClassRegistry::bind_method(D_METHOD("get_member_variable_value", "frame_index", "variable_index"), &ScriptBacktrace::get_member_variable_value);

	ClassRegistry::bind_method(D_METHOD("format", "indent_all", "indent_frames"), &ScriptBacktrace::format, DEFVAL(0), DEFVAL(4));
}

ScriptBacktrace::ScriptBacktrace(ScriptLanguage *in_language, bool in_include_variables) {
	language_name = in_language->get_name();

	Vector<ScriptLanguage::StackInfo> stack_infos = in_language->debug_get_current_stack_info();
	stack_frames.reserve(stack_infos.size());

	if (in_include_variables) {
		List<String> globals_names;
		List<Variant> globals_values;
		in_language->debug_get_globals(&globals_names, &globals_values);
		_store_variables(globals_names, globals_values, global_variables);
	}

	for (int i = 0; i < stack_infos.size(); i++) {
		const ScriptLanguage::StackInfo &stack_info = stack_infos[i];

		StackFrame stack_frame;
		stack_frame.function = stack_info.func;
		stack_frame.file = stack_info.file;
		stack_frame.line = stack_info.line;

		if (in_include_variables) {
			List<String> locals_names;
			List<Variant> locals_values;
			in_language->debug_get_stack_level_locals(i, &locals_names, &locals_values);
			_store_variables(locals_names, locals_values, stack_frame.local_variables);

			List<String> members_names;
			List<Variant> members_values;
			in_language->debug_get_stack_level_members(i, &members_names, &members_values);
			_store_variables(members_names, members_values, stack_frame.member_variables);
		}

		stack_frames.push_back(std::move(stack_frame));
	}
}

String ScriptBacktrace::get_frame_function(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)stack_frames.size(), String());
	return stack_frames[in_index].function;
}

String ScriptBacktrace::get_frame_file(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)stack_frames.size(), String());
	return stack_frames[in_index].file;
}

int ScriptBacktrace::get_frame_line(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)stack_frames.size(), -1);
	return stack_frames[in_index].line;
}

String ScriptBacktrace::get_global_variable_name(int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)global_variables.size(), String());
	return global_variables[in_variable_index].name;
}

Variant ScriptBacktrace::get_global_variable_value(int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)global_variables.size(), String());
	return global_variables[in_variable_index].value;
}

int ScriptBacktrace::get_local_variable_count(int in_frame_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), 0);
	return (int)stack_frames[in_frame_index].local_variables.size();
}

String ScriptBacktrace::get_local_variable_name(int in_frame_index, int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), String());
	const LocalVector<StackVariable> &local_variables = stack_frames[in_frame_index].local_variables;
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)local_variables.size(), String());
	return local_variables[in_variable_index].name;
}

Variant ScriptBacktrace::get_local_variable_value(int in_frame_index, int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), String());
	const LocalVector<StackVariable> &variables = stack_frames[in_frame_index].local_variables;
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)variables.size(), String());
	return variables[in_variable_index].value;
}

int ScriptBacktrace::get_member_variable_count(int in_frame_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), 0);
	return (int)stack_frames[in_frame_index].member_variables.size();
}

String ScriptBacktrace::get_member_variable_name(int in_frame_index, int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), String());
	const LocalVector<StackVariable> &variables = stack_frames[in_frame_index].member_variables;
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)variables.size(), String());
	return variables[in_variable_index].name;
}

Variant ScriptBacktrace::get_member_variable_value(int in_frame_index, int in_variable_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_frame_index, (int)stack_frames.size(), String());
	const LocalVector<StackVariable> &variables = stack_frames[in_frame_index].member_variables;
	RETURN_VALUE_IF_BAD_INDEX(in_variable_index, (int)variables.size(), String());
	return variables[in_variable_index].value;
}

String ScriptBacktrace::format(int in_indent_all, int in_indent_frames) const {
	if (is_empty()) {
		return String();
	}

	static const String space = String::chr(U' ');
	String indent_all = space.repeat(in_indent_all);
	String indent_frames = space.repeat(in_indent_frames);
	String indent_total = indent_all + indent_frames;

	String result = indent_all + language_name + " backtrace (most recent call first):";
	for (int i = 0; i < (int)stack_frames.size(); i++) {
		const StackFrame &stack_frame = stack_frames[i];
		result += "\n" + indent_total + "[" + itos(i) + "] " + stack_frame.function;

		if (!stack_frame.file.is_empty()) {
			result += " (" + stack_frame.file + ":" + itos(stack_frame.line) + ")";
		}
	}

	return result;
}
