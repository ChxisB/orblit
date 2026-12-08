/**************************************************************************/
/*  archetype.h                                                           */

#pragma once

#include "mote_id.h"
#include "swarm_column.h"

// All the motes that have exactly one set of components. Each component has one column and a mote's
// values sit at the same row in every column, so a system reads a component for a whole table as one
// run of memory. Rows stay packed. Removing a mote moves the last row into its place.
//
// A pointer into a column is good until the table next gains or loses a mote.
class Archetype final {
	ComponentSet set;
	LocalVector<SwarmColumn> columns;
	LocalVector<MoteId> motes;
	uint32_t capacity = 0;

	void _grow();

public:
	Archetype(const ComponentSet &in_set_arg, const ComponentRegistry &in_registry);

	[[nodiscard]] const ComponentSet &get_set() const { return set; }
	[[nodiscard]] uint32_t get_count() const { return motes.size(); }
	// One id per row, in row order.
	[[nodiscard]] const MoteId *get_motes() const { return motes.ptr(); }

	// The column of a component, which is also its position in the set. -1 when the table has none.
	[[nodiscard]] int find_column(ComponentId in_component) const { return set.find(in_component); }
	[[nodiscard]] uint32_t get_column_stride(int in_column) const { return columns[in_column].get_stride(); }
	// The first value of a column. nullptr for a tag, and for a table with no rows yet.
	[[nodiscard]] uint8_t *get_column_data(int in_column) { return columns[in_column].get_data(); }
	[[nodiscard]] const uint8_t *get_column_data(int in_column) const { return columns[in_column].get_data(); }

	// The value of one component for one row, or nullptr for a tag.
	[[nodiscard]] uint8_t *get_value(int in_column, uint32_t in_row_arg) { return columns[in_column].get_row(in_row_arg); }
	[[nodiscard]] const uint8_t *get_value(int in_column, uint32_t in_row_arg) const { return columns[in_column].get_row(in_row_arg); }

	// Puts `in_mote` in a new last row holding the default of every component, and returns the row.
	uint32_t add_row(MoteId in_mote);
	// Fills the row from the last one. Returns the mote that now sits in `in_row_arg`, or an invalid id when the
	// row removed was the last one. The world uses it to fix that mote's address.
	MoteId remove_row(uint32_t in_row_arg);
	// Copies the value of every component both tables have.
	void copy_shared_row(uint32_t in_row_arg, const Archetype &in_source, uint32_t in_source_row);
};
