/**************************************************************************/
/*  logger.h                                                              */

#pragma once

#include "core/containers/vector.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"

#include <cstdarg>

class FileAccess;
class RegEx;
class ScriptBacktrace;

class Logger {
protected:
	bool should_log(bool in_err);

	static inline bool _flush_stdout_on_print = true;

public:
	enum ErrorType {
		ERR_ERROR,
		ERR_WARNING,
		ERR_SCRIPT,
		ERR_SHADER
	};

	static constexpr const char *error_type_string(ErrorType in_type_arg) {
		switch (in_type_arg) {
			case ERR_ERROR:
				return "ERROR";
			case ERR_WARNING:
				return "WARNING";
			case ERR_SCRIPT:
				return "SCRIPT ERROR";
			case ERR_SHADER:
				return "SHADER ERROR";
		}
		return "UNKNOWN ERROR";
	}

	static constexpr const char *error_type_indent(ErrorType in_type_arg) {
		switch (in_type_arg) {
			case ERR_ERROR:
				return "   ";
			case ERR_WARNING:
				return "     ";
			case ERR_SCRIPT:
				return "          ";
			case ERR_SHADER:
				return "          ";
		}
		return "           ";
	}

	static void set_flush_stdout_on_print(bool in_value);

	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) _PRINTF_FORMAT_ATTRIBUTE_2_0 = 0;
	virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify = false, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {});

	void logf(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;
	void logf_error(const char *in_format_arg, ...) _PRINTF_FORMAT_ATTRIBUTE_2_3;

	virtual ~Logger() {}
};

/**
 * Writes messages to stdout/stderr.
 */
class StdLogger : public Logger {
public:
	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
	virtual ~StdLogger() {}
};

/**
 * Writes messages to the specified file. If the file already exists, creates a copy (backup)
 * of it with timestamp appended to the file name. Maximum number of backups is configurable.
 * When maximum is reached, the oldest backups are erased. With the maximum being equal to 1,
 * it acts as a simple file logger.
 */
class RotatedFileLogger : public Logger {
	String base_path;
	int max_files;

	Ref<FileAccess> file;

	void clear_old_backups();
	void rotate_file();

	Ref<RegEx> strip_ansi_regex;

public:
	explicit RotatedFileLogger(const String &in_base_path, int in_max_files = 10);

	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
};

class CompositeLogger : public Logger {
	Vector<Logger *> loggers;

public:
	explicit CompositeLogger(const Vector<Logger *> &in_loggers);

	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
	virtual void log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg = ERR_ERROR, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces = {}) override;

	void add_logger(Logger *in_logger);

	virtual ~CompositeLogger();
};
