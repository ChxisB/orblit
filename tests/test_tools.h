/**************************************************************************/
/*  test_tools.h                                                          */

#pragma once

#include "core/error/error_macros.h"

struct ErrorDetector {
	ErrorDetector() {
		eh.errfunc = _detect_error;
		eh.userdata = this;

		add_error_handler(&eh);
	}

	~ErrorDetector() {
		remove_error_handler(&eh);
	}

	void clear() {
		has_error = false;
	}

	static void _detect_error(void *in_self, const char *in_func_arg, const char *in_file, int in_line, const char *in_error_arg, const char *in_errorexp, bool in_editor_notify, ErrorHandlerType in_type_arg) {
		ErrorDetector *self = (ErrorDetector *)in_self;
		self->has_error = true;
	}

	ErrorHandlerList eh;
	bool has_error = false;
};
