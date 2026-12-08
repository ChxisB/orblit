/**************************************************************************/
/*  component_set.h                                                       */

#pragma once

#include "core/containers/local_vector.h"

using ComponentId = uint32_t;
constexpr ComponentId INVALID_COMPONENT = UINT32_MAX;

// The components a mote has, as a sorted list with no repeats. Two sets with the same members compare
// equal and hash the same, so the world can use a set as the key of an archetype. A set never changes.
// Adding or removing a member makes a new set.
class ComponentSet final {
	LocalVector<ComponentId> ids;
	uint32_t hash_value = 0;

public:
	ComponentSet() = default;
	// Sorts `p_ids` and drops repeats, so a caller can pass them in any order.
	explicit ComponentSet(const LocalVector<ComponentId> &p_ids);

	[[nodiscard]] uint32_t size() const { return ids.size(); }
	[[nodiscard]] ComponentId get(uint32_t p_index) const { return ids[p_index]; }
	// The position of `p_component` in the sorted list, or -1.
	[[nodiscard]] int find(ComponentId p_component) const;
	[[nodiscard]] bool has(ComponentId p_component) const { return find(p_component) >= 0; }
	[[nodiscard]] ComponentSet with(ComponentId p_component) const;
	[[nodiscard]] ComponentSet without(ComponentId p_component) const;

	[[nodiscard]] uint32_t hash() const { return hash_value; }
	bool operator==(const ComponentSet &p_other) const;
};
