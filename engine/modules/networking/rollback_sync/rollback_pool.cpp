/**************************************************************************/
/*  rollback_pool.cpp                                                     */

#include "rollback_pool.h"

Error RollbackPool::validate(int p_base, int p_capacity, int p_fields, int p_slots) {
	if (p_base < 0 || p_capacity < 1 || p_capacity > MAX_CAPACITY || p_fields < 0 || p_fields > MAX_FIELDS) {
		return ERR_INVALID_PARAMETER;
	}
	// Widened, so a huge capacity cannot wrap round.
	const int64_t end = int64_t(p_base) + int64_t(p_capacity) * (1 + p_fields);
	return end <= p_slots ? OK : ERR_INVALID_PARAMETER;
}

bool RollbackPool::overlaps(const RollbackPool &p_other) const {
	return base < p_other.get_end() && p_other.base < get_end();
}

bool RollbackPool::is_alive(const int64_t *p_state, int p_index) const {
	return p_index >= 0 && p_index < capacity && p_state[base + p_index * get_record_size()] != 0;
}

int RollbackPool::get_slot(int p_index, int p_field) const {
	if (p_index < 0 || p_index >= capacity || p_field < 0 || p_field >= fields) {
		return -1;
	}
	return base + p_index * get_record_size() + 1 + p_field;
}

int RollbackPool::spawn(int64_t *p_state) const {
	for (int i = 0; i < capacity; i++) {
		int64_t *record = p_state + base + i * get_record_size();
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

void RollbackPool::despawn(int64_t *p_state, int p_index) const {
	if (p_index >= 0 && p_index < capacity) {
		p_state[base + p_index * get_record_size()] = 0;
	}
}
