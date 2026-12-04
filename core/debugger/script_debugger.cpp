/**************************************************************************/
/*  script_debugger.cpp                                                   */

#include "script_debugger.h"

#include "core/debugger/engine_debugger.h"

thread_local Vector<ScriptDebugger::StackInfo> ScriptDebugger::error_stack_info;

void ScriptDebugger::set_lines_left(int in_left_arg) {
	lines_left = in_left_arg;
}

void ScriptDebugger::set_depth(int in_depth) {
	depth = in_depth;
}

void ScriptDebugger::insert_breakpoint(int in_line, const StringName &in_source) {
	if (!breakpoints.has(in_line)) {
		breakpoints[in_line] = HashSet<StringName>();
	}
	breakpoints[in_line].insert(in_source);
}

void ScriptDebugger::remove_breakpoint(int in_line, const StringName &in_source) {
	if (!breakpoints.has(in_line)) {
		return;
	}

	breakpoints[in_line].erase(in_source);
	if (breakpoints[in_line].is_empty()) {
		breakpoints.erase(in_line);
	}
}

String ScriptDebugger::breakpoint_find_source(const String &in_source) const {
	return in_source;
}

void ScriptDebugger::clear_breakpoints() {
	breakpoints.clear();
}

void ScriptDebugger::set_skip_breakpoints(bool in_skip_breakpoints) {
	skip_breakpoints = in_skip_breakpoints;
}

bool ScriptDebugger::is_skipping_breakpoints() {
	return skip_breakpoints;
}

void ScriptDebugger::set_ignore_error_breaks(bool in_ignore) {
	ignore_error_breaks = in_ignore;
}

bool ScriptDebugger::is_ignoring_error_breaks() {
	return ignore_error_breaks;
}

void ScriptDebugger::debug(ScriptLanguage *in_lang, bool in_can_continue, bool in_is_error_breakpoint) {
	ScriptLanguage *prev = break_lang;
	break_lang = in_lang;
	EngineDebugger::get_singleton()->debug(in_can_continue, in_is_error_breakpoint);
	break_lang = prev;
}

void ScriptDebugger::send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg, const Vector<StackInfo> &in_stack_info) {
	// Store stack info, this is ugly, but allows us to separate EngineDebugger and ScriptDebugger. There might be a better way.
	error_stack_info.append_array(in_stack_info);
	EngineDebugger::get_singleton()->send_error(in_func_arg, in_file, in_line, in_err, in_descr, in_editor_notify, in_type_arg);
	error_stack_info.clear(); // Clear because this is thread local
}

Vector<ScriptLanguage::StackInfo> ScriptDebugger::get_error_stack_info() const {
	return error_stack_info;
}

ScriptLanguage *ScriptDebugger::get_break_language() const {
	return break_lang;
}
