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
	// Sorts `in_ids` and drops repeats, so a caller can pass them in any order.
	explicit ComponentSet(const LocalVector<ComponentId> &in_ids);

	[[nodiscard]] uint32_t size() const { return ids.size(); }
	[[nodiscard]] ComponentId get(uint32_t in_index) const { return ids[in_index]; }
	// The position of `in_component` in the sorted list, or -1.
	[[nodiscard]] int find(ComponentId in_component) const;
	[[nodiscard]] bool has(ComponentId in_component) const { return find(in_component) >= 0; }
	[[nodiscard]] ComponentSet with(ComponentId in_component) const;
	[[nodiscard]] ComponentSet without(ComponentId in_component) const;

	[[nodiscard]] uint32_t hash() const { return hash_value; }
	bool operator==(const ComponentSet &in_other) const;
};
