/**************************************************************************/
/*  rts_ai.h                                                              */

#pragma once

#include "core/math/vector3.h"

namespace RtsAi {

// The spot to try for a structure, as an offset from the base. Spots run outward in rings of eight, so the first one
// that fits is the closest. The spacing is how far apart one ring is from the next.
inline Vector3 get_site_offset(int in_index, float in_spacing) {
	static const Vector3 DIRECTIONS[8] = {
		Vector3(1, 0, 0), Vector3(1, 0, 1), Vector3(0, 0, 1), Vector3(-1, 0, 1),
		Vector3(-1, 0, 0), Vector3(-1, 0, -1), Vector3(0, 0, -1), Vector3(1, 0, -1)
	};
	const int index = MAX(in_index, 0);
	return DIRECTIONS[index % 8] * (in_spacing * float(index / 8 + 1));
}

} // namespace RtsAi
