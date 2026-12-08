/**************************************************************************/
/*  swarm_error_counter.h                                                 */

#pragma once

#include "core/error/error_macros.h"

namespace TestSwarmSupport {

// Counts the errors printed while it is alive. It counts when printing is off too, so a test can keep the
// log quiet and still check that an error was raised.
struct ErrorCounter {
	int count = 0;
	ErrorHandlerList handler;

	ErrorCounter() {
		handler.errfunc = [](void *in_self, const char *, const char *, int, const char *, const char *, bool, ErrorHandlerType) { static_cast<ErrorCounter *>(in_self)->count++; };
		handler.userdata = this;
		add_error_handler(&handler);
	}
	~ErrorCounter() { remove_error_handler(&handler); }
};

} // namespace TestSwarmSupport
