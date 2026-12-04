/**************************************************************************/
/*  image_saver_tinyexr.h                                                 */

#pragma once

#include "core/io/image.h"

Error save_exr(const String &in_path, const Ref<Image> &in_img, bool in_grayscale, bool in_color_image, float in_max_value);
Vector<uint8_t> save_exr_buffer(const Ref<Image> &in_img, bool in_grayscale, bool in_color_image, float in_max_value);
