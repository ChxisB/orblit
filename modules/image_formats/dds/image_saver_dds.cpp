/**************************************************************************/
/*  image_saver_dds.cpp                                                   */

#include "image_saver_dds.h"

#include "dds_enums.h"

#include "core/io/file_access.h"
#include "core/io/stream_peer.h"

namespace {

// How one image format is laid out in a file. A format is named by a four
// character code, by a DXGI number, or by the bits each channel takes.
struct PixelLayout {
	Image::Format format;
	DDSFormat dds_format;
	uint32_t four_cc = 0;
	uint32_t dxgi_format = 0;
	uint32_t bit_count = 0;
	uint32_t red_mask = 0;
	uint32_t green_mask = 0;
	uint32_t blue_mask = 0;
	uint32_t alpha_mask = 0;
};

constexpr PixelLayout PIXEL_LAYOUTS[] = {
	{ Image::FORMAT_L8, DDS_LUMINANCE, 0, 0, 8, 0xff },
	{ Image::FORMAT_R8, DDS_LUMINANCE, 0, 0, 8, 0xff },
	{ Image::FORMAT_LA8, DDS_LUMINANCE_ALPHA, 0, 0, 16, 0xff, 0, 0, 0xff00 },
	{ Image::FORMAT_RG8, DDS_RG8, 0, 0, 16, 0xff, 0xff00 },
	{ Image::FORMAT_RGB8, DDS_RGB8, 0, 0, 24, 0xff0000, 0xff00, 0xff },
	{ Image::FORMAT_RGBA8, DDS_RGBA8, 0, 0, 32, 0xff, 0xff00, 0xff0000, 0xff000000 },
	{ Image::FORMAT_RGBA4444, DDS_BGRA4, 0, 0, 16, 0xf00, 0xf0, 0xf, 0xf000 },
	{ Image::FORMAT_RGB565, DDS_BGR565, 0, 0, 16, 0xf800, 0x7e0, 0x1f },
	{ Image::FORMAT_R16, DDS_R16, 0, 0, 16, 0xffff },
	{ Image::FORMAT_RG16, DDS_RG16, 0, 0, 32, 0xffff, 0xffff0000 },

	{ Image::FORMAT_DXT1, DDS_DXT1, DDFCC_DXT1 },
	{ Image::FORMAT_DXT3, DDS_DXT3, DDFCC_DXT3 },
	{ Image::FORMAT_DXT5, DDS_DXT5, DDFCC_DXT5 },
	{ Image::FORMAT_RGTC_R, DDS_ATI1, DDFCC_ATI1 },
	{ Image::FORMAT_RGTC_RG, DDS_ATI2, DDFCC_ATI2 },
	{ Image::FORMAT_RGBA16, DDS_RGBA16, DDFCC_RGBA16 },
	{ Image::FORMAT_RH, DDS_R16F, DDFCC_R16F },
	{ Image::FORMAT_RGH, DDS_RG16F, DDFCC_RG16F },
	{ Image::FORMAT_RGBAH, DDS_RGBA16F, DDFCC_RGBA16F },
	{ Image::FORMAT_RF, DDS_R32F, DDFCC_R32F },
	{ Image::FORMAT_RGF, DDS_RG32F, DDFCC_RG32F },
	{ Image::FORMAT_RGBAF, DDS_RGBA32F, DDFCC_RGBA32F },

	{ Image::FORMAT_RGBF, DDS_RGB32F, 0, DXGI_R32G32B32_FLOAT },
	{ Image::FORMAT_RGBE9995, DDS_RGB9E5, 0, DXGI_R9G9B9E5 },
	{ Image::FORMAT_R16I, DDS_R16I, 0, DXGI_R16_UINT },
	{ Image::FORMAT_RG16I, DDS_RG16I, 0, DXGI_R16G16_UINT },
	{ Image::FORMAT_RGBA16I, DDS_RGBA16I, 0, DXGI_R16G16B16A16_UINT },
	{ Image::FORMAT_BPTC_RGBFU, DDS_BC6U, 0, DXGI_BC6H_UF16 },
	{ Image::FORMAT_BPTC_RGBF, DDS_BC6S, 0, DXGI_BC6H_SF16 },
	{ Image::FORMAT_BPTC_RGBA, DDS_BC7, 0, DXGI_BC7_UNORM },
};

const PixelLayout *find_layout(Image::Format in_format) {
	for (const PixelLayout &layout : PIXEL_LAYOUTS) {
		if (layout.format == in_format) {
			return &layout;
		}
	}
	return nullptr;
}

// Bytes one surface takes. Compressed formats store whole blocks.
uint32_t surface_size(const DDSFormatInfo &in_info, uint32_t in_width, uint32_t in_height) {
	if (!in_info.compressed) {
		return in_width * in_height * in_info.block_size;
	}
	const uint32_t blocks_across = (in_width + in_info.divisor - 1) / in_info.divisor;
	const uint32_t blocks_down = (in_height + in_info.divisor - 1) / in_info.divisor;
	return blocks_across * blocks_down * in_info.block_size;
}

template <size_t COUNT>
void put_words(StreamPeerBuffer &r_stream, const uint32_t (&in_words)[COUNT]) {
	for (const uint32_t word : in_words) {
		r_stream.put_u32(word);
	}
}

void write_pixel_format(StreamPeerBuffer &r_stream, const PixelLayout &in_layout) {
	uint32_t flags = DDPF_FOURCC;
	if (in_layout.bit_count != 0) {
		flags = DDPF_RGB | (in_layout.alpha_mask != 0 ? uint32_t(DDPF_ALPHAPIXELS) : 0);
	}
	const uint32_t code = in_layout.dxgi_format != 0 ? uint32_t(DDFCC_DX10) : in_layout.four_cc;
	put_words(r_stream, { DDS_PIXELFORMAT_SIZE, flags, code, in_layout.bit_count, in_layout.red_mask, in_layout.green_mask, in_layout.blue_mask, in_layout.alpha_mask });
}

void write_header(StreamPeerBuffer &r_stream, const Image &in_image, const PixelLayout &in_layout) {
	const DDSFormatInfo &info = dds_format_info[in_layout.dds_format];
	const uint32_t width = in_image.get_width();
	const uint32_t height = in_image.get_height();

	// The size field holds a row pitch or a whole surface size. The flags say which.
	uint32_t flags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | (info.compressed ? DDSD_LINEARSIZE : DDSD_PITCH);
	uint32_t capabilities = DDSCAPS_TEXTURE;
	if (in_image.has_mipmaps()) {
		flags |= DDSD_MIPMAPCOUNT;
		capabilities |= DDSCAPS_COMPLEX | DDSCAPS_MIPMAP;
	}
	const uint32_t pitch = info.compressed ? surface_size(info, width, height) : width * info.block_size;
	const uint32_t depth = 1;
	const uint32_t levels = in_image.get_mipmap_count() + 1;
	put_words(r_stream, { DDS_MAGIC, DDS_HEADER_SIZE, flags, height, width, pitch, depth, levels });

	const uint32_t reserved[11] = {};
	put_words(r_stream, reserved);
	write_pixel_format(r_stream, in_layout);

	// Four capability words and a reserved one.
	put_words(r_stream, { capabilities, 0, 0, 0, 0 });

	if (in_layout.dxgi_format != 0) {
		const uint32_t misc_flags = 0;
		const uint32_t array_size = 1;
		put_words(r_stream, { in_layout.dxgi_format, DX10D_2D, misc_flags, array_size, misc_flags });
	}
}

// The file stores these two formats with their channels the other way round.
bool needs_channel_swap(Image::Format in_format) {
	return in_format == Image::FORMAT_RGB8 || in_format == Image::FORMAT_RGBA4444;
}

void swap_channels(Image::Format in_format, Vector<uint8_t> &r_pixels) {
	uint8_t *bytes = r_pixels.ptrw();
	if (in_format == Image::FORMAT_RGB8) {
		for (int64_t i = 0; i < r_pixels.size(); i += 3) {
			SWAP(bytes[i], bytes[i + 2]);
		}
		return;
	}
	for (int64_t i = 0; i < r_pixels.size(); i += 2) {
		// RGBA4 becomes BGRA4 by rotating the pixel right by one nibble.
		const uint16_t pixel = bytes[i] | (bytes[i + 1] << 8);
		const uint16_t rotated = (pixel >> 4) | (pixel << 12);
		bytes[i] = rotated & 0xff;
		bytes[i + 1] = rotated >> 8;
	}
}

bool write_level(StreamPeerBuffer &r_stream, const Image &in_image, uint32_t in_level, uint32_t in_expected_size) {
	int64_t offset = 0;
	int64_t size = 0;
	in_image.get_mipmap_offset_and_size(in_level, offset, size);
	RETURN_VALUE_IF_MSG(size != in_expected_size, false,
			"Image data size mismatch for mipmap level " + itos(in_level) +
					". Expected size: " + itos(in_expected_size) + ", actual size: " + itos(size) + ".");

	const Image::Format format = in_image.get_format();
	if (!needs_channel_swap(format)) {
		r_stream.put_data(in_image.ptr() + offset, size);
		return true;
	}
	Vector<uint8_t> pixels = in_image.get_data().slice(offset, offset + size);
	swap_channels(format, pixels);
	r_stream.put_data(pixels.ptr(), pixels.size());
	return true;
}

} // namespace

