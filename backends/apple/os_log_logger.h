/**************************************************************************/
/*  os_log_logger.h                                                       */

#pragma once

#include "core/io/logger.h"

#include <os/log.h>

/**
 * @brief Apple unified logging system integration for Orblit Engine.
 */
class OsLogLogger : public Logger {
	os_log_t log;
	os_log_t error_log;
	os_log_t warning_log;
	os_log_t script_log;
	os_log_t shader_log;

public:
	void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
	void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {}) override;

	/**
	 * @brief Constructs an OsLogLogger with the specified subsystem identifier, which is normally the bundle identifier.
	 */
	OsLogLogger(const char *in_subsystem);
};
