/**************************************************************************/
/*  archetype.cpp                                                         */

#include "archetype.h"

Archetype::Archetype(const ComponentSet &in_set_arg, const ComponentRegistry &in_registry) :
		set(in_set_arg) {
	columns.reserve(set.size());
	for (uint32_t i = 0; i < set.size(); i++) {
		columns.push_back(SwarmColumn(in_registry.get(set.get(i))));
	}
}

void Archetype::_grow() {
	CRASH_IF_MSG(capacity > UINT32_MAX / 2, "An archetype is full.");
	const uint32_t next = capacity == 0 ? 16 : capacity * 2;
	for (SwarmColumn &column : columns) {
		column.resize(capacity, next);
	}
	capacity = next;
}

uint32_t Archetype::add_row(MoteId in_mote) {
	const uint32_t row = motes.size();
	if (row == capacity) {
		_grow();
	}
	for (SwarmColumn &column : columns) {
		column.write_default(row);
	}
	motes.push_back(in_mote);
	return row;
}

MoteId Archetype::remove_row(uint32_t in_row_arg) {
	const uint32_t last = motes.size() - 1;
	MoteId moved;
	if (in_row_arg != last) {
		for (SwarmColumn &column : columns) {
			column.copy_row(in_row_arg, last);
		}
		moved = motes[last];
		motes[in_row_arg] = moved;
	}
	motes.resize(last);
	return moved;
}

void Archetype::copy_shared_row(uint32_t in_row_arg, const Archetype &in_source, uint32_t in_source_row) {
	uint32_t mine = 0;
	uint32_t theirs = 0;
	while (mine < set.size() && theirs < in_source.set.size()) {
		const ComponentId a = set.get(mine);
		const ComponentId b = in_source.set.get(theirs);
		if (a == b) {
			columns[mine].copy_row_from(in_row_arg, in_source.columns[theirs], in_source_row);
		}
		mine += a <= b ? 1 : 0;
		theirs += b <= a ? 1 : 0;
	}
}
