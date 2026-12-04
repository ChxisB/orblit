/**************************************************************************/
/*  image_compress_cvtt.h                                                 */

#pragma once

#include "core/io/image.h"

void image_compress_cvtt(Image *in_image_arg, Image::UsedChannels in_channels_arg, Image::BPTCFormat in_bptc_format);
void image_decompress_cvtt(Image *in_image_arg);
