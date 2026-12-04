/**************************************************************************/
/*  unix_terminal_logger.cpp                                              */

#include "backends/unix/os_unix.h"

#ifdef UNIX_ENABLED

#include "core/object/script_backtrace.h"

#include <unistd.h>

#include <cstdio>
#include <cstring>

namespace {

constexpr const char *gray_code = "\x1b[0;90m";
constexpr const char *reset_code = "\x1b[0m";

struct TypeColors {
	const char *bold;
	const char *normal;
};

TypeColors colors_for(Logger::ErrorType in_type) {
	switch (in_type) {
		case Logger::ERR_WARNING:
			return { "\x1b[1;33m", "\x1b[0;93m" };
		case Logger::ERR_SCRIPT:
			return { "\x1b[1;35m", "\x1b[0;95m" };
		case Logger::ERR_SHADER:
			return { "\x1b[1;36m", "\x1b[0;96m" };
		case Logger::ERR_ERROR:
		default:
			return { "\x1b[1;31m", "\x1b[0;91m" };
	}
}

} // namespace

void UnixTerminalLogger::log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces) {
	if (!should_log(true)) {
		return;
	}

	const bool has_rationale = in_rationale && in_rationale[0];
	const char *details = has_rationale ? in_rationale : in_code_arg;

	// Redirected output must not carry escape codes, so colour only a terminal.
	const bool colour = isatty(fileno(stdout));
	const TypeColors type_colors = colors_for(in_type_arg);
	const char *bold = colour ? type_colors.bold : "";
	const char *normal = colour ? type_colors.normal : "";
	const char *gray = colour ? gray_code : "";
	const char *reset = colour ? reset_code : "";

	const char *indent = error_type_indent(in_type_arg);
	logf_error("%s%s:%s %s\n", bold, error_type_string(in_type_arg), normal, details);
	logf_error("%s%sat: %s (%s:%i)%s\n", gray, indent, in_function, in_file, in_line, reset);

	for (const Ref<ScriptBacktrace> &backtrace : in_script_backtraces) {
		if (!backtrace->is_empty()) {
			logf_error("%s%s%s\n", gray, backtrace->format(strlen(indent)).utf8().get_data(), reset);
		}
	}
}

UnixTerminalLogger::~UnixTerminalLogger() {}

#endif // UNIX_ENABLED
