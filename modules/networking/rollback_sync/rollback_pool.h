/**************************************************************************/
/*  rollback_pool.h                                                       */

#pragma once

#include "core/error/error_list.h"
#include "core/typedefs.h"

// A fixed number of records in a stretch of the state. A record is a live flag
// and then its fields. The flags live in the state, so a spawn or a despawn
// rolls back with the tick that made it. A spawn takes the lowest free place,
// so every peer picks the same one.
struct RollbackPool {
	static constexpr int MAX_CAPACITY = 4096;
	static constexpr int MAX_FIELDS = 64;

	int base = 0;
	int capacity = 0;
	int fields = 0;

	// OK when a pool of this shape fits in `in_slots` slots.
	static Error validate(int in_base, int in_capacity, int in_fields, int in_slots);

	int get_record_size() const { return 1 + fields; }
	int get_end() const { return base + capacity * get_record_size(); }
	bool overlaps(const RollbackPool &in_other) const;

	bool is_alive(const int64_t *in_state_arg, int in_index) const;
	// The slot of a field of a record, or -1 when either is out of range.
	int get_slot(int in_index, int in_field) const;

	// Takes the lowest free place and clears its fields. Returns -1 when full.
	int spawn(int64_t *in_state_arg) const;
	void despawn(int64_t *in_state_arg, int in_index) const;
};
