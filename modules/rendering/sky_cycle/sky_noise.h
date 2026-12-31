/**************************************************************************/
/*  sky_noise.h                                                           */

#pragma once

#include "core/io/image.h"

// The noise the clouds are cut from, baked once on the CPU. It tiles, so the
// shader can scroll it with the wind and never meet an edge.
//
// The flat picture says where cloud sits. Each of its channels is the sum of
// four octaves of value noise, and the two are independent. Red is where the
// cumulus stands. Green is the streaks of the thin high cloud.
//
// The volumes give the cumulus its body.
namespace SkyNoise {

// The largest side a bake accepts. The cloud layer needs far less than this.
constexpr int MAX_SIZE = 1024;
constexpr int MAX_VOLUME_SIZE = 128;

// A `in_size_arg` by `in_size_arg` image of two 8 bit channels, with mipmaps. The same
// seed gives the same bytes. A size that is not a power of two between 1 and
// MAX_SIZE gives a null reference.
[[nodiscard]] Ref<Image> bake(int in_size_arg, uint32_t in_seed);

// A tiling cube of two 8 bit channels, `in_size_arg` on a side, ready for an
// ImageTexture3D: one image a slice, then the slices of each mipmap level. Red
// is Perlin-Worley, the billows of a cloud. Green is inverted Worley, which
// carves them. The slices are baked on worker threads. The same seed gives the
// same bytes. A size that is not a power of two between 1 and MAX_VOLUME_SIZE
// gives nothing.
[[nodiscard]] Vector<Ref<Image>> bake_volume(int in_size_arg, uint32_t in_seed);

} // namespace SkyNoise
