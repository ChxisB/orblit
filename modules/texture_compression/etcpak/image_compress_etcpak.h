/**************************************************************************/
/*  image_compress_etcpak.h                                               */

#pragma once

#ifdef ETCPAK_COMPRESS_ENABLED

#include "core/io/image.h"

enum class EtcpakType {
	ETCPAK_TYPE_ETC1,
	ETCPAK_TYPE_ETC2,
	ETCPAK_TYPE_ETC2_ALPHA,
	ETCPAK_TYPE_ETC2_RA_AS_RG,
	ETCPAK_TYPE_ETC2_R,
	ETCPAK_TYPE_ETC2_RG,
	ETCPAK_TYPE_DXT1,
	ETCPAK_TYPE_DXT5,
	ETCPAK_TYPE_DXT5_RA_AS_RG,
	ETCPAK_TYPE_RGTC_R,
	ETCPAK_TYPE_RGTC_RG,
};

void _compress_etc1(Image *out_img);
void _compress_etc2(Image *out_img, Image::UsedChannels in_channels_arg);
void _compress_bc(Image *out_img, Image::UsedChannels in_channels_arg);

void _compress_etcpak(EtcpakType in_compress_type, Image *out_img);

#endif // ETCPAK_COMPRESS_ENABLED
