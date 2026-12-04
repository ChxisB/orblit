/**************************************************************************/
/*  smoothing.h                                                           */

#pragma once

#include "core/math/math_funcs.h"

// The share of the remaining distance to cover this frame. A frame that lasts twice as long covers the same ground in
// one step as two shorter frames do, so the frame rate does not change where the motion ends up.
// A speed of zero or less means no smoothing: the whole distance at once.
[[nodiscard]] inline float smooth_factor(float in_speed, float in_delta_arg) {
	return in_speed <= 0.0f ? 1.0f : 1.0f - Math::exp(-in_speed * in_delta_arg);
}
