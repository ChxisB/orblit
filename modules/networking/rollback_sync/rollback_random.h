/**************************************************************************/
/*  rollback_random.h                                                     */

#pragma once

#include "core/typedefs.h"

// A stream of random numbers that lives in one slot of the state. The slot
// rolls back and saves with everything else, so a replayed tick draws the
// same numbers. Seed the slot with any value before the first tick.
class RollbackRandom {
public:
	// The next 64 bits of the stream held in `out_slot`.
	static uint64_t next(int64_t &out_slot);
	// A value from 0 up to but not including `in_bound`, or 0 for a bound under 1.
	// The slight bias of a remainder is of no use to a game.
	static int64_t next_below(int64_t &out_slot, int64_t in_bound);
};
