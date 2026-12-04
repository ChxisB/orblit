/**************************************************************************/
/*  png_driver_common.h                                                   */

#pragma once

#include "core/io/image.h"

namespace PNGDriverCommon {

// Attempt to load png from buffer (in_source, in_size_arg) into in_image_arg
Error png_to_image(const uint8_t *in_source, size_t in_size_arg, bool in_force_linear, Ref<Image> in_image_arg);

// Append in_image_arg, as a png, to in_buffer_arg.
// Contents of in_buffer_arg is unspecified if error returned.
// in_fast is only used internally by the PNGWAV MovieWriter to allow for faster saving, by prioritizing speed over compression.
Error image_to_png(const Ref<Image> &in_image_arg, Vector<uint8_t> &in_buffer_arg, bool in_fast = false);
} // namespace PNGDriverCommon
