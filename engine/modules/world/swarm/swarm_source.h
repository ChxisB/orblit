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

	// The bit of a field type in the `p_accepted` mask of `find`.
	[[nodiscard]] static constexpr uint32_t type_bit(SwarmFieldType p_type) { return 1u << p_type; }

	// Looks up `p_text`, or says why it cannot be used. `p_accepted` has a bit for each field type that fits.
	// The column is left for the caller, who knows the order of the query.
	[[nodiscard]] static String find(const SwarmWorld &p_world, const String &p_text, uint32_t p_accepted, SwarmSource &r_source);

	// Sets the column to the place of the component in `r_terms.with`, adding the component when it is not
	// there yet.
	void bind(SwarmQueryTerms &r_terms);
};
