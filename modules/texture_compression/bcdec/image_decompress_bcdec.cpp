/**************************************************************************/
/*  image_decompress_bcdec.cpp                                            */

#include "image_decompress_bcdec.h"

#include "core/os/os.h"
#include "core/string/print_string.h"

#define BCDEC_IMPLEMENTATION
#include <plugins/misc/bcdec.h>

namespace {

constexpr int MAX_PIXEL_SIZE = 6; // BC6H decodes to three half floats.

void decode_bc6h_signed(const void *in_block, void *r_pixels, int in_pitch) {
	bcdec_bc6h_half(in_block, r_pixels, in_pitch, true);
}

void decode_bc6h_unsigned(const void *in_block, void *r_pixels, int in_pitch) {
	bcdec_bc6h_half(in_block, r_pixels, in_pitch, false);
}

struct BlockFormat {
	Image::Format source;
	Image::Format target;
	void (*decode)(const void *, void *, int);
	int block_size;
	int pixel_size;
	int component_size; // The decoder counts its pitch in components.
};

constexpr BlockFormat BLOCK_FORMATS[] = {
	{ Image::FORMAT_DXT1, Image::FORMAT_RGBA8, bcdec_bc1, BCDEC_BC1_BLOCK_SIZE, 4, 1 },
	{ Image::FORMAT_DXT3, Image::FORMAT_RGBA8, bcdec_bc2, BCDEC_BC2_BLOCK_SIZE, 4, 1 },
	{ Image::FORMAT_DXT5, Image::FORMAT_RGBA8, bcdec_bc3, BCDEC_BC3_BLOCK_SIZE, 4, 1 },
	{ Image::FORMAT_DXT5_RA_AS_RG, Image::FORMAT_RGBA8, bcdec_bc3, BCDEC_BC3_BLOCK_SIZE, 4, 1 },
	{ Image::FORMAT_RGTC_R, Image::FORMAT_R8, bcdec_bc4, BCDEC_BC4_BLOCK_SIZE, 1, 1 },
	{ Image::FORMAT_RGTC_RG, Image::FORMAT_RG8, bcdec_bc5, BCDEC_BC5_BLOCK_SIZE, 2, 1 },
	{ Image::FORMAT_BPTC_RGBFU, Image::FORMAT_RGBH, decode_bc6h_unsigned, BCDEC_BC6H_BLOCK_SIZE, 6, 2 },
	{ Image::FORMAT_BPTC_RGBF, Image::FORMAT_RGBH, decode_bc6h_signed, BCDEC_BC6H_BLOCK_SIZE, 6, 2 },
	{ Image::FORMAT_BPTC_RGBA, Image::FORMAT_RGBA8, bcdec_bc7, BCDEC_BC7_BLOCK_SIZE, 4, 1 },
};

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
	int pitch;
	int columns;
	int rows;
};

// A block that hangs over the edge is decoded aside and cropped.
void decode_tile(const BlockFormat &in_format, const uint8_t *in_block, const Tile &in_tile) {
	if (in_tile.columns == 4 && in_tile.rows == 4) {
		in_format.decode(in_block, in_tile.pixels, in_tile.pitch / in_format.component_size);
		return;
	}
	alignas(4) uint8_t whole[4 * 4 * MAX_PIXEL_SIZE];
	const int whole_pitch = 4 * in_format.pixel_size;
	in_format.decode(in_block, whole, whole_pitch / in_format.component_size);
	for (int row = 0; row < in_tile.rows; row++) {
		memcpy(in_tile.pixels + row * in_tile.pitch, whole + row * whole_pitch, in_tile.columns * in_format.pixel_size);
	}
}

void decompress_level(const BlockFormat &in_format, const uint8_t *in_blocks, uint8_t *r_pixels, Size2i in_size) {
	const int pitch = in_size.width * in_format.pixel_size;
	for (int y = 0; y < in_size.height; y += 4) {
		for (int x = 0; x < in_size.width; x += 4) {
			uint8_t *corner = r_pixels + size_t(y) * pitch + x * in_format.pixel_size;
			decode_tile(in_format, in_blocks, { corner, pitch, MIN(4, in_size.width - x), MIN(4, in_size.height - y) });
			in_blocks += in_format.block_size;
		}
	}
}

} // namespace

void image_decompress_bcdec(Image *in_image_arg) {
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();

	const Image::Format source_format = in_image_arg->get_format();
	const BlockFormat *format = find_format(source_format);
	RETURN_IF_NULL_MSG(format, "bcdec: Can't decompress unknown format: " + Image::get_format_name(source_format) + ".");

	const int width = in_image_arg->get_width();
	const int height = in_image_arg->get_height();
	const bool mipmaps = in_image_arg->has_mipmaps();
	const int last_level = mipmaps ? Image::get_image_required_mipmaps(width, height, format->target) : 0;

	Vector<uint8_t> data;
	data.resize(Image::get_image_data_size(width, height, format->target, mipmaps));
	uint8_t *pixels = data.ptrw();
	const uint8_t *blocks = in_image_arg->ptr();

	for (int i = 0; i <= last_level; i++) {
		int level_width = 0;
		int level_height = 0;
		const int64_t to = Image::get_image_mipmap_offset_and_dimensions(width, height, format->target, i, level_width, level_height);
		const int64_t from = Image::get_image_mipmap_offset(width, height, source_format, i);
		decompress_level(*format, blocks + from, pixels + to, Size2i(level_width, level_height));
	}

	in_image_arg->set_data(width, height, mipmaps, format->target, data);
	if (source_format == Image::FORMAT_DXT5_RA_AS_RG) {
		in_image_arg->convert_ra_rgba8_to_rg();
	}

	print_verbose(vformat("bcdec: Decompression of a %dx%d %s image with %d mipmaps took %d ms.",
			in_image_arg->get_width(), in_image_arg->get_height(), Image::get_format_name(source_format), in_image_arg->get_mipmap_count(), OS::get_singleton()->get_ticks_msec() - start_time));
}
