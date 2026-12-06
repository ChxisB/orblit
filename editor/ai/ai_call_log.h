/**************************************************************************/
/*  ai_call_log.h                                                         */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"

#include <functional>

struct AiLoggedCall {
	// The time of day, as the clock the log was given wrote it.
	String at;
	String tool;
	bool ok = true;
};

// The last calls an assistant made, for the editor's panel. It keeps the tool's name and whether it worked. It never
// keeps the arguments or the answer, so nothing a person typed or a model wrote lands here. Every tool runs on the
// main thread, so the log is only touched there.
class AiCallLog {
	std::function<String()> get_time;
	int capacity;
	List<AiLoggedCall> calls;
	std::function<void()> on_added;

public:
	// The clock is a parameter because it is an input of the editor, and a test gives it a fixed time.
	explicit AiCallLog(const std::function<String()> &in_get_time, int in_capacity = 100) :
			get_time(in_get_time), capacity(in_capacity) {}

	// Called after each call is in the log.
	void set_on_added(const std::function<void()> &in_on_added) { on_added = in_on_added; }

	void add(const String &in_tool, bool in_ok_arg);

	// The calls, oldest first.
	const List<AiLoggedCall> &get_recent() const { return calls; }
};
