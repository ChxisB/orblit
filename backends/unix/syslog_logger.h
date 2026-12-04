/**************************************************************************/
/*  syslog_logger.h                                                       */

#pragma once

#ifdef UNIX_ENABLED

#include "core/io/logger.h"

class SyslogLogger : public Logger {
public:
	virtual void logv(const char *in_format_arg, va_list in_list_arg, bool in_err) _PRINTF_FORMAT_ATTRIBUTE_2_0;
	virtual void print_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, ErrorType in_type_arg);

	virtual ~SyslogLogger();
};

#endif // UNIX_ENABLED
