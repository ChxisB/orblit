/**************************************************************************/
/*  swarm_column.h                                                        */

#pragma once

#include "component_registry.h"

// One component's values for every mote in an archetype, side by side in one block. The block is
// aligned, so a system can walk it with vector loads. A tag has no storage and every call is a no-op.
// The archetype owns the row count and the capacity. A column only holds the bytes.
class SwarmColumn final {
	uint8_t *data = nullptr;
	uint32_t stride = 0;
	uint32_t align = 1;
	LocalVector<uint8_t> defaults;

	void _release();

public:
	explicit SwarmColumn(const SwarmComponent &p_component);
	// The five special members are written together because the column owns raw aligned memory. It can
	// move and it cannot copy, so one block never has two owners.
	~SwarmColumn() { _release(); }
	SwarmColumn(const SwarmColumn &) = delete;
	SwarmColumn &operator=(const SwarmColumn &) = delete;
	SwarmColumn(SwarmColumn &&p_other) noexcept;
	SwarmColumn &operator=(SwarmColumn &&p_other) noexcept;

	[[nodiscard]] uint32_t get_stride() const { return stride; }
	// The first value, or nullptr for a tag and for a column with no room yet.
	[[nodiscard]] uint8_t *get_data() { return data; }
	[[nodiscard]] const uint8_t *get_data() const { return data; }
	[[nodiscard]] uint8_t *get_row(uint32_t p_row) { return data + size_t(p_row) * stride; }
	[[nodiscard]] const uint8_t *get_row(uint32_t p_row) const { return data + size_t(p_row) * stride; }

	// Makes room for `p_new_capacity` rows and keeps the first `p_old_capacity` of them.
	void resize(uint32_t p_old_capacity, uint32_t p_new_capacity);
	void write_default(uint32_t p_row);
	void copy_row(uint32_t p_to, uint32_t p_from);
	void copy_row_from(uint32_t p_to, const SwarmColumn &p_source, uint32_t p_from);
};
