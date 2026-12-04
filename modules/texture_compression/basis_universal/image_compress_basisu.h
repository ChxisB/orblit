/**************************************************************************/
/*  image_compress_basisu.h                                               */

#pragma once

#include "core/io/image.h"

enum BasisDecompressFormat {
	BASIS_DECOMPRESS_RG,
	BASIS_DECOMPRESS_RGB,
	BASIS_DECOMPRESS_RGBA,
	BASIS_DECOMPRESS_RG_AS_RA,
	BASIS_DECOMPRESS_R,
	BASIS_DECOMPRESS_HDR_RGB,
	BASIS_DECOMPRESS_MAX
};
constexpr uint32_t BASIS_DECOMPRESS_FLAG_KTX2 = 1 << 31;

void basis_universal_init();

#ifdef TOOLS_ENABLED
Vector<uint8_t> basis_universal_packer(const Ref<Image> &in_image_arg, Image::UsedChannels in_channels_arg, const Image::BasisUniversalPackerParams &in_basisu_params);
#endif

Ref<Image> basis_universal_unpacker_ptr(const uint8_t *in_data_arg, int in_size_arg);
Ref<Image> basis_universal_unpacker(const Vector<uint8_t> &in_buffer_arg);
