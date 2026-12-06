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
	explicit AiCallLog(const std::function<String()> &p_get_time, int p_capacity = 100) :
			get_time(p_get_time), capacity(p_capacity) {}

	// Called after each call is in the log.
	void set_on_added(const std::function<void()> &p_on_added) { on_added = p_on_added; }

	void add(const String &p_tool, bool p_ok);

	// The calls, oldest first.
	const List<AiLoggedCall> &get_recent() const { return calls; }
};
