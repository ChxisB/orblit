/**************************************************************************/
/*  swarm_template.h                                                      */

#pragma once

#include "swarm_world.h"

#include "core/io/resource.h"
#include "core/variant/dictionary.h"

// A recipe for a mote: component names mapped to the values that differ from the defaults. A value is a
// Dictionary of field name to value, and an empty one for a tag or a component that keeps its defaults. It
// saves in the resource format, so a scene can hold one.
class SwarmTemplate final : public Resource {
	ORBLIT_CLASS(SwarmTemplate, Resource);

	Dictionary components;

protected:
	static void register_members();

public:
	// The most motes one call makes, so a bad count cannot use up the memory.
	static constexpr uint32_t MAX_SPAWN = 1 << 24;

	void set_components(const Dictionary &in_components);
	[[nodiscard]] Dictionary get_components() const { return components; }

	// Appends `in_count` motes to `out_motes`. The names and values are checked and encoded once, so the cost
	// of each mote is the cost of making it. Refused, with the reason printed and nothing made, when a
	// component or field does not exist, a value has the wrong type, or the world is locked.
	bool spawn(SwarmWorld &in_world, uint32_t in_count, LocalVector<MoteId> &out_motes) const;
	// The same for a script. Returns the ids, or an empty array when it was refused.
	PackedInt64Array script_spawn(const Ref<SwarmWorld> &in_world, int64_t in_count) const;
};
