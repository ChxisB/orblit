/**************************************************************************/
/*  image_saver_dds.h                                                     */

#pragma once

#include "core/io/image.h"

Error save_dds(const String &in_path, const Ref<Image> &in_img);
Vector<uint8_t> save_dds_buffer(const Ref<Image> &in_img);
