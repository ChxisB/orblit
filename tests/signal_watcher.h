/**************************************************************************/
/*  signal_watcher.h                                                      */

#pragma once

#include "core/object/object.h"
#include "tests/test_macros.h"

// Utility class / macros for testing signals
//
// Use SIGNAL_WATCH(*object, "signal_name") to start watching
// Makes sure to call SIGNAL_UNWATCH(*object, "signal_name") to stop watching in cleanup, this is not done automatically.
//
// The SignalWatcher will capture all signals and their args sent between checks.
//
// Use SIGNAL_CHECK("signal_name"), Vector<Vector<Variant>>), to check the arguments of all fired signals.
// The outer vector is each fired signal, the inner vector the list of arguments for that signal. Order does matter.
//
// Use SIGNAL_CHECK_FALSE("signal_name") to check if a signal was not fired.
//
// Use SIGNAL_DISCARD("signal_name") to discard records all of the given signal, use only in placed you don't need to check.
//
// All signals are automatically discarded between test/sub test cases.

class SignalWatcher : public Object {
	inline static SignalWatcher *singleton = nullptr;

	HashMap<String, Array> _signals;

	void _add_signal_entry(const Array &in_args, const String &in_name_arg);
	void _signal_callback_zero(const String &in_name_arg);
	void _signal_callback_one(Variant in_arg1, const String &in_name_arg);
	void _signal_callback_two(Variant in_arg1, Variant in_arg2, const String &in_name_arg);
	void _signal_callback_three(Variant in_arg1, Variant in_arg2, Variant in_arg3, const String &in_name_arg);

public:
	static SignalWatcher *get_singleton() { return singleton; }

	void watch_signal(Object *in_object, const String &in_signal);
	void unwatch_signal(Object *in_object, const String &in_signal);
	bool check(const String &in_name_arg, const Array &in_args);
	bool check_false(const String &in_name_arg);
	void discard_signal(const String &in_name_arg);

	void _clear_signals();

	SignalWatcher();
	~SignalWatcher();
};

#define SIGNAL_WATCH(m_object, m_signal) SignalWatcher::get_singleton()->watch_signal(m_object, m_signal);
#define SIGNAL_UNWATCH(m_object, m_signal) SignalWatcher::get_singleton()->unwatch_signal(m_object, m_signal);

#define SIGNAL_CHECK(m_signal, m_args) CHECK(SignalWatcher::get_singleton()->check(m_signal, m_args));
#define SIGNAL_CHECK_FALSE(m_signal) CHECK(SignalWatcher::get_singleton()->check_false(m_signal));
#define SIGNAL_DISCARD(m_signal) SignalWatcher::get_singleton()->discard_signal(m_signal);
