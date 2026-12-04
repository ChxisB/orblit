/**************************************************************************/
/*  webp_common.h                                                         */

#pragma once

#include "core/io/image.h"

namespace WebPCommon {
// Given an image, pack this data into a WebP file.
Vector<uint8_t> _webp_lossy_pack(const Ref<Image> &in_image_arg, float in_quality);
Vector<uint8_t> _webp_lossless_pack(const Ref<Image> &in_image_arg);
// Helper function for those above.
Vector<uint8_t> _webp_packer(const Ref<Image> &in_image_arg, float in_quality, bool in_lossless);
// Given a WebP file, unpack it into an image.
Ref<Image> _webp_unpack(const Vector<uint8_t> &in_buffer_arg);
Error webp_load_image_from_buffer(Image *in_image_arg, const uint8_t *in_buffer_arg, int in_buffer_len);
} //namespace WebPCommon
