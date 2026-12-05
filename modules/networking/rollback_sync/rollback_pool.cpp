/**************************************************************************/
/*  rollback_pool.cpp                                                     */

#include "rollback_pool.h"

Error RollbackPool::validate(int in_base, int in_capacity, int in_fields, int in_slots) {
	if (in_base < 0 || in_capacity < 1 || in_capacity > MAX_CAPACITY || in_fields < 0 || in_fields > MAX_FIELDS) {
		return ERR_INVALID_PARAMETER;
	}
	// Widened, so a huge capacity cannot wrap round.
	const int64_t end = int64_t(in_base) + int64_t(in_capacity) * (1 + in_fields);
	return end <= in_slots ? OK : ERR_INVALID_PARAMETER;
}

bool RollbackPool::overlaps(const RollbackPool &in_other) const {
	return base < in_other.get_end() && in_other.base < get_end();
}

bool RollbackPool::is_alive(const int64_t *in_state_arg, int in_index) const {
	return in_index >= 0 && in_index < capacity && in_state_arg[base + in_index * get_record_size()] != 0;
}

int RollbackPool::get_slot(int in_index, int in_field) const {
	if (in_index < 0 || in_index >= capacity || in_field < 0 || in_field >= fields) {
		return -1;
	}
	return base + in_index * get_record_size() + 1 + in_field;
}

int RollbackPool::spawn(int64_t *in_state_arg) const {
	for (int i = 0; i < capacity; i++) {
		int64_t *record = in_state_arg + base + i * get_record_size();
		if (record[0] == 0) {
			for (int f = 0; f <= fields; f++) {
				record[f] = 0;
			}
			record[0] = 1;
			return i;
		}
	}
	return -1;
}

void RollbackPool::despawn(int64_t *in_state_arg, int in_index) const {
	if (in_index >= 0 && in_index < capacity) {
		in_state_arg[base + in_index * get_record_size()] = 0;
	}
}
