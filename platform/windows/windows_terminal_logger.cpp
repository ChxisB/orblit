/**************************************************************************/
/*  windows_terminal_logger.cpp                                           */

#include "windows_terminal_logger.h"

#ifdef WINDOWS_ENABLED

#include "core/object/script_backtrace.h"
#include "core/os/os.h"

#include <windows.h>

#include <cstdio>

void WindowsTerminalLogger::logv(const char *in_format_arg, va_list in_list_arg, bool in_err) {
	if (!should_log(in_err)) {
		return;
	}

	const int static_buffer_size = 1024;
	char static_buf[static_buffer_size];
	char *buf = static_buf;
	va_list list_copy;
	va_copy(list_copy, in_list_arg);
	int len = vsnprintf(buf, static_buffer_size, in_format_arg, in_list_arg);
	if (len >= static_buffer_size) {
		buf = (char *)heap_alloc(len + 1);
		len = vsnprintf(buf, len + 1, in_format_arg, list_copy);
	}
	va_end(list_copy);

	String str_buf = String::utf8(buf, len).replace("\r\n", "\n").replace("\n", "\r\n");
	if (len >= static_buffer_size) {
		heap_free(buf);
	}
	CharString cstr_buf = str_buf.utf8();
	if (cstr_buf.length() == 0) {
		return;
	}

	DWORD written = 0;
	HANDLE h = in_err ? GetStdHandle(STD_ERROR_HANDLE) : GetStdHandle(STD_OUTPUT_HANDLE);
	WriteFile(h, cstr_buf.ptr(), cstr_buf.length(), &written, nullptr);

#ifdef DEBUG_ENABLED
	FlushFileBuffers(h);
#endif
}

void WindowsTerminalLogger::log_error(const char *in_function, const char *in_file, int in_line, const char *in_code_arg, const char *in_rationale, bool in_editor_notify, ErrorType in_type_arg, const Vector<Ref<ScriptBacktrace>> &in_script_backtraces) {
	if (!should_log(true)) {
		return;
	}

	HANDLE hCon = GetStdHandle(STD_OUTPUT_HANDLE);
	if (OS::get_singleton()->get_stdout_type() != OS::STD_HANDLE_CONSOLE || !hCon || hCon == INVALID_HANDLE_VALUE) {
		StdLogger::log_error(in_function, in_file, in_line, in_code_arg, in_rationale, in_editor_notify, in_type_arg, in_script_backtraces);
	} else {
		CONSOLE_SCREEN_BUFFER_INFO sbi; //original
		GetConsoleScreenBufferInfo(hCon, &sbi);

		WORD current_bg = sbi.wAttributes & (BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE | BACKGROUND_INTENSITY);

		uint32_t basecol = 0;
		switch (in_type_arg) {
			case ERR_WARNING:
				basecol = FOREGROUND_RED | FOREGROUND_GREEN;
				break;
			case ERR_SCRIPT:
				basecol = FOREGROUND_RED | FOREGROUND_BLUE;
				break;
			case ERR_SHADER:
				basecol = FOREGROUND_GREEN | FOREGROUND_BLUE;
				break;
			case ERR_ERROR:
			default:
				basecol = FOREGROUND_RED;
				break;
		}

		basecol |= current_bg;

		SetConsoleTextAttribute(hCon, basecol | FOREGROUND_INTENSITY);
		logf_error("%s:", error_type_string(in_type_arg));

		SetConsoleTextAttribute(hCon, basecol);
		if (in_rationale && in_rationale[0]) {
			logf_error(" %s\n", in_rationale);
		} else {
			logf_error(" %s\n", in_code_arg);
		}

		// `FOREGROUND_INTENSITY` alone results in gray text.
		SetConsoleTextAttribute(hCon, FOREGROUND_INTENSITY);
		if (in_rationale && in_rationale[0]) {
			logf_error("%sat: (%s:%i)\n", error_type_indent(in_type_arg), in_file, in_line);
		} else {
			logf_error("%sat: %s (%s:%i)\n", error_type_indent(in_type_arg), in_function, in_file, in_line);
		}

		for (const Ref<ScriptBacktrace> &backtrace : in_script_backtraces) {
			if (!backtrace->is_empty()) {
				logf_error("%s\n", backtrace->format(strlen(error_type_indent(in_type_arg))).utf8().get_data());
			}
		}

		SetConsoleTextAttribute(hCon, sbi.wAttributes);
	}
}

WindowsTerminalLogger::~WindowsTerminalLogger() {}

#endif // WINDOWS_ENABLED
