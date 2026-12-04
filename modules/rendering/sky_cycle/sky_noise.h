/**************************************************************************/
/*  sky_noise.h                                                           */

#pragma once

#include "core/io/image.h"

// The noise the clouds are cut from, baked once on the CPU. It tiles, so the
// shader can scroll it with the wind and never meet an edge. Each channel is
// the sum of four octaves of value noise, and the two channels are
// independent. Red is the shape of the cumulus. Green is the fine detail that
// erodes it and the streaks of the thin high cloud.
namespace SkyNoise {

// The largest side a bake accepts. The cloud layer needs far less than this.
constexpr int MAX_SIZE = 1024;

// A `in_size_arg` by `in_size_arg` image of two 8 bit channels, with mipmaps. The same
// seed gives the same bytes. A size that is not a power of two between 1 and
// MAX_SIZE gives a null reference.
[[nodiscard]] Ref<Image> bake(int in_size_arg, uint32_t in_seed);

} // namespace SkyNoise
