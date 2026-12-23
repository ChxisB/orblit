/**************************************************************************/
/*  image_decompress_etcpak.cpp                                           */

#include "image_decompress_etcpak.h"

#include "core/os/os.h"
#include "core/string/print_string.h"

#include <DecodeRGB.hpp>

namespace {

struct BlockFormat {
	Image::Format source;
	void (*decode)(const void *, void *, size_t);
	int block_size;
};

// Every one of these decodes to RGBA8.
constexpr BlockFormat BLOCK_FORMATS[] = {
	{ Image::FORMAT_ETC, DecodeRGBBlock, 8 },
	{ Image::FORMAT_ETC2_RGB8, DecodeRGBBlock, 8 },
	{ Image::FORMAT_ETC2_RGBA8, DecodeRGBABlock, 16 },
	{ Image::FORMAT_ETC2_RA_AS_RG, DecodeRGBABlock, 16 },
	{ Image::FORMAT_ETC2_R11, DecodeRBlock, 8 },
	{ Image::FORMAT_ETC2_RG11, DecodeRGBlock, 16 },
};

constexpr int PIXEL_SIZE = 4;

const BlockFormat *find_format(Image::Format in_source) {
	for (const BlockFormat &format : BLOCK_FORMATS) {
		if (format.source == in_source) {
			return &format;
		}
	}
	return nullptr;
}

// Where one 4x4 block lands, and how much of it is inside the level.
struct Tile {
	uint8_t *pixels;
	int width; // Of the whole level, which is what the decoder calls pitch.
	int columns;
	int rows;
};

// A block that hangs over the edge is decoded aside and cropped.
void decode_tile(const BlockFormat &in_format, const uint8_t *in_block, const Tile &in_tile) {
	if (in_tile.columns == 4 && in_tile.rows == 4) {
		in_format.decode(in_block, in_tile.pixels, in_tile.width);
		return;
	}
	alignas(4) uint8_t whole[4 * 4 * PIXEL_SIZE];
	in_format.decode(in_block, whole, 4);
	for (int row = 0; row < in_tile.rows; row++) {
		memcpy(in_tile.pixels + row * in_tile.width * PIXEL_SIZE, whole + row * 4 * PIXEL_SIZE, in_tile.columns * PIXEL_SIZE);
	}
}

void decompress_level(const BlockFormat &in_format, const uint8_t *in_blocks, uint8_t *r_pixels, Size2i in_size) {
	for (int y = 0; y < in_size.height; y += 4) {
		for (int x = 0; x < in_size.width; x += 4) {
			uint8_t *corner = r_pixels + (size_t(y) * in_size.width + x) * PIXEL_SIZE;
			decode_tile(in_format, in_blocks, { corner, in_size.width, MIN(4, in_size.width - x), MIN(4, in_size.height - y) });
			in_blocks += in_format.block_size;
		}
	}
}

} // namespace

void _decompress_etc(Image *in_image_arg) {
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();

	const Image::Format source_format = in_image_arg->get_format();
	const BlockFormat *format = find_format(source_format);
	RETURN_IF_NULL_MSG(format, vformat("etcpak: Can't decompress image %s with an unknown format: %s.", in_image_arg->get_path(), Image::get_format_name(source_format)));

	const int width = in_image_arg->get_width();
	const int height = in_image_arg->get_height();
	const bool mipmaps = in_image_arg->has_mipmaps();
	const int last_level = mipmaps ? Image::get_image_required_mipmaps(width, height, Image::FORMAT_RGBA8) : 0;

	Vector<uint8_t> data;
	data.resize(Image::get_image_data_size(width, height, Image::FORMAT_RGBA8, mipmaps));
	uint8_t *pixels = data.ptrw();
	const uint8_t *blocks = in_image_arg->ptr();

	for (int i = 0; i <= last_level; i++) {
		int level_width = 0;
		int level_height = 0;
		const int64_t to = Image::get_image_mipmap_offset_and_dimensions(width, height, Image::FORMAT_RGBA8, i, level_width, level_height);
		const int64_t from = Image::get_image_mipmap_offset(width, height, source_format, i);
		decompress_level(*format, blocks + from, pixels + to, Size2i(level_width, level_height));
	}

	in_image_arg->set_data(width, height, mipmaps, Image::FORMAT_RGBA8, data);
	if (source_format == Image::FORMAT_ETC2_RA_AS_RG) {
		in_image_arg->convert_ra_rgba8_to_rg();
	}

	print_verbose(vformat("etcpak: Decompression of %dx%d %s image %s with %d mipmaps took %d ms.",
			in_image_arg->get_width(), in_image_arg->get_height(), Image::get_format_name(source_format), in_image_arg->get_path(), in_image_arg->get_mipmap_count(), OS::get_singleton()->get_ticks_msec() - start_time));
}
