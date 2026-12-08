/**************************************************************************/
/*  failover_history.cpp                                                  */

#include "failover_history.h"

FailoverHistory::FailoverHistory(int in_length_arg) :
		length(in_length_arg) {
	ticks.resize(DEPTH);
	values.resize(DEPTH * length);
	clear();
}

void FailoverHistory::put(int64_t in_tick, const int64_t *in_values_arg) {
	if (in_tick < 0) {
		return;
	}
	const int slot = int(in_tick % DEPTH);
	ticks[slot] = in_tick;
	for (int i = 0; i < length; i++) {
		values[slot * length + i] = in_values_arg[i];
	}
}

const int64_t *FailoverHistory::find(int64_t in_tick) const {
	if (in_tick < 0) {
		return nullptr;
	}
	const int slot = int(in_tick % DEPTH);
	return ticks[slot] == in_tick ? values.ptr() + slot * length : nullptr;
}

void FailoverHistory::clear() {
	for (int64_t &tick : ticks) {
		tick = -1;
	}
}
