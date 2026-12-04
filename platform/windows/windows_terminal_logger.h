/**************************************************************************/
/*  windows_terminal_logger.h                                             */

#pragma once

#ifdef WINDOWS_ENABLED

#include "core/io/logger.h"

class WindowsTerminalLogger : public StdLogger {
public:
	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override;
	virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {}) override;
	virtual ~WindowsTerminalLogger();
};

#endif // WINDOWS_ENABLED
