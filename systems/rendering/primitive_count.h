/**************************************************************************/
/*  primitive_count.h                                                     */

#pragma once

#include "core/typedefs.h"
#include "systems/rendering/rendering_system_enums.h"

// Both renderers report how many primitives a draw made. A strip shares its
// first points between primitives, so the count is not a plain division.
_FORCE_INLINE_ uint32_t indices_to_primitives(RenderingSystemEnums::PrimitiveType in_primitive, uint32_t in_indices_arg) {
	static const uint32_t divisor[RenderingSystemEnums::PRIMITIVE_MAX] = { 1, 2, 1, 3, 1 };
	static const uint32_t subtractor[RenderingSystemEnums::PRIMITIVE_MAX] = { 0, 0, 1, 0, 2 };
	return (in_indices_arg - subtractor[in_primitive]) / divisor[in_primitive];
}
