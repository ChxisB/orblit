/**************************************************************************/
/*  swarm_source.h                                                        */

#pragma once

#include "swarm_query.h"

// A field written "Component.field", found in a world, so a loop reads it from a span without a lookup.
struct SwarmSource {
	ComponentId component = INVALID_COMPONENT;
	SwarmFieldType type = FIELD_FLOAT;
	// The column of the component in a span.
	uint32_t column = 0;
	uint32_t component_size = 0;
	uint32_t field_offset = 0;

	// The bit of a field type in the `in_accepted` mask of `find`.
	[[nodiscard]] static constexpr uint32_t type_bit(SwarmFieldType in_type_arg) { return 1u << in_type_arg; }

	// Looks up `in_text`, or says why it cannot be used. `in_accepted` has a bit for each field type that fits.
	// The column is left for the caller, who knows the order of the query.
	[[nodiscard]] static String find(const SwarmWorld &in_world, const String &in_text, uint32_t in_accepted, SwarmSource &out_source);

	// Sets the column to the place of the component in `out_terms.with`, adding the component when it is not
	// there yet.
	void bind(SwarmQueryTerms &out_terms);
};
