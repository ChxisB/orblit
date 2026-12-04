/**************************************************************************/
/*  local_debugger.h                                                      */

#pragma once

#include "core/containers/list.h"
#include "core/debugger/engine_debugger.h"

class LocalDebugger : public EngineDebugger {
private:
	struct ScriptsProfiler;

	ScriptsProfiler *scripts_profiler = nullptr;

	String target_function;
	HashMap<String, String> options;

	Pair<String, int> to_breakpoint(const String &in_line);
	void print_variables(const List<String> &in_names, const List<Variant> &in_values_arg, const String &in_variable_prefix);

public:
	void debug(bool in_can_continue, bool in_is_error_breakpoint);
	void send_message(const String &in_message, const Array &in_args);
	void send_error(const String &in_func_arg, const String &in_file, int in_line, const String &in_err, const String &in_descr, bool in_editor_notify, ErrorHandlerType in_type_arg);

	LocalDebugger();
	~LocalDebugger();
};