Error save_dds(const String &in_path, const Ref<Image> &in_img) {
	const Vector<uint8_t> buffer = save_dds_buffer(in_img);
	// Opening the file empties it, so give up before that.
	if (buffer.is_empty()) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		return ERR_CANT_CREATE;
	}
	file->store_buffer(buffer.ptr(), buffer.size());
	return OK;
}

Vector<uint8_t> save_dds_buffer(const Ref<Image> &in_img) {
	const PixelLayout *layout = find_layout(in_img->get_format());
	RETURN_VALUE_IF_MSG(layout == nullptr, Vector<uint8_t>(), vformat("DDS: Cannot save image with format %s.", Image::get_format_name(in_img->get_format())));

	Ref<StreamPeerBuffer> stream;
	stream.instantiate();
	write_header(**stream, **in_img, *layout);

	const DDSFormatInfo &info = dds_format_info[layout->dds_format];
	const uint32_t width = in_img->get_width();
	const uint32_t height = in_img->get_height();
	const uint32_t levels = in_img->get_mipmap_count() + 1;
	for (uint32_t level = 0; level < levels; level++) {
		const uint32_t size = surface_size(info, MAX(1u, width >> level), MAX(1u, height >> level));
		if (!write_level(**stream, **in_img, level, size)) {
			return Vector<uint8_t>();
		}
	}
	return stream->get_data_array();
}
