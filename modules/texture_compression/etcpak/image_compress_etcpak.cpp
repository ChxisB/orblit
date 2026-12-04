/**************************************************************************/
/*  image_compress_etcpak.cpp                                             */

#include "image_compress_etcpak.h"

#ifdef ETCPAK_COMPRESS_ENABLED

#include "core/os/os.h"
#include "core/string/print_string.h"

#include <ProcessDxtc.hpp>
#include <ProcessRGB.hpp>

namespace {

void compress_etc2_rgb(const uint32_t *in_pixels, uint64_t *r_blocks, uint32_t in_count, size_t in_width) {
	CompressEtc2Rgb(in_pixels, r_blocks, in_count, in_width, true);
}

void compress_etc2_rgba(const uint32_t *in_pixels, uint64_t *r_blocks, uint32_t in_count, size_t in_width) {
	CompressEtc2Rgba(in_pixels, r_blocks, in_count, in_width, true);
}

struct Encoder {
	Image::Format format;
	bool ra_as_rg;
	void (*compress)(const uint32_t *, uint64_t *, uint32_t, size_t);
};

// In the order of EtcpakType. Everything before DXT1 is an ETC format.
constexpr Encoder ENCODERS[] = {
	{ Image::FORMAT_ETC, false, CompressEtc1Rgb },
	{ Image::FORMAT_ETC2_RGB8, false, compress_etc2_rgb },
	{ Image::FORMAT_ETC2_RGBA8, false, compress_etc2_rgba },
	{ Image::FORMAT_ETC2_RA_AS_RG, true, compress_etc2_rgba },
	{ Image::FORMAT_ETC2_R11, false, CompressEacR },
	{ Image::FORMAT_ETC2_RG11, false, CompressEacRg },
	{ Image::FORMAT_DXT1, false, CompressBc1 },
	{ Image::FORMAT_DXT5, false, CompressBc3 },
	{ Image::FORMAT_DXT5_RA_AS_RG, true, CompressBc3 },
	{ Image::FORMAT_RGTC_R, false, CompressBc4 },
	{ Image::FORMAT_RGTC_RG, false, CompressBc5 },
};
static_assert(std_size(ENCODERS) == size_t(EtcpakType::ETCPAK_TYPE_RGTC_RG) + 1);

// In the order of Image::UsedChannels.
constexpr EtcpakType ETC2_BY_CHANNELS[] = {
	EtcpakType::ETCPAK_TYPE_ETC2,
	EtcpakType::ETCPAK_TYPE_ETC2_ALPHA,
	EtcpakType::ETCPAK_TYPE_ETC2_R,
	EtcpakType::ETCPAK_TYPE_ETC2_RG,
	EtcpakType::ETCPAK_TYPE_ETC2,
	EtcpakType::ETCPAK_TYPE_ETC2_ALPHA,
};
constexpr EtcpakType BC_BY_CHANNELS[] = {
	EtcpakType::ETCPAK_TYPE_DXT1,
	EtcpakType::ETCPAK_TYPE_DXT5,
	EtcpakType::ETCPAK_TYPE_RGTC_R,
	EtcpakType::ETCPAK_TYPE_RGTC_RG,
	EtcpakType::ETCPAK_TYPE_DXT1,
	EtcpakType::ETCPAK_TYPE_DXT5,
};

// Anything past RGBA is compressed as RGBA.
EtcpakType type_for(const EtcpakType (&in_by_channels)[6], Image::UsedChannels in_channels) {
	return in_by_channels[MIN(uint32_t(in_channels), uint32_t(Image::USED_CHANNELS_RGBA))];
}

// Repeats the last column and the last row of a level out to whole blocks.
Vector<uint32_t> pad_to_blocks(const uint32_t *in_pixels, Size2i in_size, Size2i in_padded) {
	Vector<uint32_t> padded;
	padded.resize(in_padded.width * in_padded.height);
	uint32_t *to = padded.ptrw();
	for (int y = 0; y < in_padded.height; y++) {
		const uint32_t *row = in_pixels + in_size.width * MIN(y, in_size.height - 1);
		for (int x = 0; x < in_padded.width; x++) {
			to[in_padded.width * y + x] = row[MIN(x, in_size.width - 1)];
		}
	}
	return padded;
}

void compress_level(const Encoder &in_encoder, const Image &in_image, int in_level, uint64_t *r_blocks) {
	int64_t offset = 0;
	int64_t size = 0;
	Size2i visible;
	in_image.get_mipmap_offset_size_and_dimensions(in_level, offset, size, visible.width, visible.height);
	const uint32_t *pixels = reinterpret_cast<const uint32_t *>(in_image.ptr() + offset);

	const Size2i padded((visible.width + 3) & ~3, (visible.height + 3) & ~3);
	Vector<uint32_t> smeared;
	if (padded != visible) {
		smeared = pad_to_blocks(pixels, visible, padded);
		pixels = smeared.ptr();
	}
	in_encoder.compress(pixels, r_blocks, padded.width * padded.height / 16, padded.width);
}

} // namespace

void _compress_etc1(Image *out_img) {
	_compress_etcpak(EtcpakType::ETCPAK_TYPE_ETC1, out_img);
}

void _compress_etc2(Image *out_img, Image::UsedChannels in_channels_arg) {
	_compress_etcpak(type_for(ETC2_BY_CHANNELS, in_channels_arg), out_img);
}

void _compress_bc(Image *out_img, Image::UsedChannels in_channels_arg) {
	_compress_etcpak(type_for(BC_BY_CHANNELS, in_channels_arg), out_img);
}

void _compress_etcpak(EtcpakType in_compress_type, Image *out_img) {
	if (out_img->is_compressed()) {
		return;
	}
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();

	out_img->convert(Image::FORMAT_RGBA8);
	RETURN_IF_MSG(size_t(in_compress_type) >= std_size(ENCODERS), "Invalid or unsupported etcpak compression format, not ETC or DXT.");
	const Encoder &encoder = ENCODERS[size_t(in_compress_type)];
	if (encoder.ra_as_rg) {
		out_img->convert_rg_to_ra_rgba8();
	}
	// etcpak reads BGRA for the ETC formats.
	if (in_compress_type < EtcpakType::ETCPAK_TYPE_DXT1) {
		out_img->convert_rgba8_to_bgra8();
	}

	// The top level of a block format has to be whole 4x4 blocks. Lower levels
	// can be any size, as only the texels inside them are sampled.
	const bool mipmaps = out_img->has_mipmaps();
	const int width = (out_img->get_width() + 3) & ~3;
	const int height = (out_img->get_height() + 3) & ~3;
	if (out_img->get_width() != width || out_img->get_height() != height) {
		out_img->resize(width, height, Image::INTERPOLATE_NEAREST);
	}

	Vector<uint8_t> data;
	data.resize(Image::get_image_data_size(width, height, encoder.format, mipmaps));
	uint8_t *blocks = data.ptrw();

	const int last_level = mipmaps ? Image::get_image_required_mipmaps(width, height, encoder.format) : 0;
	for (int i = 0; i <= last_level; i++) {
		const int64_t offset = Image::get_image_mipmap_offset(width, height, encoder.format, i);
		// etcpak writes whole 64-bit words.
		RETURN_IF(offset % 8 != 0);
		compress_level(encoder, *out_img, i, reinterpret_cast<uint64_t *>(blocks + offset));
	}

	out_img->set_data(width, height, mipmaps, encoder.format, data);

	print_verbose(vformat("etcpak: Encoding took %d ms.", OS::get_singleton()->get_ticks_msec() - start_time));
}
#endif // ETCPAK_COMPRESS_ENABLED
