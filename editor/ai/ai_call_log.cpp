/**************************************************************************/
/*  ai_call_log.cpp                                                       */

#include "ai_call_log.h"

void AiCallLog::add(const String &in_tool, bool in_ok_arg) {
	AiLoggedCall call;
	call.at = get_time();
	call.tool = in_tool;
	call.ok = in_ok_arg;
	calls.push_back(call);
	while (calls.size() > capacity) {
		calls.pop_front();
	}
	if (on_added) {
		on_added();
	}
}
