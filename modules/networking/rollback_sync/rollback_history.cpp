/**************************************************************************/
/*  rollback_history.cpp                                                  */

#include "rollback_history.h"

SnapshotHistory::SnapshotHistory(int in_slots, int in_window_arg) :
		slots(in_slots), window(in_window_arg) {
	copies.resize_initialized(size_t(slots) * window);
	ticks.resize(window);
	for (int i = 0; i < window; i++) {
		ticks[i] = -1;
	}
}

void SnapshotHistory::begin(int64_t in_tick, const int64_t *in_state_arg) {
	const int slot = ring(in_tick);
	memcpy(copies.ptr() + size_t(slot) * slots, in_state_arg, size_t(slots) * sizeof(int64_t));
	ticks[slot] = in_tick;
}

bool SnapshotHistory::end(int64_t, const int64_t *) {
	return true;
}

bool SnapshotHistory::restore(int64_t in_tick, int64_t *in_state_arg) {
	const int slot = ring(in_tick);
	if (ticks[slot] != in_tick) {
		return false;
	}
	memcpy(in_state_arg, copies.ptr() + size_t(slot) * slots, size_t(slots) * sizeof(int64_t));
	return true;
}

void SnapshotHistory::settle(int64_t) {
	// A copy is overwritten when the window comes round to it, so nothing is freed here.
}

const int64_t *SnapshotHistory::get_settled(int64_t in_tick) const {
	const int slot = ring(in_tick);
	return ticks[slot] == in_tick ? copies.ptr() + size_t(slot) * slots : nullptr;
}

int64_t SnapshotHistory::get_byte_count() const {
	return int64_t(copies.size() + ticks.size()) * int64_t(sizeof(int64_t));
}

DeltaHistory::DeltaHistory(int in_slots, int in_window_arg, int in_limit) :
		slots(in_slots), window(in_window_arg), limit(in_limit) {
	base.resize_initialized(slots);
	shadow.resize_initialized(slots);
	entry_slots.resize(size_t(window) * limit);
	entry_values.resize(size_t(window) * limit);
	counts.resize_initialized(window);
	recorded.resize(window);
	for (int i = 0; i < window; i++) {
		recorded[i] = -1;
	}
}

void DeltaHistory::apply(int64_t in_tick, int64_t *in_state_arg) const {
	const int slot = ring(in_tick);
	const int32_t *at = entry_slots.ptr() + size_t(slot) * limit;
	const int64_t *to = entry_values.ptr() + size_t(slot) * limit;
	for (int i = 0; i < counts[slot]; i++) {
		in_state_arg[at[i]] = to[i];
	}
}

void DeltaHistory::begin(int64_t in_tick, const int64_t *in_state_arg) {
	if (started) {
		return;
	}
	started = true;
	base_tick = in_tick;
	memcpy(base.ptr(), in_state_arg, size_t(slots) * sizeof(int64_t));
	memcpy(shadow.ptr(), in_state_arg, size_t(slots) * sizeof(int64_t));
}

bool DeltaHistory::end(int64_t in_tick, const int64_t *in_state_arg) {
	const int slot = ring(in_tick);
	int32_t *at = entry_slots.ptr() + size_t(slot) * limit;
	int64_t *to = entry_values.ptr() + size_t(slot) * limit;
	// A half written slot must never read as kept.
	recorded[slot] = -1;
	int changes = 0;
	for (int i = 0; i < slots; i++) {
		if (in_state_arg[i] == shadow[i]) {
			continue;
		}
		if (changes < limit) {
			at[changes] = i;
			to[changes] = in_state_arg[i];
		}
		changes++;
	}
	peak = MAX(peak, changes);
	if (changes > limit) {
		return false;
	}
	counts[slot] = changes;
	recorded[slot] = in_tick;
	for (int i = 0; i < changes; i++) {
		shadow[at[i]] = to[i];
	}
	return true;
}

bool DeltaHistory::restore(int64_t in_tick, int64_t *in_state_arg) {
	if (!started || in_tick < base_tick) {
		return false;
	}
	for (int64_t t = base_tick; t < in_tick; t++) {
		if (!is_recorded(t)) {
			return false;
		}
	}
	memcpy(in_state_arg, base.ptr(), size_t(slots) * sizeof(int64_t));
	for (int64_t t = base_tick; t < in_tick; t++) {
		apply(t, in_state_arg);
	}
	memcpy(shadow.ptr(), in_state_arg, size_t(slots) * sizeof(int64_t));
	return true;
}

void DeltaHistory::settle(int64_t in_tick) {
	while (base_tick < in_tick && is_recorded(base_tick)) {
		apply(base_tick, base.ptr());
		base_tick++;
	}
}

const int64_t *DeltaHistory::get_settled(int64_t in_tick) const {
	return started && in_tick == base_tick ? base.ptr() : nullptr;
}

int64_t DeltaHistory::get_byte_count() const {
	const int64_t states = int64_t(base.size() + shadow.size()) * int64_t(sizeof(int64_t));
	const int64_t entries = int64_t(entry_slots.size()) * int64_t(sizeof(int32_t)) + int64_t(entry_values.size()) * int64_t(sizeof(int64_t));
	return states + entries + int64_t(counts.size()) * int64_t(sizeof(int32_t)) + int64_t(recorded.size()) * int64_t(sizeof(int64_t));
}
