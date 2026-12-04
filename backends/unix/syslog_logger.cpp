/**************************************************************************/
/*  syslog_logger.cpp                                                     */

#ifdef UNIX_ENABLED

#include "syslog_logger.h"

#include <syslog.h>

void SyslogLogger::logv(const char *in_format_arg, va_list in_list_arg, bool in_err) {
	if (!should_log(in_err)) {
		return;
	}

	vsyslog(in_err ? LOG_ERR : LOG_INFO, in_format_arg, in_list_arg);
}

void SyslogLogger::print_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, ErrorType in_type_arg) {
	if (!should_log(true)) {
		return;
	}

	const char *err_type = error_type_string(in_type_arg);

	const char *err_details;
	if (in_rationale && *in_rationale) {
		err_details = in_rationale;
	} else {
		err_details = in_code_arg;
	}

	syslog(in_type_arg == ERR_WARNING ? LOG_WARNING : LOG_ERR, "**%s**: %s\n   At: %s:%i:%s() - %s", err_type, err_details, in_file, in_line, in_function, in_code_arg);
}

SyslogLogger::~SyslogLogger() {
}

#endif
