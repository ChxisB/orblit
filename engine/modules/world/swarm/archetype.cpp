/**************************************************************************/
/*  archetype.cpp                                                         */

#include "archetype.h"

Archetype::Archetype(const ComponentSet &p_set, const ComponentRegistry &p_registry) :
		set(p_set) {
	columns.reserve(set.size());
	for (uint32_t i = 0; i < set.size(); i++) {
		columns.push_back(SwarmColumn(p_registry.get(set.get(i))));
	}
}

void Archetype::_grow() {
	CRASH_COND_MSG(capacity > UINT32_MAX / 2, "An archetype is full.");
	const uint32_t next = capacity == 0 ? 16 : capacity * 2;
	for (SwarmColumn &column : columns) {
		column.resize(capacity, next);
	}
	capacity = next;
}

uint32_t Archetype::add_row(MoteId p_mote) {
	const uint32_t row = motes.size();
	if (row == capacity) {
		_grow();
	}
	for (SwarmColumn &column : columns) {
		column.write_default(row);
	}
	motes.push_back(p_mote);
	return row;
}

MoteId Archetype::remove_row(uint32_t p_row) {
	const uint32_t last = motes.size() - 1;
	MoteId moved;
	if (p_row != last) {
		for (SwarmColumn &column : columns) {
			column.copy_row(p_row, last);
		}
		moved = motes[last];
		motes[p_row] = moved;
	}
	motes.resize(last);
	return moved;
}

void Archetype::copy_shared_row(uint32_t p_row, const Archetype &p_source, uint32_t p_source_row) {
	uint32_t mine = 0;
	uint32_t theirs = 0;
	while (mine < set.size() && theirs < p_source.set.size()) {
		const ComponentId a = set.get(mine);
		const ComponentId b = p_source.set.get(theirs);
		if (a == b) {
			columns[mine].copy_row_from(p_row, p_source.columns[theirs], p_source_row);
		}
		mine += a <= b ? 1 : 0;
		theirs += b <= a ? 1 : 0;
	}
}
