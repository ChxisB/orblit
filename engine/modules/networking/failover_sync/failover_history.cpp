/**************************************************************************/
/*  failover_history.cpp                                                  */

#include "failover_history.h"

FailoverHistory::FailoverHistory(int p_length) :
		length(p_length) {
	ticks.resize(DEPTH);
	values.resize(DEPTH * length);
	clear();
}

void FailoverHistory::put(int64_t p_tick, const int64_t *p_values) {
	if (p_tick < 0) {
		return;
	}
	const int slot = int(p_tick % DEPTH);
	ticks[slot] = p_tick;
	for (int i = 0; i < length; i++) {
		values[slot * length + i] = p_values[i];
	}
}

const int64_t *FailoverHistory::find(int64_t p_tick) const {
	if (p_tick < 0) {
		return nullptr;
	}
	const int slot = int(p_tick % DEPTH);
	return ticks[slot] == p_tick ? values.ptr() + slot * length : nullptr;
}

void FailoverHistory::clear() {
	for (int64_t &tick : ticks) {
		tick = -1;
	}
}
