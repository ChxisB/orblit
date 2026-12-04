/**************************************************************************/
/*  thread.cpp                                                            */

#include "platform_config.h" // IWYU pragma: keep. Can override the implementation.

#ifndef PLATFORM_THREAD_OVERRIDE // See details in thread.h.

#include "thread.h"

#ifdef THREADS_ENABLED
#include "core/object/script_language.h"

SafeNumeric<uint64_t> Thread::id_counter(1); // The first value after .increment() is 2, hence by default the main thread ID should be 1.
thread_local Thread::ID Thread::caller_id = Thread::id_counter.increment();

#endif

Thread::PlatformFunctions Thread::platform_functions;

void Thread::_set_platform_functions(const PlatformFunctions &in_functions) {
	platform_functions = in_functions;
}

#ifdef THREADS_ENABLED
void Thread::callback(ID in_caller_id, const Settings &in_settings, Callback in_callback, void *in_userdata) {
	Thread::caller_id = in_caller_id;
	if (platform_functions.set_priority) {
		platform_functions.set_priority(in_settings.priority);
	}
	if (platform_functions.init) {
		platform_functions.init();
	}
	ScriptSystem::thread_enter(); // Scripts may need to attach a stack.
	if (platform_functions.wrapper) {
		platform_functions.wrapper(in_callback, in_userdata);
	} else {
		in_callback(in_userdata);
	}
	ScriptSystem::thread_exit();
	if (platform_functions.term) {
		platform_functions.term();
	}
}

Thread::ID Thread::start(Thread::Callback in_callback, void *in_user, const Settings &in_settings) {
	RETURN_VALUE_IF_MSG(id != UNASSIGNED_ID, UNASSIGNED_ID, "A Thread object has been re-started without wait_to_finish() having been called on it.");
	id = id_counter.increment();
	thread = THREADING_NAMESPACE::thread(&Thread::callback, id, in_settings, in_callback, in_user);
	return id;
}

bool Thread::is_started() const {
	return id != UNASSIGNED_ID;
}

void Thread::wait_to_finish() {
	RETURN_IF_MSG(id == UNASSIGNED_ID, "Attempt of waiting to finish on a thread that was never started.");
	RETURN_IF_MSG(id == get_caller_id(), "Threads can't wait to finish on themselves, another thread must wait.");
	thread.join();
	thread = THREADING_NAMESPACE::thread();
	id = UNASSIGNED_ID;
}

void Thread::make_main_thread() {
	if (caller_id == MAIN_ID) {
		return; // We're already the main thread
	}
	CRASH_IF_MSG(!is_main_thread_assigned.set_if_clear(), "A second thread attempted to become the main thread.");
	caller_id = MAIN_ID;
}

void Thread::release_main_thread() {
	CRASH_IF_MSG(caller_id != MAIN_ID, "Trying to release main thread from a thread that isn't main.");
	CRASH_IF(!is_main_thread_assigned.clear_if_set());
	caller_id = id_counter.increment();
}

Error Thread::set_name(const String &in_name_arg) {
	if (platform_functions.set_name) {
		return platform_functions.set_name(in_name_arg);
	}

	return ERR_UNAVAILABLE;
}

Thread::~Thread() {
	if (id != UNASSIGNED_ID) {
#ifdef DEBUG_ENABLED
		PRINT_WARNING(
				"A Thread object is being destroyed without its completion having been realized.\n"
				"Please call wait_to_finish() on it to ensure correct cleanup.");
#endif
		thread.detach();
	}
}

#endif // THREADS_ENABLED

#endif // PLATFORM_THREAD_OVERRIDE
