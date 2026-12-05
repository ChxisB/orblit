/**************************************************************************/
/*  rollback_random.cpp                                                   */

#include "rollback_random.h"

uint64_t RollbackRandom::next(int64_t &out_slot) {
	// One step of a 64 bit counter mixer. All integer math, so it matches everywhere.
	const uint64_t counter = uint64_t(out_slot) + 0x9E3779B97F4A7C15ULL;
	out_slot = int64_t(counter);
	uint64_t z = counter;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}

int64_t RollbackRandom::next_below(int64_t &out_slot, int64_t in_bound) {
	if (in_bound < 1) {
		return 0;
	}
	return int64_t(next(out_slot) % uint64_t(in_bound));
}
