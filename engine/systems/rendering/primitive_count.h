/**************************************************************************/
/*  primitive_count.h                                                     */

#pragma once

#include "core/typedefs.h"
#include "systems/rendering/rendering_system_enums.h"

// Both renderers report how many primitives a draw made. A strip shares its
// first points between primitives, so the count is not a plain division.
_FORCE_INLINE_ uint32_t indices_to_primitives(RSE::PrimitiveType p_primitive, uint32_t p_indices) {
	static const uint32_t divisor[RSE::PRIMITIVE_MAX] = { 1, 2, 1, 3, 1 };
	static const uint32_t subtractor[RSE::PRIMITIVE_MAX] = { 0, 0, 1, 0, 2 };
	return (p_indices - subtractor[p_primitive]) / divisor[p_primitive];
}
