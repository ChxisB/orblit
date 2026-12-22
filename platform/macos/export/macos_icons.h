/**************************************************************************/
/*  macos_icons.h                                                         */

#pragma once

#include "core/io/image.h"

// The .icns file that macOS shows for an application bundle. It holds one chunk
// per size. Large sizes are PNG. The two small ones are compressed RGB plus a
// raw alpha chunk.

// Appends one color channel of a square RGBA8 image in packbits form.
void macos_packbits_encode_channel(const Vector<uint8_t> &in_rgba, int in_channel, int in_side, Vector<uint8_t> &r_data);

// `in_icon` is left alone. Each size is resized from a copy of it.
[[nodiscard]] Vector<uint8_t> macos_build_icns(const Ref<Image> &in_icon, Image::Interpolation in_interpolation);
