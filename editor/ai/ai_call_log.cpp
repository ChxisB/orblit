/**************************************************************************/
/*  ai_call_log.cpp                                                       */

#include "ai_call_log.h"

void AiCallLog::add(const String &p_tool, bool p_ok) {
	AiLoggedCall call;
	call.at = get_time();
	call.tool = p_tool;
	call.ok = p_ok;
	calls.push_back(call);
	while (calls.size() > capacity) {
		calls.pop_front();
	}
	if (on_added) {
		on_added();
	}
}
