/**************************************************************************/
/*  image_compress_astcenc.h                                              */

#pragma once

#include "core/io/image.h"

#ifdef TOOLS_ENABLED
void _compress_astc(Image *out_img, Image::UsedChannels in_channels_arg, Image::CompressProfile in_profile);
#endif

void _decompress_astc(Image *out_img);
