/**************************************************************************/
/*  image.cpp                                                             */

#include "image.h"

#include "core/config/project_settings.h"
#include "core/containers/hash_map.h"
#include "core/error/error_macros.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "core/object/worker_thread_pool.h"
#include "core/variant/dictionary.h"

#include <array>
#include <cmath>

namespace {

// Compressed formats store fewer bytes than they have pixels. This is the
// factor applied to the block-padded pixel count to get the byte count.
enum class StorageScale : uint8_t {
	FULL,
	HALF,
	QUARTER,
	FOUR_NINTHS,
};

// Bit 0 is red, bit 1 green, bit 2 blue and bit 3 alpha.
constexpr uint8_t MASK_R = 1;
constexpr uint8_t MASK_RG = 3;
constexpr uint8_t MASK_RGB = 7;
constexpr uint8_t MASK_RGBA = 15;

struct FormatInfo {
	// Bytes per pixel for raw formats. Block formats count bytes, so they use 1.
	uint8_t pixel_bytes;
	// Edge length in pixels of the square a block format encodes at once.
	uint8_t block_edge;
	uint8_t channel_mask;
	StorageScale storage_scale;
};

// One row per Image::Format in enum order. The last row answers for values
// outside the enum.
constexpr FormatInfo format_infos[Image::FORMAT_MAX + 1] = {
	{ 1, 1, MASK_RGB, StorageScale::FULL }, // L8
	{ 2, 1, MASK_RGBA, StorageScale::FULL }, // LA8
	{ 1, 1, MASK_R, StorageScale::FULL }, // R8
	{ 2, 1, MASK_RG, StorageScale::FULL }, // RG8
	{ 3, 1, MASK_RGB, StorageScale::FULL }, // RGB8
	{ 4, 1, MASK_RGBA, StorageScale::FULL }, // RGBA8
	{ 2, 1, MASK_RGBA, StorageScale::FULL }, // RGBA4444
	{ 2, 1, MASK_RGB, StorageScale::FULL }, // RGB565
	{ 4, 1, MASK_R, StorageScale::FULL }, // RF
	{ 8, 1, MASK_RG, StorageScale::FULL }, // RGF
	{ 12, 1, MASK_RGB, StorageScale::FULL }, // RGBF
	{ 16, 1, MASK_RGBA, StorageScale::FULL }, // RGBAF
	{ 2, 1, MASK_R, StorageScale::FULL }, // RH
	{ 4, 1, MASK_RG, StorageScale::FULL }, // RGH
	{ 6, 1, MASK_RGB, StorageScale::FULL }, // RGBH
	{ 8, 1, MASK_RGBA, StorageScale::FULL }, // RGBAH
	{ 4, 1, MASK_RGB, StorageScale::FULL }, // RGBE9995
	{ 1, 4, MASK_RGB, StorageScale::HALF }, // DXT1
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // DXT3
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // DXT5
	{ 1, 4, MASK_R, StorageScale::HALF }, // RGTC_R
	{ 1, 4, MASK_RG, StorageScale::FULL }, // RGTC_RG
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // BPTC_RGBA
	{ 1, 4, MASK_RGB, StorageScale::FULL }, // BPTC_RGBF
	{ 1, 4, MASK_RGB, StorageScale::FULL }, // BPTC_RGBFU
	{ 1, 4, MASK_RGB, StorageScale::HALF }, // ETC
	{ 1, 4, MASK_R, StorageScale::HALF }, // ETC2_R11
	{ 1, 4, MASK_R, StorageScale::HALF }, // ETC2_R11S
	{ 1, 4, MASK_RG, StorageScale::FULL }, // ETC2_RG11
	{ 1, 4, MASK_RG, StorageScale::FULL }, // ETC2_RG11S
	{ 1, 4, MASK_RGB, StorageScale::HALF }, // ETC2_RGB8
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // ETC2_RGBA8
	{ 1, 4, MASK_RGBA, StorageScale::HALF }, // ETC2_RGB8A1
	{ 1, 4, MASK_RG, StorageScale::FULL }, // ETC2_RA_AS_RG
	{ 1, 4, MASK_RG, StorageScale::FULL }, // DXT5_RA_AS_RG
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // ASTC_4x4
	{ 1, 4, MASK_RGBA, StorageScale::FULL }, // ASTC_4x4_HDR
	{ 1, 8, MASK_RGBA, StorageScale::QUARTER }, // ASTC_8x8
	{ 1, 8, MASK_RGBA, StorageScale::QUARTER }, // ASTC_8x8_HDR
	{ 2, 1, MASK_R, StorageScale::FULL }, // R16
	{ 4, 1, MASK_RG, StorageScale::FULL }, // RG16
	{ 6, 1, MASK_RGB, StorageScale::FULL }, // RGB16
	{ 8, 1, MASK_RGBA, StorageScale::FULL }, // RGBA16
	{ 2, 1, MASK_R, StorageScale::FULL }, // R16I
	{ 4, 1, MASK_RG, StorageScale::FULL }, // RG16I
	{ 6, 1, MASK_RGB, StorageScale::FULL }, // RGB16I
	{ 8, 1, MASK_RGBA, StorageScale::FULL }, // RGBA16I
	{ 1, 6, MASK_RGBA, StorageScale::FOUR_NINTHS }, // ASTC_6x6
	{ 1, 6, MASK_RGBA, StorageScale::FOUR_NINTHS }, // ASTC_6x6_HDR
	{ 0, 1, MASK_RGBA, StorageScale::FULL }, // not a format
};

static_assert(sizeof(format_infos) / sizeof(format_infos[0]) == Image::FORMAT_MAX + 1, "Every format needs a row in format_infos.");

const FormatInfo &info_for(Image::Format in_format) {
	return format_infos[uint32_t(in_format) < uint32_t(Image::FORMAT_MAX) ? in_format : Image::FORMAT_MAX];
}

// Rounds a length up to a whole number of blocks.
int pad_to_block(int in_length, int in_block_edge) {
	const int remainder = in_length % in_block_edge;
	return remainder == 0 ? in_length : in_length + (in_block_edge - remainder);
}

} // namespace

const char *Image::format_names[Image::FORMAT_MAX] = {
	"Lum8",
	"LumAlpha8",
	"Red8",
	"RedGreen",
	"RGB8",
	"RGBA8",
	"RGBA4444",
	"RGBA5551", // The data is RGB565. The name stays so saved scenes keep loading.
	"RFloat",
	"RGFloat",
	"RGBFloat",
	"RGBAFloat",
	"RHalf",
	"RGHalf",
	"RGBHalf",
	"RGBAHalf",
	"RGBE9995",
	"DXT1 RGB8",
	"DXT3 RGBA8",
	"DXT5 RGBA8",
	"RGTC Red8",
	"RGTC RedGreen8",
	"BPTC_RGBA",
	"BPTC_RGBF",
	"BPTC_RGBFU",
	"ETC",
	"ETC2_R11",
	"ETC2_R11S",
	"ETC2_RG11",
	"ETC2_RG11S",
	"ETC2_RGB8",
	"ETC2_RGBA8",
	"ETC2_RGB8A1",
	"ETC2_RA_AS_RG",
	"FORMAT_DXT5_RA_AS_RG",
	"ASTC_4x4",
	"ASTC_4x4_HDR",
	"ASTC_8x8",
	"ASTC_8x8_HDR",
	"R16",
	"RG16",
	"RGB16",
	"RGBA16",
	"R16Int",
	"RG16Int",
	"RGB16Int",
	"RGBA16Int",
	"ASTC_6x6",
	"ASTC_6x6_HDR",
};

int Image::get_format_pixel_size(Format in_format) {
	return info_for(in_format).pixel_bytes;
}

int Image::get_format_block_size(Format in_format) {
	return info_for(in_format).block_edge;
}

void Image::get_format_min_pixel_size(Format in_format, int &out_w, int &out_h) {
	// A mipmap of a block format never shrinks below one block.
	out_w = out_h = info_for(in_format).block_edge;
}

uint64_t Image::get_format_pixels_shifted(Format in_format, uint64_t in_pixels) {
	switch (info_for(in_format).storage_scale) {
		case StorageScale::HALF:
			return in_pixels >> 1;
		case StorageScale::QUARTER:
			return in_pixels >> 2;
		case StorageScale::FOUR_NINTHS:
			return (in_pixels * 4) / 9;
		case StorageScale::FULL:
			break;
	}
	return in_pixels;
}

uint32_t Image::get_format_component_mask(Format in_format) {
	if (uint32_t(in_format) >= uint32_t(FORMAT_MAX)) {
		PRINT_ERROR("Unhandled format.");
	}
	return info_for(in_format).channel_mask;
}

String Image::get_format_name(Format in_format) {
	RETURN_VALUE_IF_BAD_INDEX(in_format, FORMAT_MAX, String());
	return format_names[in_format];
}

void Image::_locate_mipmap(int in_level, int64_t &out_offset, int &out_width, int &out_height) const {
	const int pixel_bytes = get_format_pixel_size(format);
	const int block_edge = get_format_block_size(format);
	int level_width = width;
	int level_height = height;
	int64_t offset = 0;

	for (int level = 0; level < in_level; level++) {
		int64_t padded_pixels = int64_t(pad_to_block(level_width, block_edge)) * pad_to_block(level_height, block_edge);
		offset += get_format_pixels_shifted(format, padded_pixels * pixel_bytes);
		level_width = MAX(block_edge, level_width >> 1);
		level_height = MAX(block_edge, level_height >> 1);
	}

	out_offset = offset;
	out_width = level_width;
	out_height = level_height;
}

int64_t Image::get_mipmap_offset(int in_mipmap) const {
	RETURN_VALUE_IF_BAD_INDEX(in_mipmap, get_mipmap_count() + 1, -1);

	int64_t offset;
	int level_width, level_height;
	_locate_mipmap(in_mipmap, offset, level_width, level_height);
	return offset;
}

void Image::get_mipmap_offset_size_and_dimensions(int in_mipmap, int64_t &out_ofs, int64_t &out_size, int &out_w, int &out_h) const {
	int64_t next_offset;
	int next_width, next_height;
	_locate_mipmap(in_mipmap, out_ofs, out_w, out_h);
	_locate_mipmap(in_mipmap + 1, next_offset, next_width, next_height);
	out_size = next_offset - out_ofs;
}

void Image::get_mipmap_offset_and_size(int in_mipmap, int64_t &out_ofs, int64_t &out_size) const {
	int unused_width, unused_height;
	get_mipmap_offset_size_and_dimensions(in_mipmap, out_ofs, out_size, unused_width, unused_height);
}

namespace {

// Checks the images of one depth level of a 3D image. Returns VALIDATE_3D_OK
// when all of them are usable.
Image::Image3DValidateError validate_3d_level(const Vector<Ref<Image>> &in_images, int in_first, int in_depth, Image::Format in_format, int in_width, int in_height) {
	// A block format cannot go below one block, so smaller mipmap sizes round up to it.
	const int block_edge = Image::get_format_block_size(in_format);

	for (int i = 0; i < in_depth; i++) {
		const int index = in_first + i;
		if (index >= in_images.size()) {
			return Image::VALIDATE_3D_ERR_MISSING_IMAGES;
		}
		const Ref<Image> &layer = in_images[index];
		if (layer.is_null() || layer->is_empty()) {
			return Image::VALIDATE_3D_ERR_IMAGE_EMPTY;
		}
		if (layer->get_format() != in_format) {
			return Image::VALIDATE_3D_ERR_IMAGE_FORMAT_MISMATCH;
		}
		if (MAX(layer->get_width(), block_edge) != MAX(in_width, block_edge) || MAX(layer->get_height(), block_edge) != MAX(in_height, block_edge)) {
			return Image::VALIDATE_3D_ERR_IMAGE_SIZE_MISMATCH;
		}
		if (layer->has_mipmaps()) {
			return Image::VALIDATE_3D_ERR_IMAGE_HAS_MIPMAPS;
		}
	}
	return Image::VALIDATE_3D_OK;
}

} // namespace

Image::Image3DValidateError Image::validate_3d_image(Format in_format, int in_width, int in_height, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_images) {
	int level_width = in_width;
	int level_height = in_height;
	int level_depth = in_depth;
	int consumed = 0;

	while (true) {
		const Image3DValidateError level_error = validate_3d_level(in_images, consumed, level_depth, in_format, level_width, level_height);
		if (level_error != VALIDATE_3D_OK) {
			return level_error;
		}
		consumed += level_depth;

		const bool is_last_level = !in_mipmaps || (level_width == 1 && level_height == 1 && level_depth == 1);
		if (is_last_level) {
			break;
		}
		level_width = MAX(1, level_width >> 1);
		level_height = MAX(1, level_height >> 1);
		level_depth = MAX(1, level_depth >> 1);
	}

	return consumed == in_images.size() ? VALIDATE_3D_OK : VALIDATE_3D_ERR_EXTRA_IMAGES;
}

String Image::get_3d_image_validation_error_text(Image3DValidateError in_error) {
	static const char *const texts[] = {
		"Ok", // VALIDATE_3D_OK
		"Empty Image found", // VALIDATE_3D_ERR_IMAGE_EMPTY
		"Missing Images", // VALIDATE_3D_ERR_MISSING_IMAGES
		"Too many Images", // VALIDATE_3D_ERR_EXTRA_IMAGES
		"Image size mismatch", // VALIDATE_3D_ERR_IMAGE_SIZE_MISMATCH
		"Image format mismatch", // VALIDATE_3D_ERR_IMAGE_FORMAT_MISMATCH
		"Image has included mipmaps", // VALIDATE_3D_ERR_IMAGE_HAS_MIPMAPS
	};
	if (uint32_t(in_error) >= sizeof(texts) / sizeof(texts[0])) {
		return String();
	}
	return texts[in_error];
}

int Image::get_width() const {
	return width;
}

int Image::get_height() const {
	return height;
}

Size2i Image::get_size() const {
	return Size2i(width, height);
}

bool Image::has_mipmaps() const {
	return mipmaps;
}

int Image::get_mipmap_count() const {
	return mipmaps ? get_image_required_mipmaps(width, height, format) : 0;
}

Image::Format Image::get_format() const {
	return format;
}

namespace {

// Describes how one 8-bit format lays out its pixels. The conversion below is
// a template over two layouts so each pair compiles to straight-line code.
template <uint32_t ColorBytes, bool HasAlpha, bool IsGray>
struct Layout8 {
	static constexpr uint32_t color_bytes = ColorBytes;
	static constexpr bool has_alpha = HasAlpha;
	static constexpr bool is_gray = IsGray;
	static constexpr uint32_t stride = ColorBytes + (HasAlpha ? 1 : 0);
};

// REC.709 luminance in 16.16 fixed point.
uint8_t luminance_of(const uint8_t *in_rgb) {
	return (13938U * in_rgb[0] + 46869U * in_rgb[1] + 4729U * in_rgb[2] + 32768U) >> 16U;
}

template <typename Source, typename Target>
void convert_layout8(int64_t in_pixels, const uint8_t *in_src, uint8_t *in_dst) {
	// A missing channel reads as zero. Only channels one side stores are filled in.
	constexpr uint32_t filled_channels = MAX(Source::color_bytes, Target::color_bytes);

	for (int64_t i = 0; i < in_pixels; i++) {
		const uint8_t *from = in_src + i * Source::stride;
		uint8_t *to = in_dst + i * Target::stride;
		uint8_t rgba[4] = { 0, 0, 0, 255 };

		if constexpr (Source::is_gray) {
			rgba[0] = rgba[1] = rgba[2] = from[0];
		} else {
			for (uint32_t c = 0; c < filled_channels; c++) {
				rgba[c] = c < Source::color_bytes ? from[c] : 0;
			}
		}
		if constexpr (Source::has_alpha) {
			rgba[3] = from[Source::color_bytes];
		}

		if constexpr (Target::is_gray) {
			to[0] = luminance_of(rgba);
		} else {
			for (uint32_t c = 0; c < Target::color_bytes; c++) {
				to[c] = rgba[c];
			}
		}
		if constexpr (Target::has_alpha) {
			to[Target::color_bytes] = rgba[3];
		}
	}
}

// Calls the visitor with the layout of an 8-bit format.
template <typename Visitor>
void visit_layout8(Image::Format in_format, Visitor &&in_visit) {
	switch (in_format) {
		case Image::FORMAT_L8:
			in_visit(Layout8<1, false, true>{});
			break;
		case Image::FORMAT_LA8:
			in_visit(Layout8<1, true, true>{});
			break;
		case Image::FORMAT_R8:
			in_visit(Layout8<1, false, false>{});
			break;
		case Image::FORMAT_RG8:
			in_visit(Layout8<2, false, false>{});
			break;
		case Image::FORMAT_RGB8:
			in_visit(Layout8<3, false, false>{});
			break;
		default:
			in_visit(Layout8<3, true, false>{});
			break;
	}
}

template <int Count>
struct ChannelCount {
	static constexpr int value = Count;
};

// Calls the visitor with a compile-time channel count of 1 to 4.
template <typename Visitor>
void visit_channel_count(int in_count, Visitor &&in_visit) {
	switch (in_count) {
		case 1:
			in_visit(ChannelCount<1>{});
			break;
		case 2:
			in_visit(ChannelCount<2>{});
			break;
		case 3:
			in_visit(ChannelCount<3>{});
			break;
		default:
			in_visit(ChannelCount<4>{});
			break;
	}
}

// Copies the channels both formats have. Channels only the target has become
// 0, except alpha which becomes the element's "one" value.
template <typename Element, int SourceChannels, int TargetChannels>
void copy_shared_channels(int64_t in_pixels, Element in_one, const Element *in_src, Element *in_dst) {
	constexpr int shared = MIN(SourceChannels, TargetChannels);

	for (int64_t i = 0; i < in_pixels; i++) {
		for (int c = 0; c < shared; c++) {
			in_dst[c] = in_src[c];
		}
		for (int c = shared; c < TargetChannels; c++) {
			in_dst[c] = c == 3 ? in_one : Element(0);
		}
		in_src += SourceChannels;
		in_dst += TargetChannels;
	}
}

template <typename Element>
void convert_channel_counts(int64_t in_pixels, int in_source_channels, int in_target_channels, Element in_one, const uint8_t *in_src, uint8_t *in_dst) {
	visit_channel_count(in_source_channels, [&](auto source) {
		visit_channel_count(in_target_channels, [&](auto target) {
			copy_shared_channels<Element, decltype(source)::value, decltype(target)::value>(in_pixels, in_one, reinterpret_cast<const Element *>(in_src), reinterpret_cast<Element *>(in_dst));
		});
	});
}

bool is_between(Image::Format in_format, Image::Format in_first, Image::Format in_last) {
	return in_format >= in_first && in_format <= in_last;
}

// True when both formats keep the same kind of value and differ only in how
// many channels they store. Those pairs convert by copying channels.
bool differ_only_in_channels(Image::Format in_a, Image::Format in_b) {
	if (in_a <= Image::FORMAT_RGBA8 && in_b <= Image::FORMAT_RGBA8) {
		return true;
	}
	const bool both_half = is_between(in_a, Image::FORMAT_RH, Image::FORMAT_RGBAH) && is_between(in_b, Image::FORMAT_RH, Image::FORMAT_RGBAH);
	const bool both_float = is_between(in_a, Image::FORMAT_RF, Image::FORMAT_RGBAF) && is_between(in_b, Image::FORMAT_RF, Image::FORMAT_RGBAF);
	return both_half || both_float;
}

// Converts one mipmap level between two formats that differ only in channels.
void convert_level_by_channels(Image::Format in_from, Image::Format in_to, int64_t in_pixels, const uint8_t *in_src, uint8_t *in_dst) {
	constexpr uint16_t HALF_ONE = 0x3C00;
	constexpr uint32_t FLOAT_ONE = 0x3F800000;

	if (in_from <= Image::FORMAT_RGBA8) {
		visit_layout8(in_from, [&](auto source) {
			visit_layout8(in_to, [&](auto target) {
				convert_layout8<decltype(source), decltype(target)>(in_pixels, in_src, in_dst);
			});
		});
	} else if (is_between(in_from, Image::FORMAT_RH, Image::FORMAT_RGBAH)) {
		convert_channel_counts<uint16_t>(in_pixels, in_from - Image::FORMAT_RH + 1, in_to - Image::FORMAT_RH + 1, HALF_ONE, in_src, in_dst);
	} else {
		convert_channel_counts<uint32_t>(in_pixels, in_from - Image::FORMAT_RF + 1, in_to - Image::FORMAT_RF + 1, FLOAT_ONE, in_src, in_dst);
	}
}

} // namespace

void Image::_convert_by_channels(Format in_new_format) {
	Image converted(width, height, mipmaps, in_new_format);
	const int level_count = get_mipmap_count() + 1;

	for (int level = 0; level < level_count; level++) {
		int64_t level_offset, level_size;
		int level_width, level_height;
		get_mipmap_offset_size_and_dimensions(level, level_offset, level_size, level_width, level_height);

		uint8_t *target = converted.data.ptrw() + converted.get_mipmap_offset(level);
		convert_level_by_channels(format, in_new_format, int64_t(level_width) * level_height, data.ptr() + level_offset, target);
	}

	_copy_internals_from(converted);
}

// Slower, but it reaches every raw format because each pixel goes through Color.
void Image::_convert_by_color(Format in_new_format) {
	Image converted(width, height, mipmaps, in_new_format);
	const int level_count = get_mipmap_count() + 1;

	for (int level = 0; level < level_count; level++) {
		int64_t source_offset, target_offset;
		int level_width, level_height;
		_locate_mipmap(level, source_offset, level_width, level_height);
		converted._locate_mipmap(level, target_offset, level_width, level_height);

		const uint8_t *source = ptr() + source_offset;
		uint8_t *target = converted.ptrw() + target_offset;
		const uint32_t level_pixels = uint32_t(level_width) * level_height;

		for (uint32_t pixel = 0; pixel < level_pixels; pixel++) {
			converted._set_color_at_ofs(target, pixel, _get_color_at_ofs(source, pixel));
		}
	}

	_copy_internals_from(converted);
}

void Image::convert(Format in_new_format) {
	RETURN_IF_BAD_INDEX_MSG(in_new_format, FORMAT_MAX, vformat("The Image format specified (%d) is out of range. See Image's Format enum.", in_new_format));
	RETURN_IF_MSG(Image::is_format_compressed(format) || Image::is_format_compressed(in_new_format),
			"Cannot convert to (or from) compressed formats. Use compress() and decompress() instead.");

	if (data.is_empty() || in_new_format == format) {
		return;
	}

	if (differ_only_in_channels(format, in_new_format)) {
		_convert_by_channels(in_new_format);
	} else {
		_convert_by_color(in_new_format);
	}
}

namespace {

// 16 bit channels share one C++ type between half floats and plain integers.
// This tag tells the scalers which of the two a format stores.
enum class ChannelKind : uint8_t {
	INTEGER,
	FLOAT,
};

template <typename T, ChannelKind KIND>
constexpr bool is_half_float = sizeof(T) == 2 && KIND == ChannelKind::FLOAT;

template <typename T, ChannelKind KIND>
float channel_to_float(T in_value) {
	if constexpr (is_half_float<T, KIND>) {
		return Math::half_to_float(in_value);
	} else {
		return float(in_value);
	}
}

// Rounds and clamps to the range of the channel type.
template <typename T, ChannelKind KIND, typename Real>
T channel_from_rounded(Real in_value) {
	if constexpr (is_half_float<T, KIND>) {
		return Math::make_half_float(float(in_value));
	} else if constexpr (sizeof(T) == 4) {
		return T(in_value);
	} else {
		constexpr int channel_max = sizeof(T) == 1 ? 255 : 65535;
		return T(CLAMP(Math::fast_ftoi(float(in_value)), 0, channel_max));
	}
}

// Truncates instead of rounding. Only the bilinear scaler uses this, and its
// results depend on the truncation.
template <typename T, ChannelKind KIND>
T channel_from_truncated(float in_value) {
	if constexpr (is_half_float<T, KIND>) {
		return Math::make_half_float(in_value);
	} else {
		return T(in_value);
	}
}

// One scaling pass over a single mipmap level. Sizes are in pixels.
struct ScaleJob {
	const uint8_t *source;
	uint8_t *destination;
	uint32_t source_width;
	uint32_t source_height;
	uint32_t destination_width;
	uint32_t destination_height;
};

struct NearestScaler {
	template <int CC, typename T, ChannelKind KIND>
	static void run(const ScaleJob &in_job) {
		const T *__restrict source = reinterpret_cast<const T *>(in_job.source);
		T *__restrict destination = reinterpret_cast<T *>(in_job.destination);

		for (uint32_t y = 0; y < in_job.destination_height; y++) {
			// Sampling at the pixel center picks the source pixel under it.
			const uint32_t source_row = (y + 0.5) * in_job.source_height / in_job.destination_height;
			const T *row = source + size_t(source_row) * in_job.source_width * CC;

			for (uint32_t x = 0; x < in_job.destination_width; x++) {
				const uint32_t source_column = (x + 0.5) * in_job.source_width / in_job.destination_width;
				memcpy(destination + (size_t(y) * in_job.destination_width + x) * CC, row + size_t(source_column) * CC, sizeof(T) * CC);
			}
		}
	}
};

constexpr uint32_t FRACTION_BITS = 8;
constexpr uint32_t FRACTION_ONE = 1 << FRACTION_BITS;
constexpr uint32_t FRACTION_HALF = FRACTION_ONE >> 1;

// Two source pixels along one axis and how far the output sample sits from
// the first towards the second, in 1/256ths.
struct LinearTap {
	uint32_t first;
	uint32_t second;
	uint32_t fraction;
};

LinearTap make_linear_tap(uint32_t in_output_index, uint32_t in_source_size, uint32_t in_output_size) {
	// The 0.5 moves the sample to the center of the output pixel.
	const uint32_t center = (in_output_index + 0.5) * in_source_size * FRACTION_ONE / in_output_size;

	LinearTap tap;
	tap.first = center >= FRACTION_HALF ? (center - FRACTION_HALF) >> FRACTION_BITS : 0;
	tap.second = MIN((center + FRACTION_HALF) >> FRACTION_BITS, in_source_size - 1);
	// Source pixel centers sit half a pixel after their index.
	const uint32_t offset = center & (FRACTION_ONE - 1);
	tap.fraction = offset >= FRACTION_HALF ? offset - FRACTION_HALF : offset + FRACTION_HALF;
	return tap;
}

template <typename T>
struct Corners {
	T top_left;
	T top_right;
	T bottom_left;
	T bottom_right;
};

template <typename T, ChannelKind KIND>
T blend_corners(const Corners<T> &in_corners, uint32_t in_x_fraction, uint32_t in_y_fraction) {
	if constexpr (sizeof(T) == 1) {
		// 8 bit channels interpolate in fixed point. A negative difference
		// wraps around, which is harmless because only bits 8 to 15 of the
		// final sum are kept.
		const uint32_t top_left = uint32_t(in_corners.top_left) << FRACTION_BITS;
		const uint32_t top_right = uint32_t(in_corners.top_right) << FRACTION_BITS;
		const uint32_t bottom_left = uint32_t(in_corners.bottom_left) << FRACTION_BITS;
		const uint32_t bottom_right = uint32_t(in_corners.bottom_right) << FRACTION_BITS;

		const uint32_t top = top_left + (((top_right - top_left) * in_x_fraction) >> FRACTION_BITS);
		const uint32_t bottom = bottom_left + (((bottom_right - bottom_left) * in_x_fraction) >> FRACTION_BITS);
		const uint32_t blended = top + (((bottom - top) * in_y_fraction) >> FRACTION_BITS);
		return uint8_t(blended >> FRACTION_BITS);
	} else {
		const float x_weight = float(in_x_fraction) / FRACTION_ONE;
		const float y_weight = float(in_y_fraction) / FRACTION_ONE;

		const float top_left = channel_to_float<T, KIND>(in_corners.top_left);
		const float top_right = channel_to_float<T, KIND>(in_corners.top_right);
		const float bottom_left = channel_to_float<T, KIND>(in_corners.bottom_left);
		const float bottom_right = channel_to_float<T, KIND>(in_corners.bottom_right);

		const float top = top_left + (top_right - top_left) * x_weight;
		const float bottom = bottom_left + (bottom_right - bottom_left) * x_weight;
		return channel_from_truncated<T, KIND>(top + ((bottom - top) * y_weight));
	}
}

struct BilinearScaler {
	template <int CC, typename T, ChannelKind KIND>
	static void run(const ScaleJob &in_job) {
		const T *__restrict source = reinterpret_cast<const T *>(in_job.source);
		T *__restrict destination = reinterpret_cast<T *>(in_job.destination);

		// The horizontal taps repeat for every output row, so work them out once.
		LocalVector<LinearTap> column_taps;
		column_taps.resize_uninitialized(in_job.destination_width);
		for (uint32_t x = 0; x < in_job.destination_width; x++) {
			column_taps[x] = make_linear_tap(x, in_job.source_width, in_job.destination_width);
		}
		const LinearTap *columns = column_taps.ptr();

		for (uint32_t y = 0; y < in_job.destination_height; y++) {
			const LinearTap row = make_linear_tap(y, in_job.source_height, in_job.destination_height);
			const T *upper = source + size_t(row.first) * in_job.source_width * CC;
			const T *lower = source + size_t(row.second) * in_job.source_width * CC;
			T *out = destination + size_t(y) * in_job.destination_width * CC;

			for (uint32_t x = 0; x < in_job.destination_width; x++) {
				const LinearTap &column = columns[x];
				for (int c = 0; c < CC; c++) {
					const Corners<T> corners = {
						upper[column.first * CC + c],
						upper[column.second * CC + c],
						lower[column.first * CC + c],
						lower[column.second * CC + c],
					};
					out[x * CC + c] = blend_corners<T, KIND>(corners, column.fraction, row.fraction);
				}
			}
		}
	}
};

// Catmull-Rom style cubic kernel with a support of two pixels each side.
double cubic_weight(double in_distance) {
	const double d = Math::abs(in_distance);
	if (d <= 1) {
		return (1.5 * d - 2.5) * d * d + 1;
	}
	if (d < 2) {
		return ((-0.5 * d + 2.5) * d - 4) * d + 2;
	}
	return 0;
}

// Position of an output sample in source coordinates: the pixel to the left
// or above it and the distance past that pixel.
struct CubicPosition {
	int base;
	double fraction;
};

CubicPosition make_cubic_position(uint32_t in_output_index, double in_source_per_output) {
	const double position = (in_output_index + 0.5) * in_source_per_output - 0.5;
	// Truncation, not floor. A sample left of the first pixel keeps a negative fraction.
	const int base = int(position);
	return { base, position - double(base) };
}

template <int CC, typename T, ChannelKind KIND>
void accumulate_cubic_tap(double *io_colour, const T *in_pixel, [[maybe_unused]] double in_weight) {
	for (int c = 0; c < CC; c++) {
		if constexpr (is_half_float<T, KIND>) {
			// The weighted sum is skipped for half floats, so the last tap wins.
			// Weighting it would change every half float cubic resize, so it stays.
			io_colour[c] = Math::half_to_float(in_pixel[c]);
		} else {
			io_colour[c] += in_pixel[c] * in_weight;
		}
	}
}

template <int CC, typename T, ChannelKind KIND>
void sample_cubic_pixel(const ScaleJob &in_job, const CubicPosition &in_x, const CubicPosition &in_y, double *out_colour) {
	const T *source = reinterpret_cast<const T *>(in_job.source);
	const int last_column = int(in_job.source_width) - 1;
	const int last_row = int(in_job.source_height) - 1;

	for (int tap_y = -1; tap_y < 3; tap_y++) {
		const double y_weight = cubic_weight(in_y.fraction - double(tap_y));
		const int row = CLAMP(in_y.base + tap_y, 0, last_row);

		for (int tap_x = -1; tap_x < 3; tap_x++) {
			const double weight = y_weight * cubic_weight(double(tap_x) - in_x.fraction);
			const int column = CLAMP(in_x.base + tap_x, 0, last_column);
			accumulate_cubic_tap<CC, T, KIND>(out_colour, source + (size_t(row) * in_job.source_width + column) * CC, weight);
		}
	}
}

struct CubicScaler {
	template <int CC, typename T, ChannelKind KIND>
	static void run(const ScaleJob &in_job) {
		T *__restrict destination = reinterpret_cast<T *>(in_job.destination);
		const double x_step = double(in_job.source_width) / in_job.destination_width;
		const double y_step = double(in_job.source_height) / in_job.destination_height;

		for (uint32_t y = 0; y < in_job.destination_height; y++) {
			const CubicPosition y_position = make_cubic_position(y, y_step);

			for (uint32_t x = 0; x < in_job.destination_width; x++) {
				double colour[CC] = {};
				sample_cubic_pixel<CC, T, KIND>(in_job, make_cubic_position(x, x_step), y_position, colour);

				T *out = destination + (size_t(y) * in_job.destination_width + x) * CC;
				for (int c = 0; c < CC; c++) {
					out[c] = channel_from_rounded<T, KIND>(colour[c]);
				}
			}
		}
	}
};

constexpr int LANCZOS_LOBES = 3;

float lanczos_weight(float in_distance) {
	return Math::abs(in_distance) >= LANCZOS_LOBES ? 0 : Math::sincn(in_distance) * Math::sincn(in_distance / LANCZOS_LOBES);
}

// The source pixels that feed one output pixel along one axis.
struct LanczosWindow {
	int32_t first;
	int32_t last;
	float weight_sum;
	const float *weights; // One weight per pixel from first to last.
};

// Windows and kernel weights for every output pixel along one axis. Windows
// point into the weight array, so a copy would dangle.
class LanczosAxis {
	LocalVector<float> weights;
	LocalVector<LanczosWindow> windows;

public:
	LanczosAxis(int32_t in_source_size, int32_t in_output_size) {
		const float scale = float(in_source_size) / float(in_output_size);
		// Shrinking needs a kernel as wide as the shrink factor, growing does not.
		const float kernel_scale = MAX(scale, 1);
		const int32_t half_kernel = LANCZOS_LOBES * kernel_scale;
		const int32_t stride = half_kernel * 2;

		weights.resize_uninitialized(size_t(stride) * in_output_size);
		windows.resize_uninitialized(in_output_size);

		for (int32_t i = 0; i < in_output_size; i++) {
			const float center = (i + 0.5f) * scale;
			LanczosWindow &window = windows[i];
			window.first = MAX(0, int32_t(center) - half_kernel + 1);
			window.last = MIN(in_source_size - 1, int32_t(center) + half_kernel);
			float *taps = weights.ptr() + size_t(stride) * i;
			window.weights = taps;
			window.weight_sum = 0;

			for (int32_t source = window.first; source <= window.last; source++) {
				const float weight = lanczos_weight((source + 0.5f - center) / kernel_scale);
				taps[source - window.first] = weight;
				window.weight_sum += weight;
			}
		}
	}

	LanczosAxis(const LanczosAxis &) = delete;
	LanczosAxis &operator=(const LanczosAxis &) = delete;

	const LanczosWindow &window(int32_t in_output_index) const { return windows[in_output_index]; }
};

template <int CC, typename T, ChannelKind KIND>
void weighted_sum_of_row(const T *in_row, const LanczosWindow &in_window, float *out_sum) {
	for (int32_t source = in_window.first; source <= in_window.last; source++) {
		const float weight = in_window.weights[source - in_window.first];
		for (int c = 0; c < CC; c++) {
			out_sum[c] += channel_to_float<T, KIND>(in_row[source * CC + c]) * weight;
		}
	}
}

template <int CC>
void weighted_sum_of_column(const float *in_top, size_t in_row_stride, const LanczosWindow &in_window, float *out_sum) {
	for (int32_t source = in_window.first; source <= in_window.last; source++) {
		const float weight = in_window.weights[source - in_window.first];
		const float *pixel = in_top + size_t(source) * in_row_stride;
		for (int c = 0; c < CC; c++) {
			out_sum[c] += pixel[c] * weight;
		}
	}
}

struct LanczosScaler {
	// Horizontal pass: every source row is resampled to the output width.
	template <int CC, typename T, ChannelKind KIND>
	static void resample_rows(const ScaleJob &in_job, const LanczosAxis &in_columns, float *out_rows) {
		const T *source = reinterpret_cast<const T *>(in_job.source);

		for (uint32_t x = 0; x < in_job.destination_width; x++) {
			const LanczosWindow &window = in_columns.window(x);

			for (uint32_t y = 0; y < in_job.source_height; y++) {
				float sum[CC] = {};
				weighted_sum_of_row<CC, T, KIND>(source + size_t(y) * in_job.source_width * CC, window, sum);

				float *out = out_rows + (size_t(y) * in_job.destination_width + x) * CC;
				for (int c = 0; c < CC; c++) {
					out[c] = sum[c] / window.weight_sum;
				}
			}
		}
	}

	// Vertical pass: the resampled rows are resampled to the output height.
	template <int CC, typename T, ChannelKind KIND>
	static void resample_columns(const float *in_rows, const LanczosAxis &in_rows_axis, const ScaleJob &in_job) {
		T *destination = reinterpret_cast<T *>(in_job.destination);
		const size_t row_stride = size_t(in_job.destination_width) * CC;

		for (uint32_t y = 0; y < in_job.destination_height; y++) {
			const LanczosWindow &window = in_rows_axis.window(y);

			for (uint32_t x = 0; x < in_job.destination_width; x++) {
				float sum[CC] = {};
				weighted_sum_of_column<CC>(in_rows + size_t(x) * CC, row_stride, window, sum);

				T *out = destination + (size_t(y) * in_job.destination_width + x) * CC;
				for (int c = 0; c < CC; c++) {
					out[c] = channel_from_rounded<T, KIND>(sum[c] / window.weight_sum);
				}
			}
		}
	}

	template <int CC, typename T, ChannelKind KIND>
	static void run(const ScaleJob &in_job) {
		const LanczosAxis columns(in_job.source_width, in_job.destination_width);
		const LanczosAxis rows(in_job.source_height, in_job.destination_height);

		LocalVector<float> resampled_rows;
		resampled_rows.resize_uninitialized(size_t(in_job.source_height) * in_job.destination_width * CC);

		resample_rows<CC, T, KIND>(in_job, columns, resampled_rows.ptr());
		resample_columns<CC, T, KIND>(resampled_rows.ptr(), rows, in_job);
	}
};

template <typename Scaler, typename T, ChannelKind KIND>
void scale_with_channel_count(int in_channels, const ScaleJob &in_job) {
	switch (in_channels) {
		case 1:
			Scaler::template run<1, T, KIND>(in_job);
			break;
		case 2:
			Scaler::template run<2, T, KIND>(in_job);
			break;
		case 3:
			Scaler::template run<3, T, KIND>(in_job);
			break;
		case 4:
			Scaler::template run<4, T, KIND>(in_job);
			break;
	}
}

// Picks the channel type from the format family and the channel count from
// the pixel size. Formats outside the four families are left untouched.
template <typename Scaler>
void scale_pixels(Image::Format in_format, const ScaleJob &in_job) {
	const int pixel_bytes = Image::get_format_pixel_size(in_format);

	if (in_format >= Image::FORMAT_L8 && in_format <= Image::FORMAT_RGBA8) {
		scale_with_channel_count<Scaler, uint8_t, ChannelKind::INTEGER>(pixel_bytes, in_job);
	} else if (in_format >= Image::FORMAT_RF && in_format <= Image::FORMAT_RGBAF) {
		scale_with_channel_count<Scaler, float, ChannelKind::FLOAT>(pixel_bytes / 4, in_job);
	} else if (in_format >= Image::FORMAT_RH && in_format <= Image::FORMAT_RGBAH) {
		scale_with_channel_count<Scaler, uint16_t, ChannelKind::FLOAT>(pixel_bytes / 2, in_job);
	} else if (in_format >= Image::FORMAT_R16 && in_format <= Image::FORMAT_RGBA16I) {
		scale_with_channel_count<Scaler, uint16_t, ChannelKind::INTEGER>(pixel_bytes / 2, in_job);
	}
}

void scale_pixels_with(Image::Interpolation in_interpolation, Image::Format in_format, const ScaleJob &in_job) {
	switch (in_interpolation) {
		case Image::INTERPOLATE_NEAREST:
			scale_pixels<NearestScaler>(in_format, in_job);
			break;
		case Image::INTERPOLATE_BILINEAR:
		case Image::INTERPOLATE_TRILINEAR:
			scale_pixels<BilinearScaler>(in_format, in_job);
			break;
		case Image::INTERPOLATE_CUBIC:
			scale_pixels<CubicScaler>(in_format, in_job);
			break;
		case Image::INTERPOLATE_LANCZOS:
			scale_pixels<LanczosScaler>(in_format, in_job);
			break;
	}
}

// The two mipmap levels a trilinear resize reads from, and how much of the
// result comes from the nearer one.
struct MipBlend {
	int near_level = 0;
	int far_level = 0;
	float near_weight = 1.0f;

	bool blends() const { return near_level != far_level; }
};

// Enlarging never needs a smaller level. Shrinking reads the levels around
// log2 of the shrink factor.
MipBlend choose_mip_levels(Size2i in_source, Size2i in_output, int in_mipmap_count) {
	MipBlend blend;
	const float average_scale = (float(in_output.width) / in_source.width + float(in_output.height) / in_source.height) * 0.5f;
	if (average_scale >= 1.0f) {
		return blend;
	}

	const float level = Math::log(1.0f / average_scale) / Math::log(2.0f);
	blend.near_level = CLAMP(int(Math::floor(level)), 0, in_mipmap_count);
	blend.far_level = CLAMP(int(Math::ceil(level)), 0, in_mipmap_count);
	blend.near_weight = 1.0f - (level - blend.near_level);
	return blend;
}

// Mixes two buffers byte by byte. The result is only meaningful for 8 bit
// formats, but other formats were always mixed this way and keep the result.
void blend_bytes(const uint8_t *in_near, uint8_t *io_far, size_t in_count, float in_near_weight) {
	const uint16_t weight = MIN((uint16_t)(in_near_weight * 256.0f), 256);
	for (size_t i = 0; i < in_count; i++) {
		io_far[i] = (io_far[i] * (256 - weight) + in_near[i] * weight) >> 8;
	}
}

} // namespace

bool Image::is_size_po2() const {
	return Math::is_power_of_2(width) && Math::is_power_of_2(height);
}

void Image::resize_to_po2(bool in_square, Interpolation in_interpolation) {
	RETURN_IF_MSG(is_compressed(), "Cannot resize in compressed image formats.");

	int new_width = Math::next_power_of_2((uint32_t)width);
	int new_height = Math::next_power_of_2((uint32_t)height);
	if (in_square) {
		new_width = new_height = MAX(new_width, new_height);
	}

	if (new_width == width && new_height == height) {
		return;
	}
	resize(new_width, new_height, in_interpolation);
}

void Image::resize(int in_width, int in_height, Interpolation in_interpolation) {
	RETURN_IF_MSG(data.is_empty(), "Cannot resize image before creating it, use set_data() first.");
	RETURN_IF_MSG(is_compressed(), "Cannot resize in compressed image formats.");
	RETURN_IF_MSG(in_width <= 0, "Image width must be greater than 0.");
	RETURN_IF_MSG(in_height <= 0, "Image height must be greater than 0.");
	RETURN_IF_MSG(in_width > MAX_WIDTH, vformat("Image width cannot be greater than %d pixels.", MAX_WIDTH));
	RETURN_IF_MSG(in_height > MAX_HEIGHT, vformat("Image height cannot be greater than %d pixels.", MAX_HEIGHT));
	RETURN_IF_MSG(int64_t(in_width) * in_height > MAX_PIXELS, vformat("Too many pixels for image, maximum is %d pixels.", MAX_PIXELS));

	if (in_width == width && in_height == height) {
		return;
	}
	_resize_unchecked(in_width, in_height, in_interpolation);
}

void Image::_resize_unchecked(int in_width, int in_height, Interpolation in_interpolation) {
	// Packed and shared exponent formats cannot be sampled. Resize in a plain
	// format and convert back afterwards.
	const Format original_format = format;
	if (original_format == FORMAT_RGB565 || original_format == FORMAT_RGBA4444) {
		convert(FORMAT_RGBA8);
	} else if (original_format == FORMAT_RGBE9995) {
		convert(FORMAT_RGBH);
	}

	Image resized(in_width, in_height, false, format);
	_resample_into(resized, in_interpolation);
	if (mipmaps) {
		resized.generate_mipmaps();
	}
	_copy_internals_from(resized);

	if (original_format != format) {
		convert(original_format);
	}
}

void Image::_resample_into(Image &out_image, Interpolation in_interpolation) const {
	MipBlend mips;
	if (in_interpolation == INTERPOLATE_TRILINEAR) {
		mips = choose_mip_levels(Size2i(width, height), Size2i(out_image.width, out_image.height), get_mipmap_count());
	}

	_scale_level_into(out_image, mips.near_level, in_interpolation);
	if (!mips.blends()) {
		return;
	}

	Image far_image(out_image.width, out_image.height, false, format);
	_scale_level_into(far_image, mips.far_level, in_interpolation);
	const size_t byte_count = size_t(out_image.width) * out_image.height * get_format_pixel_size(format);
	blend_bytes(out_image.data.ptr(), far_image.data.ptrw(), byte_count, mips.near_weight);
	out_image._copy_internals_from(far_image);
}

void Image::_scale_level_into(Image &out_image, int in_level, Interpolation in_interpolation) const {
	int64_t offset;
	int level_width, level_height;
	_locate_mipmap(in_level, offset, level_width, level_height);

	const ScaleJob job = {
		data.ptr() + offset,
		out_image.data.ptrw(),
		uint32_t(level_width),
		uint32_t(level_height),
		uint32_t(out_image.width),
		uint32_t(out_image.height),
	};
	scale_pixels_with(in_interpolation, format, job);
}

namespace {

// Swaps two byte ranges that do not overlap. Pixels are at most 16 bytes and
// rows can be large, so the swap goes through a small buffer in chunks.
void swap_regions(uint8_t *io_first, uint8_t *io_second, size_t in_byte_count) {
	constexpr size_t CHUNK_BYTES = 256;
	uint8_t scratch[CHUNK_BYTES];

	for (size_t done = 0; done < in_byte_count; done += CHUNK_BYTES) {
		const size_t chunk = MIN(CHUNK_BYTES, in_byte_count - done);
		memcpy(scratch, io_first + done, chunk);
		memcpy(io_first + done, io_second + done, chunk);
		memcpy(io_second + done, scratch, chunk);
	}
}

// Addresses the pixels of an uncompressed image as rows and columns.
struct PixelGrid {
	uint8_t *bytes;
	int width;
	size_t pixel_bytes;

	uint8_t *pixel_at(int in_x, int in_y) const {
		return bytes + (size_t(in_y) * width + in_x) * pixel_bytes;
	}
};

// Mipmaps are cut off while the pixels move around and rebuilt afterwards,
// because a rotated or flipped level chain would no longer match the base.
class MipmapRebuildScope {
	Image &image;
	bool had_mipmaps;

public:
	explicit MipmapRebuildScope(Image &in_image) :
			image(in_image), had_mipmaps(in_image.has_mipmaps()) {
		if (had_mipmaps) {
			image.clear_mipmaps();
		}
	}

	// The scope owns a reference and a promise to rebuild. Copying it would
	// rebuild twice, so all five special members are spelled out.
	MipmapRebuildScope(const MipmapRebuildScope &) = delete;
	MipmapRebuildScope &operator=(const MipmapRebuildScope &) = delete;
	MipmapRebuildScope(MipmapRebuildScope &&) = delete;
	MipmapRebuildScope &operator=(MipmapRebuildScope &&) = delete;

	~MipmapRebuildScope() {
		if (had_mipmaps) {
			image.generate_mipmaps();
		}
	}
};

// Index of the pixel that moves into position in_index when the image is
// rotated by 90 degrees. in_width and in_height are the size before turning.
int rotation_source_index(int in_index, int in_width, int in_height, ClockDirection in_direction) {
	if (in_direction == CLOCKWISE) {
		return (in_height - 1 - (in_index % in_height)) * in_width + (in_index / in_height);
	}
	return (in_index % in_height) * in_width + (in_width - 1 - (in_index / in_height));
}

// Turns a square image in place. Every pixel sits on a cycle of four, so the
// loop visits one quarter of the image and moves four pixels at a time.
void rotate_square(const PixelGrid &in_grid, int in_size, ClockDirection in_direction) {
	uint8_t held[16];

	for (int y = 0; y < in_size / 2; y++) {
		for (int x = 0; x < (in_size + 1) / 2; x++) {
			int current = y * in_size + x;
			memcpy(held, in_grid.bytes + current * in_grid.pixel_bytes, in_grid.pixel_bytes);
			for (int step = 0; step < 3; step++) {
				const int source = rotation_source_index(current, in_size, in_size, in_direction);
				memcpy(in_grid.bytes + current * in_grid.pixel_bytes, in_grid.bytes + source * in_grid.pixel_bytes, in_grid.pixel_bytes);
				current = source;
			}
			memcpy(in_grid.bytes + current * in_grid.pixel_bytes, held, in_grid.pixel_bytes);
		}
	}
}

// Marks which pixel indexes a rotation has already moved.
class VisitedSet {
	LocalVector<uint64_t> words;

public:
	explicit VisitedSet(int in_count) {
		words.resize_initialized((uint32_t(in_count) + 63) / 64);
	}

	bool contains(int in_index) const {
		return (words[uint32_t(in_index) / 64] >> (in_index % 64)) & 1;
	}

	void add(int in_index) {
		words[uint32_t(in_index) / 64] |= uint64_t(1) << (in_index % 64);
	}
};

// Moves the pixels of one permutation cycle, starting at in_start. Every pixel
// takes the value of the pixel that rotates into its place.
void rotate_cycle(const PixelGrid &in_grid, int in_start, int in_height, ClockDirection in_direction, VisitedSet &io_visited) {
	uint8_t held[16];
	const size_t pixel_bytes = in_grid.pixel_bytes;
	memcpy(held, in_grid.bytes + in_start * pixel_bytes, pixel_bytes);

	int current = in_start;
	io_visited.add(current);
	int source = rotation_source_index(current, in_grid.width, in_height, in_direction);
	while (source != in_start) {
		memcpy(in_grid.bytes + current * pixel_bytes, in_grid.bytes + source * pixel_bytes, pixel_bytes);
		io_visited.add(source);
		current = source;
		source = rotation_source_index(current, in_grid.width, in_height, in_direction);
	}
	memcpy(in_grid.bytes + current * pixel_bytes, held, pixel_bytes);
}

// Turns a rectangular image in place. The cycles have no fixed length, so a
// bit set remembers which pixels are done and each cycle is walked once.
void rotate_rectangle(const PixelGrid &in_grid, int in_height, ClockDirection in_direction) {
	const int pixel_count = in_grid.width * in_height;
	VisitedSet visited(pixel_count);

	for (int index = 0; index < pixel_count; index++) {
		if (visited.contains(index)) {
			continue;
		}
		if (rotation_source_index(index, in_grid.width, in_height, in_direction) == index) {
			visited.add(index);
			continue;
		}
		rotate_cycle(in_grid, index, in_height, in_direction, visited);
	}
}

} // namespace

void Image::crop_from_point(int in_x, int in_y, int in_width, int in_height) {
	RETURN_IF_MSG(is_compressed(), "Cannot crop in compressed image formats.");
	RETURN_IF_MSG(in_x < 0, "Start x position cannot be smaller than 0.");
	RETURN_IF_MSG(in_y < 0, "Start y position cannot be smaller than 0.");
	RETURN_IF_MSG(in_width <= 0, "Width of image must be greater than 0.");
	RETURN_IF_MSG(in_height <= 0, "Height of image must be greater than 0.");
	RETURN_IF_MSG(in_x + in_width > MAX_WIDTH, vformat("End x position cannot be greater than %d.", MAX_WIDTH));
	RETURN_IF_MSG(in_y + in_height > MAX_HEIGHT, vformat("End y position cannot be greater than %d.", MAX_HEIGHT));

	if (Rect2i(in_x, in_y, in_width, in_height) == Rect2i(0, 0, width, height)) {
		return;
	}

	// The result is a new image, so the rows are copied once and the part of
	// the rectangle that lies outside the old image stays zero from the constructor.
	Image cropped(in_width, in_height, false, format);
	_copy_visible_rows(cropped, Rect2i(in_x, in_y, in_width, in_height));

	if (has_mipmaps()) {
		cropped.generate_mipmaps();
	}
	_copy_internals_from(cropped);
}

void Image::_copy_visible_rows(Image &out_image, const Rect2i &in_area) const {
	const int columns = MIN(in_area.position.x + in_area.size.x, width) - in_area.position.x;
	const int rows = MIN(in_area.position.y + in_area.size.y, height) - in_area.position.y;
	if (columns <= 0 || rows <= 0) {
		return;
	}

	const size_t pixel_bytes = get_format_pixel_size(format);
	const uint8_t *source = data.ptr();
	uint8_t *target = out_image.data.ptrw();

	for (int row = 0; row < rows; row++) {
		const size_t source_offset = (size_t(in_area.position.y + row) * width + in_area.position.x) * pixel_bytes;
		const size_t target_offset = size_t(row) * in_area.size.x * pixel_bytes;
		memcpy(target + target_offset, source + source_offset, size_t(columns) * pixel_bytes);
	}
}

void Image::crop(int in_width, int in_height) {
	crop_from_point(0, 0, in_width, in_height);
}

void Image::rotate_90(ClockDirection in_direction) {
	RETURN_IF_MSG(is_compressed(), "Cannot rotate in compressed image formats.");
	RETURN_IF_MSG(width <= 0, vformat("The Image width specified (%d pixels) must be greater than 0 pixels.", width));
	RETURN_IF_MSG(height <= 0, vformat("The Image height specified (%d pixels) must be greater than 0 pixels.", height));

	MipmapRebuildScope rebuild(*this);
	const PixelGrid grid = { data.ptrw(), width, size_t(get_format_pixel_size(format)) };

	if (width == height) {
		rotate_square(grid, width, in_direction);
		return;
	}

	rotate_rectangle(grid, height, in_direction);
	SWAP(width, height);
}

void Image::rotate_180() {
	RETURN_IF_MSG(is_compressed(), "Cannot rotate in compressed image formats.");
	RETURN_IF_MSG(width <= 0, vformat("The Image width specified (%d pixels) must be greater than 0 pixels.", width));
	RETURN_IF_MSG(height <= 0, vformat("The Image height specified (%d pixels) must be greater than 0 pixels.", height));

	MipmapRebuildScope rebuild(*this);
	const PixelGrid grid = { data.ptrw(), width, size_t(get_format_pixel_size(format)) };

	// Turning by 180 degrees reverses the order of all pixels.
	const size_t pixel_count = size_t(width) * height;
	for (size_t index = 0; index < pixel_count / 2; index++) {
		swap_regions(grid.bytes + index * grid.pixel_bytes, grid.bytes + (pixel_count - 1 - index) * grid.pixel_bytes, grid.pixel_bytes);
	}
}

void Image::flip_y() {
	RETURN_IF_MSG(is_compressed(), "Cannot flip_y in compressed image formats.");

	MipmapRebuildScope rebuild(*this);
	const PixelGrid grid = { data.ptrw(), width, size_t(get_format_pixel_size(format)) };
	const size_t row_bytes = size_t(width) * grid.pixel_bytes;

	for (int y = 0; y < height / 2; y++) {
		swap_regions(grid.pixel_at(0, y), grid.pixel_at(0, height - 1 - y), row_bytes);
	}
}

void Image::flip_x() {
	RETURN_IF_MSG(is_compressed(), "Cannot flip_x in compressed image formats.");

	MipmapRebuildScope rebuild(*this);
	const PixelGrid grid = { data.ptrw(), width, size_t(get_format_pixel_size(format)) };

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width / 2; x++) {
			swap_regions(grid.pixel_at(x, y), grid.pixel_at(width - 1 - x, y), grid.pixel_bytes);
		}
	}
}

Image::MipmapChain Image::_measure_chain(int in_width, int in_height, Format in_format, int in_last_level) {
	const int pixel_bytes = get_format_pixel_size(in_format);
	const int block_edge = get_format_block_size(in_format);
	const bool to_smallest = in_last_level < 0;

	MipmapChain chain;
	int level_width = in_width;
	int level_height = in_height;
	int level = 0;

	while (true) {
		const int64_t padded_pixels = int64_t(pad_to_block(level_width, block_edge)) * pad_to_block(level_height, block_edge);
		chain.bytes += get_format_pixels_shifted(in_format, padded_pixels * pixel_bytes);

		if (to_smallest && level_width == 1 && level_height == 1) {
			break;
		}
		level_width = MAX(1, level_width >> 1);
		level_height = MAX(1, level_height >> 1);
		chain.next_size = Size2i(level_width, level_height);

		if (level == in_last_level) {
			break;
		}
		level++;
	}

	chain.mipmap_count = level;
	return chain;
}

int64_t Image::get_image_data_size(int in_width, int in_height, Format in_format, bool in_mipmaps) {
	return _measure_chain(in_width, in_height, in_format, in_mipmaps ? -1 : 0).bytes;
}

int Image::get_image_required_mipmaps(int in_width, int in_height, Format in_format) {
	return _measure_chain(in_width, in_height, in_format, -1).mipmap_count;
}

// Here mipmap 0 is the first reduced level, not the base image. That is why
// the offset helpers below count one level less.
Size2i Image::get_image_mipmap_size(int in_width, int in_height, Format in_format, int in_mipmap) {
	return _measure_chain(in_width, in_height, in_format, in_mipmap).next_size;
}

int64_t Image::get_image_mipmap_offset(int in_width, int in_height, Format in_format, int in_mipmap) {
	if (in_mipmap <= 0) {
		return 0;
	}
	return _measure_chain(in_width, in_height, in_format, in_mipmap - 1).bytes;
}

int64_t Image::get_image_mipmap_offset_and_dimensions(int in_width, int in_height, Format in_format, int in_mipmap, int &out_w, int &out_h) {
	if (in_mipmap <= 0) {
		out_w = in_width;
		out_h = in_height;
		return 0;
	}
	const MipmapChain chain = _measure_chain(in_width, in_height, in_format, in_mipmap - 1);
	out_w = chain.next_size.x;
	out_h = chain.next_size.y;
	return chain.bytes;
}

namespace {

// Rounds a unit value to the nearest whole step of a field that holds 0 to in_max.
template <typename T>
_FORCE_INLINE_ T quantize_unit(float in_value, float in_max) {
	return static_cast<T>(CLAMP(in_value * in_max + 0.5f, 0.0f, in_max));
}

// Where one colour channel sits inside a packed 16 bit pixel.
struct ChannelBits {
	int shift;
	uint32_t max;
};

constexpr ChannelBits RGBA4444_FIELDS[4] = { { 12, 15 }, { 8, 15 }, { 4, 15 }, { 0, 15 } };
constexpr ChannelBits RGB565_FIELDS[3] = { { 11, 31 }, { 5, 63 }, { 0, 31 } };

_FORCE_INLINE_ float read_field(uint16_t in_bits, const ChannelBits &in_field) {
	return ((in_bits >> in_field.shift) & in_field.max) / double(in_field.max);
}

_FORCE_INLINE_ uint16_t write_field(float in_value, const ChannelBits &in_field) {
	return quantize_unit<uint16_t>(in_value, float(in_field.max)) << in_field.shift;
}

_FORCE_INLINE_ Color unpack_rgba4444(uint16_t in_bits) {
	return Color(read_field(in_bits, RGBA4444_FIELDS[0]), read_field(in_bits, RGBA4444_FIELDS[1]), read_field(in_bits, RGBA4444_FIELDS[2]), read_field(in_bits, RGBA4444_FIELDS[3]));
}

_FORCE_INLINE_ uint16_t pack_rgba4444(const Color &in_color) {
	return write_field(in_color.r, RGBA4444_FIELDS[0]) | write_field(in_color.g, RGBA4444_FIELDS[1]) | write_field(in_color.b, RGBA4444_FIELDS[2]) | write_field(in_color.a, RGBA4444_FIELDS[3]);
}

_FORCE_INLINE_ Color unpack_rgb565(uint16_t in_bits) {
	return Color(read_field(in_bits, RGB565_FIELDS[0]), read_field(in_bits, RGB565_FIELDS[1]), read_field(in_bits, RGB565_FIELDS[2]), 1.0);
}

_FORCE_INLINE_ uint16_t pack_rgb565(const Color &in_color) {
	return write_field(in_color.r, RGB565_FIELDS[0]) | write_field(in_color.g, RGB565_FIELDS[1]) | write_field(in_color.b, RGB565_FIELDS[2]);
}

_FORCE_INLINE_ Color unpack_rgbe9995(uint32_t in_bits) {
	return Color::from_rgbe9995(in_bits);
}

_FORCE_INLINE_ uint32_t pack_rgbe9995(const Color &in_color) {
	return in_color.to_rgbe9995();
}

// A normal map stores a unit vector with each part moved from [-1, 1] to
// [0, 1]. This restores the unit length after the parts were averaged.
Vector3 renormalize_encoded_vector(Vector3 in_encoded) {
	in_encoded *= 2.0;
	in_encoded -= Vector3(1, 1, 1);
	in_encoded.normalize();
	in_encoded += Vector3(1, 1, 1);
	in_encoded *= 0.5;
	return in_encoded;
}

// The next four types describe how a pixel format averages four neighbors
// into one. Component is the type of one stored value. Formats with colour
// channels also say how to renormalize a three part vector.
template <typename T, int MAX_VALUE>
struct IntegerSamples {
	using Component = T;

	static T average(T in_a, T in_b, T in_c, T in_d) {
		return static_cast<T>((in_a + in_b + in_c + in_d + 2) >> 2);
	}

	static void renormalize(T *io_rgb) {
		Vector3 n = renormalize_encoded_vector(Vector3(io_rgb[0] / double(MAX_VALUE), io_rgb[1] / double(MAX_VALUE), io_rgb[2] / double(MAX_VALUE)));
		n *= MAX_VALUE;
		io_rgb[0] = CLAMP(int(Math::round(n.x)), 0, MAX_VALUE);
		io_rgb[1] = CLAMP(int(Math::round(n.y)), 0, MAX_VALUE);
		io_rgb[2] = CLAMP(int(Math::round(n.z)), 0, MAX_VALUE);
	}
};

struct FloatSamples {
	using Component = float;

	static float average(float in_a, float in_b, float in_c, float in_d) {
		return (in_a + in_b + in_c + in_d) * 0.25f;
	}

	static void renormalize(float *io_rgb) {
		const Vector3 n = renormalize_encoded_vector(Vector3(io_rgb[0], io_rgb[1], io_rgb[2]));
		io_rgb[0] = n.x;
		io_rgb[1] = n.y;
		io_rgb[2] = n.z;
	}
};

struct HalfSamples {
	using Component = uint16_t;

	static uint16_t average(uint16_t in_a, uint16_t in_b, uint16_t in_c, uint16_t in_d) {
		return Math::make_half_float((Math::half_to_float(in_a) + Math::half_to_float(in_b) + Math::half_to_float(in_c) + Math::half_to_float(in_d)) * 0.25f);
	}

	static void renormalize(uint16_t *io_rgb) {
		const Vector3 n = renormalize_encoded_vector(Vector3(Math::half_to_float(io_rgb[0]), Math::half_to_float(io_rgb[1]), Math::half_to_float(io_rgb[2])));
		io_rgb[0] = Math::make_half_float(n.x);
		io_rgb[1] = Math::make_half_float(n.y);
		io_rgb[2] = Math::make_half_float(n.z);
	}
};

// Packed pixels hold all channels in one value, so they are averaged as colors.
template <typename T, Color (*UNPACK)(T), T (*PACK)(const Color &)>
struct PackedSamples {
	using Component = T;

	static T average(T in_a, T in_b, T in_c, T in_d) {
		return PACK((UNPACK(in_a) + UNPACK(in_b) + UNPACK(in_c) + UNPACK(in_d)) * 0.25f);
	}
};

using Rgba4444Samples = PackedSamples<uint16_t, unpack_rgba4444, pack_rgba4444>;
using Rgb565Samples = PackedSamples<uint16_t, unpack_rgb565, pack_rgb565>;
using Rgbe9995Samples = PackedSamples<uint32_t, unpack_rgbe9995, pack_rgbe9995>;

// Writes the next smaller mipmap level. Each target pixel is the average of a
// block of 2x2 source pixels. Odd source sizes drop their last row or column.
template <typename Samples, int CHANNELS, bool RENORMALIZE>
void halve_level(const typename Samples::Component *in_source, typename Samples::Component *out_target, uint32_t in_width, uint32_t in_height) {
	using Component = typename Samples::Component;
	const uint32_t target_width = MAX(in_width >> 1, 1u);
	const uint32_t target_height = MAX(in_height >> 1, 1u);

	// A level that is one pixel wide or high has no neighbor on that side,
	// so the pixel is averaged with itself.
	const size_t right_step = in_width == 1 ? 0 : CHANNELS;
	const size_t down_step = in_height == 1 ? 0 : size_t(in_width) * CHANNELS;

	for (uint32_t row = 0; row < target_height; row++) {
		const Component *upper = in_source + size_t(row) * 2 * down_step;
		const Component *lower = upper + down_step;
		Component *target = out_target + size_t(row) * target_width * CHANNELS;

		for (uint32_t column = 0; column < target_width; column++) {
			for (int channel = 0; channel < CHANNELS; channel++) {
				target[channel] = Samples::average(upper[channel], upper[channel + right_step], lower[channel], lower[channel + right_step]);
			}
			if constexpr (RENORMALIZE) {
				Samples::renormalize(target);
			}
			target += CHANNELS;
			upper += right_step * 2;
			lower += right_step * 2;
		}
	}
}

// Picks the channel count at run time. Only the three and four channel
// formats can hold a normal, so only those renormalize.
template <typename Samples>
void halve_level_of_channels(int in_channels, bool in_renormalize, const uint8_t *in_source, uint8_t *out_target, uint32_t in_width, uint32_t in_height) {
	using Component = typename Samples::Component;
	const Component *source = reinterpret_cast<const Component *>(in_source);
	Component *target = reinterpret_cast<Component *>(out_target);

	switch (in_channels) {
		case 1:
			halve_level<Samples, 1, false>(source, target, in_width, in_height);
			break;
		case 2:
			halve_level<Samples, 2, false>(source, target, in_width, in_height);
			break;
		case 3:
			if (in_renormalize) {
				halve_level<Samples, 3, true>(source, target, in_width, in_height);
			} else {
				halve_level<Samples, 3, false>(source, target, in_width, in_height);
			}
			break;
		case 4:
			if (in_renormalize) {
				halve_level<Samples, 4, true>(source, target, in_width, in_height);
			} else {
				halve_level<Samples, 4, false>(source, target, in_width, in_height);
			}
			break;
	}
}

template <typename Samples>
void halve_level_of_packed(const uint8_t *in_source, uint8_t *out_target, uint32_t in_width, uint32_t in_height) {
	using Component = typename Samples::Component;
	halve_level<Samples, 1, false>(reinterpret_cast<const Component *>(in_source), reinterpret_cast<Component *>(out_target), in_width, in_height);
}

// Formats outside the list, such as the compressed ones, leave the target as it is.
void halve_pixels(Image::Format in_format, const uint8_t *in_source, uint8_t *out_target, uint32_t in_width, uint32_t in_height, bool in_renormalize) {
	const int pixel_bytes = Image::get_format_pixel_size(in_format);

	if (in_format >= Image::FORMAT_L8 && in_format <= Image::FORMAT_RGBA8) {
		halve_level_of_channels<IntegerSamples<uint8_t, 255>>(pixel_bytes, in_renormalize, in_source, out_target, in_width, in_height);
	} else if (in_format == Image::FORMAT_RGBA4444) {
		halve_level_of_packed<Rgba4444Samples>(in_source, out_target, in_width, in_height);
	} else if (in_format == Image::FORMAT_RGB565) {
		halve_level_of_packed<Rgb565Samples>(in_source, out_target, in_width, in_height);
	} else if (in_format >= Image::FORMAT_RF && in_format <= Image::FORMAT_RGBAF) {
		halve_level_of_channels<FloatSamples>(pixel_bytes / 4, in_renormalize, in_source, out_target, in_width, in_height);
	} else if (in_format >= Image::FORMAT_RH && in_format <= Image::FORMAT_RGBAH) {
		halve_level_of_channels<HalfSamples>(pixel_bytes / 2, in_renormalize, in_source, out_target, in_width, in_height);
	} else if (in_format == Image::FORMAT_RGBE9995) {
		halve_level_of_packed<Rgbe9995Samples>(in_source, out_target, in_width, in_height);
	} else if (in_format >= Image::FORMAT_R16 && in_format <= Image::FORMAT_RGBA16I) {
		halve_level_of_channels<IntegerSamples<uint16_t, 65535>>(pixel_bytes / 2, in_renormalize, in_source, out_target, in_width, in_height);
	}
}

// The alpha values at the four corners of one cell between pixels.
struct CellAlphas {
	float top_left;
	float top_right;
	float bottom_left;
	float bottom_right;
};

// The share of a cell that passes the alpha test, estimated from a grid of
// samples that interpolate between the corner alphas.
float cell_coverage(const CellAlphas &in_alphas, float in_alpha_ref) {
	constexpr uint32_t SAMPLES_PER_AXIS = 4;
	float passing_samples = 0.0f;

	for (uint32_t row = 0; row < SAMPLES_PER_AXIS; row++) {
		const float fy = (row + 0.5f) / SAMPLES_PER_AXIS;
		for (uint32_t column = 0; column < SAMPLES_PER_AXIS; column++) {
			const float fx = (column + 0.5f) / SAMPLES_PER_AXIS;
			const float alpha = in_alphas.top_left * (1 - fx) * (1 - fy) + in_alphas.top_right * fx * (1 - fy) + in_alphas.bottom_left * (1 - fx) * fy + in_alphas.bottom_right * fx * fy;
			if (alpha > in_alpha_ref) {
				passing_samples += 1.0f;
			}
		}
	}
	return passing_samples / (SAMPLES_PER_AXIS * SAMPLES_PER_AXIS);
}

// Summed area table of a normal map. The sum of the normals in any rectangle
// then costs four lookups, however large the rectangle is.
class NormalSummedAreaTable {
	int width;
	int height;
	LocalVector<double> sums;

	const double *sums_at(int in_x, int in_y) const {
		return sums.ptr() + (size_t(in_y) * width + in_x) * 3;
	}

public:
	explicit NormalSummedAreaTable(const Image &in_normal_map) :
			width(in_normal_map.get_width()), height(in_normal_map.get_height()) {
		sums.resize(uint32_t(width) * height * 3);
		double *table = sums.ptr();

		for (int y = 0; y < height; y++) {
			double row_total[3] = { 0, 0, 0 };
			for (int x = 0; x < width; x++) {
				const Color color = in_normal_map.get_pixel(x, y);
				const double nx = color.r * 2.0 - 1.0;
				const double ny = color.g * 2.0 - 1.0;
				// Normal maps may leave out the blue channel, so z is rebuilt from x and y.
				const double nz = Math::sqrt(MAX(0.0, 1.0 - (nx * nx + ny * ny)));
				row_total[0] += nx;
				row_total[1] += ny;
				row_total[2] += nz;

				double *cell = table + (size_t(y) * width + x) * 3;
				for (int part = 0; part < 3; part++) {
					cell[part] = row_total[part];
					if (y > 0) {
						cell[part] += sums_at(x, y - 1)[part];
					}
				}
			}
		}
	}

	// Average normal of the source pixels that one pixel of a smaller level
	// covers. The corner guards treat a corner in row 0 or column 0 as zero.
	Vector3 mean_normal_under(int in_x, int in_y, int in_level_width, int in_level_height) const {
		const int from_x = in_x * width / in_level_width;
		const int from_y = in_y * height / in_level_height;
		const int to_x = MIN((in_x + 1) * width / in_level_width - 1, width);
		const int to_y = MIN((in_y + 1) * height / in_level_height - 1, height);

		double sum[3] = { 0, 0, 0 };
		for (int part = 0; part < 3; part++) {
			if (from_x > 0 && from_y > 0) {
				sum[part] += sums_at(from_x - 1, from_y - 1)[part];
			}
			if (from_y > 0 && to_x > 0) {
				sum[part] -= sums_at(to_x, from_y - 1)[part];
			}
			if (from_x > 0 && to_y > 0) {
				sum[part] -= sums_at(from_x - 1, to_y)[part];
			}
			if (to_y > 0 && to_x > 0) {
				sum[part] += sums_at(to_x, to_y)[part];
			}
		}

		const double pixel_count = double((to_x - from_x + 1) * (to_y - from_y + 1));
		return Vector3(sum[0] / pixel_count, sum[1] / pixel_count, sum[2] / pixel_count);
	}
};

float get_roughness_channel(const Color &in_color, Image::RoughnessChannel in_channel) {
	switch (in_channel) {
		case Image::ROUGHNESS_CHANNEL_R:
			return in_color.r;
		case Image::ROUGHNESS_CHANNEL_G:
			return in_color.g;
		case Image::ROUGHNESS_CHANNEL_B:
			return in_color.b;
		case Image::ROUGHNESS_CHANNEL_L:
			return in_color.get_v();
		case Image::ROUGHNESS_CHANNEL_A:
			return in_color.a;
	}
	return 0.0f;
}

void set_roughness_channel(Color &io_color, Image::RoughnessChannel in_channel, float in_roughness) {
	switch (in_channel) {
		case Image::ROUGHNESS_CHANNEL_R:
			io_color.r = in_roughness;
			break;
		case Image::ROUGHNESS_CHANNEL_G:
			io_color.g = in_roughness;
			break;
		case Image::ROUGHNESS_CHANNEL_B:
			io_color.b = in_roughness;
			break;
		case Image::ROUGHNESS_CHANNEL_L:
			io_color.r = in_roughness;
			io_color.g = in_roughness;
			io_color.b = in_roughness;
			break;
		case Image::ROUGHNESS_CHANNEL_A:
			io_color.a = in_roughness;
			break;
	}
}

// Roughens a surface where the normals underneath it disagree. in_mean_length
// is the length of their average, which is 1 when they all agree.
float roughen_by_normal_spread(float in_roughness, float in_mean_length) {
	constexpr float MAX_ADDED_ROUGHNESS = 0.4f;
	float variance = 0;
	if (in_mean_length < 1.0f) {
		const float length_squared = in_mean_length * in_mean_length;
		const float kappa = (3.0f * in_mean_length - in_mean_length * length_squared) / (1.0f - length_squared);
		variance = 0.25f / kappa;
	}
	return Math::sqrt(in_roughness * in_roughness + MIN(3.0f * variance, MAX_ADDED_ROUGHNESS * MAX_ADDED_ROUGHNESS));
}

} // namespace

void Image::shrink_x2() {
	RETURN_IF(data.is_empty());
	Vector<uint8_t> shrunk;

	if (mipmaps) {
		// The first mipmap level is already half the size, so it becomes the base.
		const int64_t level_one_offset = get_mipmap_offset(1);
		shrunk.resize(data.size() - level_one_offset);
		RETURN_IF(shrunk.is_empty());
		memcpy(shrunk.ptrw(), data.ptr() + level_one_offset, shrunk.size());
	} else {
		RETURN_IF(is_compressed());
		shrunk.resize((width / 2) * (height / 2) * get_format_pixel_size(format));
		RETURN_IF(shrunk.is_empty());
		halve_pixels(format, data.ptr(), shrunk.ptrw(), width, height, false);
	}

	width = MAX(width / 2, 1);
	height = MAX(height / 2, 1);
	data = shrunk;
}

void Image::normalize() {
	const bool had_mipmaps = has_mipmaps();
	clear_mipmaps();

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			Color color = get_pixel(x, y);
			const Vector3 normal = renormalize_encoded_vector(Vector3(color.r, color.g, color.b));
			color.r = normal.x;
			color.g = normal.y;
			color.b = normal.z;
			set_pixel(x, y, color);
		}
	}

	if (had_mipmaps) {
		generate_mipmaps(true);
	}
}

float Image::_alpha_test_coverage(const LevelView &in_level, float in_alpha_ref, float in_alpha_scale) const {
	// A level that is one pixel wide or high has no neighbor on that side,
	// so a corner reuses the pixel itself.
	const uint32_t right_step = in_level.width == 1 ? 0 : 1;
	const uint32_t down_step = in_level.height == 1 ? 0 : in_level.width;

	// There is one cell between each pair of pixels, and always at least one cell.
	const uint32_t cell_count = MAX(1u, in_level.width - 1) * MAX(1u, in_level.height - 1);

	const auto scaled_alpha = [&](uint32_t in_pixel) -> float {
		return CLAMP(_get_color_at_ofs(in_level.pixels, in_pixel).a * in_alpha_scale, 0.0f, 1.0f);
	};

	// The cell number is used as the pixel number of its top left corner, which
	// lines up with the pixel grid only on the first row. Results depend on it.
	float covered_cells = 0.0f;
	for (uint32_t cell = 0; cell < cell_count; cell++) {
		const CellAlphas corners = {
			scaled_alpha(cell),
			scaled_alpha(cell + right_step),
			scaled_alpha(cell + down_step),
			scaled_alpha(cell + right_step + down_step)
		};
		covered_cells += cell_coverage(corners, in_alpha_ref);
	}
	return covered_cells / float(cell_count);
}

void Image::_scale_alpha_to_coverage(const LevelView &in_level, float in_desired_coverage, float in_alpha_ref) {
	float low_scale = 0.0f;
	float high_scale = 4.0f;
	float scale = 1.0f;
	float best_scale = 1.0f;
	float best_error = 999999.9f;

	// Bisection on the alpha scale, with at most 10 steps.
	for (int step = 0; step < 10; step++) {
		const float coverage = _alpha_test_coverage(in_level, in_alpha_ref, scale);

		const float error = Math::abs(coverage - in_desired_coverage);
		if (error < best_error) {
			best_error = error;
			best_scale = scale;
		}

		if (coverage < in_desired_coverage) {
			low_scale = scale;
		} else if (coverage > in_desired_coverage) {
			high_scale = scale;
		} else {
			break;
		}
		scale = (low_scale + high_scale) * 0.5f;
	}

	_scale_mipmap_alpha_bias(in_level, best_scale, 0.0f);
}

void Image::_scale_mipmap_alpha_bias(const LevelView &in_level, float in_scale, float in_bias) {
	const uint32_t pixel_count = in_level.width * in_level.height;
	for (uint32_t pixel = 0; pixel < pixel_count; pixel++) {
		Color color = _get_color_at_ofs(in_level.pixels, pixel);
		color.a = CLAMP(color.a * in_scale + in_bias, 0.0f, 1.0f);
		_set_color_at_ofs(in_level.pixels, pixel, color);
	}
}

Error Image::generate_mipmaps(bool in_renormalize, bool in_preserve_alpha_test_coverage, float in_alpha_test_threshold) {
	RETURN_VALUE_IF_MSG(is_compressed(), ERR_UNAVAILABLE, "Cannot generate mipmaps from compressed image formats.");
	RETURN_VALUE_IF_MSG(width == 0 || height == 0, ERR_UNCONFIGURED, "Cannot generate mipmaps with width or height equal to 0.");

	const MipmapChain chain = _measure_chain(width, height, format, -1);
	data.resize(chain.bytes);
	uint8_t *pixels = data.ptrw();

	LevelView previous = { pixels, uint32_t(width), uint32_t(height) };
	const float desired_coverage = in_preserve_alpha_test_coverage ? _alpha_test_coverage(previous, in_alpha_test_threshold, 1.0f) : 0.0f;

	for (int level = 1; level <= chain.mipmap_count; level++) {
		int64_t offset;
		int level_width, level_height;
		_locate_mipmap(level, offset, level_width, level_height);

		const LevelView current = { pixels + offset, uint32_t(level_width), uint32_t(level_height) };
		halve_pixels(format, previous.pixels, current.pixels, previous.width, previous.height, in_renormalize);
		if (in_preserve_alpha_test_coverage) {
			_scale_alpha_to_coverage(current, desired_coverage, in_alpha_test_threshold);
		}
		previous = current;
	}

	mipmaps = true;
	return OK;
}

Error Image::generate_mipmap_roughness(RoughnessChannel in_roughness_channel, const Ref<Image> &in_normal_map) {
	RETURN_VALUE_IF_MSG(in_normal_map.is_null() || in_normal_map->is_empty(), ERR_INVALID_PARAMETER, "Must provide a valid normal map for roughness mipmaps");

	Ref<Image> normal_map = in_normal_map->duplicate();
	if (normal_map->is_compressed()) {
		normal_map->decompress();
	}
	const NormalSummedAreaTable normals(*normal_map.ptr());

	// Without mipmaps there are no levels to adjust.
	uint8_t *pixels = data.ptrw();
	for (int level = 1; level <= get_mipmap_count(); level++) {
		int64_t offset;
		int level_width, level_height;
		_locate_mipmap(level, offset, level_width, level_height);
		uint8_t *level_pixels = pixels + offset;

		for (int y = 0; y < level_height; y++) {
			for (int x = 0; x < level_width; x++) {
				const float mean_length = normals.mean_normal_under(x, y, level_width, level_height).length();
				const int pixel = y * level_width + x;

				Color color = _get_color_at_ofs(level_pixels, pixel);
				set_roughness_channel(color, in_roughness_channel, roughen_by_normal_spread(get_roughness_channel(color, in_roughness_channel), mean_length));
				_set_color_at_ofs(level_pixels, pixel, color);
			}
		}
	}

	return OK;
}

void Image::clear_mipmaps() {
	if (!mipmaps || is_empty()) {
		return;
	}

	int64_t first_level_offset;
	int unused_width, unused_height;
	_locate_mipmap(1, first_level_offset, unused_width, unused_height);
	data.resize(first_level_offset);

	mipmaps = false;
}

bool Image::is_empty() const {
	return data.is_empty();
}

const Vector<uint8_t> &Image::get_data() const {
	return data;
}

const uint8_t *Image::ptr() const {
	return data.ptr();
}

uint8_t *Image::ptrw() {
	return data.ptrw();
}

int64_t Image::get_data_size() const {
	return data.size();
}

namespace {

// Prints the reason and returns false when an image of this size and format
// cannot be created. The checks run in the order users see them fail.
bool accepts_image_layout(int in_width, int in_height, Image::Format in_format) {
	RETURN_VALUE_IF_MSG(in_width <= 0, false, vformat("The Image width specified (%d pixels) must be greater than 0 pixels.", in_width));
	RETURN_VALUE_IF_MSG(in_height <= 0, false, vformat("The Image height specified (%d pixels) must be greater than 0 pixels.", in_height));
	RETURN_VALUE_IF_MSG(in_width > Image::MAX_WIDTH, false,
			vformat("The Image width specified (%d pixels) cannot be greater than %d pixels.", in_width, Image::MAX_WIDTH));
	RETURN_VALUE_IF_MSG(in_height > Image::MAX_HEIGHT, false,
			vformat("The Image height specified (%d pixels) cannot be greater than %d pixels.", in_height, Image::MAX_HEIGHT));
	// A 64-bit product, because two valid edges can overflow an int.
	RETURN_VALUE_IF_MSG(int64_t(in_width) * in_height > Image::MAX_PIXELS, false,
			vformat("Too many pixels for Image. Maximum is %dx%d = %d pixels.", Image::MAX_WIDTH, Image::MAX_HEIGHT, Image::MAX_PIXELS));
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_format, Image::FORMAT_MAX, false,
			vformat("The Image format specified (%d) is out of range. See Image's Format enum.", in_format));
	return true;
}

// Names the layout in the "wrong data size" error, for example
// "16x16x4 (RGBA8 with 5 mipmaps)".
String describe_layout(int in_width, int in_height, Image::Format in_format, bool in_use_mipmaps) {
	String mipmap_text = "without mipmaps";
	if (in_use_mipmaps) {
		const int levels = Image::get_image_required_mipmaps(in_width, in_height, in_format);
		mipmap_text = levels == 1 ? "with 1 mipmap" : vformat("with %d mipmaps", levels);
	}
	return vformat("%dx%dx%d (%s %s)", in_width, in_height, Image::get_format_pixel_size(in_format), Image::get_format_name(in_format), mipmap_text);
}

} // namespace

Ref<Image> Image::create_empty(int in_width, int in_height, bool in_use_mipmaps, Format in_format) {
	Ref<Image> image;
	image.instantiate();
	image->initialize_data(in_width, in_height, in_use_mipmaps, in_format);
	return image;
}

Ref<Image> Image::create_from_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data) {
	Ref<Image> image;
	image.instantiate();
	image->initialize_data(in_width, in_height, in_use_mipmaps, in_format, in_data);
	return image;
}

void Image::set_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data) {
	initialize_data(in_width, in_height, in_use_mipmaps, in_format, in_data);
}

Image::Image(int in_width, int in_height, bool in_use_mipmaps, Format in_format) {
	initialize_data(in_width, in_height, in_use_mipmaps, in_format);
}

Image::Image(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data) {
	initialize_data(in_width, in_height, in_use_mipmaps, in_format, in_data);
}

Image::Image(const char **in_xpm) {
	initialize_data(in_xpm);
}

void Image::initialize_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format) {
	if (!accepts_image_layout(in_width, in_height, in_format)) {
		return;
	}

	const int64_t byte_count = _measure_chain(in_width, in_height, in_format, in_use_mipmaps ? -1 : 0).bytes;
	data.resize(byte_count);
	// Resizing keeps old bytes when the size is unchanged, so clear them here.
	memset(data.ptrw(), 0, byte_count);

	width = in_width;
	height = in_height;
	mipmaps = in_use_mipmaps;
	format = in_format;
}

void Image::initialize_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data) {
	if (!accepts_image_layout(in_width, in_height, in_format)) {
		return;
	}

	const int64_t expected_bytes = _measure_chain(in_width, in_height, in_format, in_use_mipmaps ? -1 : 0).bytes;
	if (unlikely(in_data.size() != expected_bytes)) {
		RETURN_AFTER_ERROR_MSG(vformat("Expected Image data size of %s = %d bytes, got %d bytes instead.",
				describe_layout(in_width, in_height, in_format, in_use_mipmaps), expected_bytes, in_data.size()));
	}

	width = in_width;
	height = in_height;
	format = in_format;
	data = in_data;
	mipmaps = in_use_mipmaps;
}

namespace {

// An XPM image is a list of text lines: a header, then one line per palette
// colour, then one line per pixel row.
struct XpmHeader {
	int width = 0;
	int height = 0;
	int colour_count = 0;
	int chars_per_pixel = 0;
};

// The limits come from the XPM format: 16-bit sizes and at most five
// characters to name a palette entry.
constexpr int XPM_MAX_COLOURS = 32766;
constexpr int XPM_MAX_EDGE = 32767;
constexpr int XPM_MAX_CHARS_PER_PIXEL = 5;

// The header is "width height colors chars_per_pixel", split by spaces or tabs.
XpmHeader parse_xpm_header(const char *in_line) {
	const String line = String(in_line).replace_char('\t', ' ');
	XpmHeader header;
	header.width = line.get_slicec(' ', 0).to_int();
	header.height = line.get_slicec(' ', 1).to_int();
	header.colour_count = line.get_slicec(' ', 2).to_int();
	header.chars_per_pixel = line.get_slicec(' ', 3).to_int();
	return header;
}

bool is_supported_xpm(const XpmHeader &in_header) {
	return in_header.width > 0 && in_header.width <= XPM_MAX_EDGE &&
			in_header.height > 0 && in_header.height <= XPM_MAX_EDGE &&
			in_header.colour_count > 0 && in_header.colour_count <= XPM_MAX_COLOURS &&
			in_header.chars_per_pixel > 0 && in_header.chars_per_pixel <= XPM_MAX_CHARS_PER_PIXEL;
}

// Palette keys and pixel names are short ASCII strings cut from a longer line.
String make_xpm_key(const char *in_chars, int in_count) {
	char key[XPM_MAX_CHARS_PER_PIXEL + 1] = {};
	memcpy(key, in_chars, in_count);
	return String(key);
}

const char *skip_blanks(const char *in_text) {
	while (*in_text == ' ' || *in_text == '\t') {
		in_text++;
	}
	return in_text;
}

// Reads up to six hex digits as RRGGBB. Reading stops at the first character
// that is not a hex digit, and the channels after it stay zero.
void read_xpm_rgb(const char *in_digits, uint8_t out_rgb[3]) {
	uint8_t nibbles[6] = {};
	for (int i = 0; i < 6; i++) {
		const char digit = in_digits[i];
		if (is_digit(digit)) {
			nibbles[i] = digit - '0';
		} else if (digit >= 'A' && digit <= 'F') {
			nibbles[i] = digit - 'A' + 10;
		} else if (digit >= 'a' && digit <= 'f') {
			nibbles[i] = digit - 'a' + 10;
		} else {
			break;
		}
	}
	for (int channel = 0; channel < 3; channel++) {
		out_rgb[channel] = (nibbles[channel * 2] << 4) | nibbles[channel * 2 + 1];
	}
}

// One palette line is "<key> c #RRGGBB". Lines in any other form (for example
// a named colour) add nothing, and a pixel that uses their key then fails.
// Returns true when the colour read is the transparent mask colour.
bool read_xpm_palette_line(const char *in_line, const XpmHeader &in_header, HashMap<String, Color> &io_palette) {
	if (strlen(in_line) < size_t(in_header.chars_per_pixel)) {
		return false;
	}
	const String key = make_xpm_key(in_line, in_header.chars_per_pixel);

	const char *cursor = skip_blanks(in_line + in_header.chars_per_pixel);
	if (*cursor != 'c') {
		return false;
	}
	cursor = skip_blanks(cursor + 1);
	if (*cursor != '#') {
		return false;
	}

	uint8_t rgb[3];
	read_xpm_rgb(cursor + 1, rgb);

	// Pure magenta stands for a transparent pixel.
	if (rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 255) {
		io_palette[key] = Color(0, 0, 0, 0);
		return true;
	}
	io_palette[key] = Color(rgb[0] / 255.0, rgb[1] / 255.0, rgb[2] / 255.0, 1.0);
	return false;
}

// Fills one row of pixels. Returns false when the row is too short or names a
// key the palette does not have.
bool write_xpm_row(const char *in_row, const XpmHeader &in_header, const HashMap<String, Color> &in_palette, int in_pixel_bytes, uint8_t *out_pixels) {
	if (strlen(in_row) < size_t(in_header.width) * in_header.chars_per_pixel) {
		return false;
	}
	for (int x = 0; x < in_header.width; x++) {
		const String key = make_xpm_key(in_row + x * in_header.chars_per_pixel, in_header.chars_per_pixel);
		const Color *colour = in_palette.getptr(key);
		if (colour == nullptr) {
			return false;
		}
		for (int channel = 0; channel < in_pixel_bytes; channel++) {
			out_pixels[x * in_pixel_bytes + channel] = CLAMP((*colour)[channel] * 255, 0, 255);
		}
	}
	return true;
}

} // namespace

void Image::initialize_data(const char **in_xpm) {
	mipmaps = false;

	const XpmHeader header = parse_xpm_header(in_xpm[0]);
	RETURN_IF_MSG(!is_supported_xpm(header), "The XPM header is missing a value or one is outside the supported range.");

	HashMap<String, Color> palette;
	bool has_alpha = false;
	for (int i = 1; i <= header.colour_count; i++) {
		has_alpha |= read_xpm_palette_line(in_xpm[i], header, palette);
	}

	const Format pixel_format = has_alpha ? FORMAT_RGBA8 : FORMAT_RGB8;
	if (!accepts_image_layout(header.width, header.height, pixel_format)) {
		return;
	}
	initialize_data(header.width, header.height, false, pixel_format);

	const int pixel_bytes = get_format_pixel_size(pixel_format);
	for (int y = 0; y < header.height; y++) {
		const char *row = in_xpm[header.colour_count + 1 + y];
		uint8_t *row_pixels = data.ptrw() + int64_t(y) * header.width * pixel_bytes;
		RETURN_IF_MSG(!write_xpm_row(row, header, palette, pixel_bytes, row_pixels), vformat("XPM pixel row %d is too short or uses a key the palette lacks.", y));
	}
}

namespace {

// An alpha value below this counts as fully transparent and from
// ALPHA_OPAQUE_FROM up as fully opaque. Values between them need blending.
constexpr uint8_t ALPHA_CLEAR_BELOW = 2;
constexpr uint8_t ALPHA_OPAQUE_FROM = 254;

bool has_alpha_channel(Image::Format in_format) {
	switch (in_format) {
		case Image::FORMAT_RGBA8:
		case Image::FORMAT_RGBA4444:
		case Image::FORMAT_RGBAH:
		case Image::FORMAT_RGBAF:
		case Image::FORMAT_RGBA16:
		case Image::FORMAT_RGBA16I:
			return true;
		default:
			return false;
	}
}

// Reads the alpha of pixels 0 to in_pixel_count - 1 through in_alpha_at and
// stops early once it meets a value that needs blending.
template <typename AlphaAt>
Image::AlphaMode classify_alpha(int64_t in_pixel_count, AlphaAt in_alpha_at) {
	bool has_cutout = false;
	for (int64_t i = 0; i < in_pixel_count; i++) {
		const uint8_t alpha = in_alpha_at(i);
		if (alpha < ALPHA_CLEAR_BELOW) {
			has_cutout = true;
		} else if (alpha < ALPHA_OPAQUE_FROM) {
			return Image::ALPHA_BLEND;
		}
	}
	return has_cutout ? Image::ALPHA_BIT : Image::ALPHA_NONE;
}

// True when masking the alpha element of every pixel leaves nothing set.
// Each pixel holds in_stride elements of type T and alpha is element in_alpha_index.
template <typename T>
bool alpha_is_clear_everywhere(const uint8_t *in_bytes, int64_t in_pixel_count, int in_stride, int in_alpha_index, T in_mask) {
	for (int64_t i = 0; i < in_pixel_count; i++) {
		T value;
		memcpy(&value, in_bytes + (i * in_stride + in_alpha_index) * sizeof(T), sizeof(T));
		if ((value & in_mask) != 0) {
			return false;
		}
	}
	return true;
}

} // namespace

bool Image::is_invisible() const {
	int64_t base_bytes;
	int unused_width, unused_height;
	_locate_mipmap(1, base_bytes, unused_width, unused_height);
	if (base_bytes == 0) {
		return true;
	}

	// Only the first mipmap level is read. The masks skip the sign bit of
	// floating point alpha, so a negative zero still counts as clear.
	const uint8_t *bytes = data.ptr();
	switch (format) {
		case FORMAT_LA8:
			return alpha_is_clear_everywhere<uint8_t>(bytes, base_bytes / 2, 2, 1, 0xFF);
		case FORMAT_RGBA8:
			return alpha_is_clear_everywhere<uint8_t>(bytes, base_bytes / 4, 4, 3, 0xFF);
		case FORMAT_RGBA4444:
			return alpha_is_clear_everywhere<uint16_t>(bytes, base_bytes / 2, 1, 0, 0x000F);
		case FORMAT_RGBAH:
			return alpha_is_clear_everywhere<uint16_t>(bytes, base_bytes / 8, 4, 3, 0x7FFF);
		case FORMAT_RGBAF:
			return alpha_is_clear_everywhere<uint32_t>(bytes, base_bytes / 16, 4, 3, 0x7FFFFFFF);
		case FORMAT_RGBA16:
		case FORMAT_RGBA16I:
			return alpha_is_clear_everywhere<uint16_t>(bytes, base_bytes / 8, 4, 3, 0xFFFF);
		default:
			// Compressed formats and formats without alpha are presumed visible.
			return false;
	}
}

Image::AlphaMode Image::detect_alpha() const {
	if (data.is_empty()) {
		return ALPHA_NONE;
	}
	if (format == FORMAT_DXT3 || format == FORMAT_DXT5) {
		return ALPHA_BLEND;
	}

	int64_t base_bytes;
	int unused_width, unused_height;
	_locate_mipmap(1, base_bytes, unused_width, unused_height);
	const uint8_t *bytes = data.ptr();

	if (format == FORMAT_LA8) {
		return classify_alpha(base_bytes / 2, [bytes](int64_t i) { return bytes[i * 2 + 1]; });
	}
	if (format == FORMAT_RGBA8) {
		return classify_alpha(base_bytes / 4, [bytes](int64_t i) { return bytes[i * 4 + 3]; });
	}
	if (has_alpha_channel(format)) {
		// These keep alpha in other widths, so read it as a colour and scale it to 8 bits.
		return classify_alpha(base_bytes / get_format_pixel_size(format), [this, bytes](int64_t i) {
			return uint8_t(Math::round(CLAMP(_get_color_at_ofs(bytes, uint32_t(i)).a, 0.0f, 1.0f) * 255.0f));
		});
	}
	return ALPHA_NONE;
}

namespace {

// Imported images are not files in an exported project, so loading one by
// path only works in the editor.
void warn_if_imported_resource([[maybe_unused]] const String &in_path) {
#ifdef DEBUG_ENABLED
	if (in_path.begins_with("res://") && ResourceLoader::exists(in_path)) {
		PRINT_WARNING(vformat("Loaded resource as image file, this will not work on export: '%s'. Instead, import the image file as an Image resource and load it normally as a resource.", in_path));
	}
#endif
}

// The saver functions take a reference, and a const method only has a raw pointer.
Ref<Image> share(const Image *in_image) {
	return Ref<Image>(const_cast<Image *>(in_image));
}

bool accepts_webp_quality(bool in_lossy, float in_quality) {
	RETURN_VALUE_IF_MSG(in_lossy && !(0.0f <= in_quality && in_quality <= 1.0f), false,
			vformat("The WebP lossy quality was set to %f, which is not valid. WebP lossy quality must be between 0.0 and 1.0 (inclusive).", in_quality));
	return true;
}

} // namespace

Error Image::load(const String &in_path) {
	const String path = ResourceUID::ensure_path(in_path);
	warn_if_imported_resource(path);
	return ImageLoader::load_image(path, this);
}

Ref<Image> Image::load_from_file(const String &in_path) {
	const String path = ResourceUID::ensure_path(in_path);
	warn_if_imported_resource(path);

	Ref<Image> image;
	image.instantiate();
	const Error err = ImageLoader::load_image(path, image);
	if (err != OK) {
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Image>(), vformat("Failed to load image. Error %d", err));
	}
	return image;
}

Error Image::save_png(const String &in_path) const {
	if (save_png_func == nullptr) {
		return ERR_UNAVAILABLE;
	}
	return save_png_func(in_path, share(this));
}

Error Image::save_jpg(const String &in_path, float in_quality) const {
	if (save_jpg_func == nullptr) {
		return ERR_UNAVAILABLE;
	}
	return save_jpg_func(in_path, share(this), in_quality);
}

Error Image::save_exr(const String &in_path, bool in_grayscale, bool in_color_image, float in_max_value) const {
	if (save_exr_func == nullptr) {
		return ERR_UNAVAILABLE;
	}
	return save_exr_func(in_path, share(this), in_grayscale, in_color_image, in_max_value);
}

Error Image::save_dds(const String &in_path) const {
	if (save_dds_func == nullptr) {
		return ERR_UNAVAILABLE;
	}
	return save_dds_func(in_path, share(this));
}

Error Image::save_webp(const String &in_path, const bool in_lossy, const float in_quality) const {
	if (save_webp_func == nullptr) {
		return ERR_UNAVAILABLE;
	}
	if (!accepts_webp_quality(in_lossy, in_quality)) {
		return ERR_INVALID_PARAMETER;
	}
	return save_webp_func(in_path, share(this), in_lossy, in_quality);
}

Vector<uint8_t> Image::save_png_to_buffer() const {
	return _save_png_to_buffer();
}

Vector<uint8_t> Image::_save_png_to_buffer(bool in_fast) const {
	if (save_png_buffer_func == nullptr) {
		return Vector<uint8_t>();
	}
	return save_png_buffer_func(share(this), in_fast);
}

Vector<uint8_t> Image::save_jpg_to_buffer(float in_quality) const {
	if (save_jpg_buffer_func == nullptr) {
		return Vector<uint8_t>();
	}
	return save_jpg_buffer_func(share(this), in_quality);
}

Vector<uint8_t> Image::save_exr_to_buffer(bool in_grayscale, bool in_color_image, float in_max_value) const {
	if (save_exr_buffer_func == nullptr) {
		return Vector<uint8_t>();
	}
	return save_exr_buffer_func(share(this), in_grayscale, in_color_image, in_max_value);
}

Vector<uint8_t> Image::save_dds_to_buffer() const {
	if (save_dds_buffer_func == nullptr) {
		return Vector<uint8_t>();
	}
	return save_dds_buffer_func(share(this));
}

Vector<uint8_t> Image::save_webp_to_buffer(const bool in_lossy, const float in_quality) const {
	if (save_webp_buffer_func == nullptr) {
		return Vector<uint8_t>();
	}
	if (!accepts_webp_quality(in_lossy, in_quality)) {
		return Vector<uint8_t>();
	}
	return save_webp_buffer_func(share(this), in_lossy, in_quality);
}

namespace {

bool is_astc_format(Image::Format in_format) {
	return (in_format >= Image::FORMAT_ASTC_4x4 && in_format <= Image::FORMAT_ASTC_8x8_HDR) ||
			(in_format >= Image::FORMAT_ASTC_6x6 && in_format <= Image::FORMAT_ASTC_6x6_HDR);
}

using Decompressor = void (*)(Image *);

// Picks the decompressor that handles a format, or null when no module
// registered one. Each family of block formats has its own module.
Decompressor find_decompressor(Image::Format in_format) {
	if ((in_format >= Image::FORMAT_DXT1 && in_format <= Image::FORMAT_RGTC_RG) || in_format == Image::FORMAT_DXT5_RA_AS_RG) {
		return Image::_image_decompress_bc;
	}
	if (in_format >= Image::FORMAT_BPTC_RGBA && in_format <= Image::FORMAT_BPTC_RGBFU) {
		return Image::_image_decompress_bptc;
	}
	if (in_format == Image::FORMAT_ETC) {
		return Image::_image_decompress_etc1;
	}
	if (in_format >= Image::FORMAT_ETC2_R11 && in_format <= Image::FORMAT_ETC2_RA_AS_RG) {
		return Image::_image_decompress_etc2;
	}
	if (is_astc_format(in_format)) {
		return Image::_image_decompress_astc;
	}
	return nullptr;
}

// Tries the GPU encoders, which exist for BC6/BC7 and S3TC only. Returns true
// when the image was compressed. On false the caller uses the CPU encoders.
bool compress_on_gpu(Image &io_image, Image::CompressMode in_mode, Image::UsedChannels in_channels, Image::BPTCFormat in_bptc_format) {
	if (!bool(GET_PROJECT_SETTING("rendering/textures/vram_compression/compress_with_gpu"))) {
		return false;
	}
	const Image::Format format = io_image.get_format();

	switch (in_mode) {
		case Image::COMPRESS_BPTC:
			// BC7 is unsupported currently, so only float source formats go to the GPU.
			return format >= Image::FORMAT_RF && format <= Image::FORMAT_RGBE9995 && Image::_image_compress_bptc_rd_func &&
					Image::_image_compress_bptc_rd_func(&io_image, in_channels, in_bptc_format) == OK;
		case Image::COMPRESS_S3TC:
			return Image::_image_compress_bc_rd_func && Image::_image_compress_bc_rd_func(&io_image, in_channels) == OK;
		default:
			return false;
	}
}

} // namespace

bool Image::is_compressed() const {
	return is_format_compressed(format);
}

bool Image::is_format_compressed(Format in_format) {
	return (in_format >= FORMAT_DXT1 && in_format <= FORMAT_ASTC_8x8_HDR) || (in_format >= FORMAT_ASTC_6x6 && in_format <= FORMAT_ASTC_6x6_HDR);
}

Error Image::decompress() {
	const Decompressor decompressor = find_decompressor(format);
	if (decompressor == nullptr) {
		return ERR_UNAVAILABLE;
	}
	decompressor(this);
	return OK;
}

bool Image::can_decompress(const String &in_format_tag) {
	if (in_format_tag == "astc") {
		return _image_decompress_astc != nullptr;
	}
	if (in_format_tag == "bptc") {
		return _image_decompress_bptc != nullptr;
	}
	if (in_format_tag == "etc2") {
		return _image_decompress_etc2 != nullptr;
	}
	if (in_format_tag == "s3tc") {
		return _image_decompress_bc != nullptr;
	}
	return false;
}

Error Image::compress(CompressMode in_mode, CompressSource in_source, CompressProfile in_profile) {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_mode, COMPRESS_MAX, ERR_INVALID_PARAMETER, "Invalid compress mode.");
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_source, COMPRESS_SOURCE_MAX, ERR_INVALID_PARAMETER, "Invalid compress source.");
	return compress_from_channels(in_mode, detect_used_channels(in_source), in_profile);
}

Error Image::compress_from_channels(CompressMode in_mode, UsedChannels in_channels, CompressProfile in_profile) {
	return _compress_from_channels(in_mode, in_channels, in_profile, BPTC_DETECT);
}

Error Image::_compress_from_channels(CompressMode in_mode, UsedChannels in_channels, CompressProfile in_profile, BPTCFormat in_bptc_format) {
	RETURN_VALUE_IF(data.is_empty(), ERR_INVALID_DATA);

	if (compress_on_gpu(*this, in_mode, in_channels, in_bptc_format)) {
		return OK;
	}

	switch (in_mode) {
		case COMPRESS_S3TC:
			RETURN_VALUE_IF_NULL(_image_compress_bc_func, ERR_UNAVAILABLE);
			_image_compress_bc_func(this, in_channels);
			return OK;
		case COMPRESS_ETC:
			RETURN_VALUE_IF_NULL(_image_compress_etc1_func, ERR_UNAVAILABLE);
			_image_compress_etc1_func(this);
			return OK;
		case COMPRESS_ETC2:
			RETURN_VALUE_IF_NULL(_image_compress_etc2_func, ERR_UNAVAILABLE);
			_image_compress_etc2_func(this, in_channels);
			return OK;
		case COMPRESS_BPTC:
			RETURN_VALUE_IF_NULL(_image_compress_bptc_func, ERR_UNAVAILABLE);
			_image_compress_bptc_func(this, in_channels, in_bptc_format);
			return OK;
		case COMPRESS_ASTC:
			RETURN_VALUE_IF_NULL(_image_compress_astc_func, ERR_UNAVAILABLE);
			_image_compress_astc_func(this, in_channels, in_profile);
			return OK;
		case COMPRESS_MAX:
			break;
	}
	RETURN_VALUE_AFTER_ERROR(ERR_INVALID_PARAMETER);
}

namespace {

bool is_single_channel_format(Image::Format in_format) {
	switch (in_format) {
		case Image::FORMAT_R8:
		case Image::FORMAT_RH:
		case Image::FORMAT_RF:
		case Image::FORMAT_R16:
		case Image::FORMAT_R16I:
			return true;
		default:
			return false;
	}
}

// Which colour channels a scan of the pixels has found in use.
struct ChannelUse {
	bool red = false;
	bool green = false;
	bool blue = false;
	bool alpha = false;
	// False while every pixel seen so far has equal red, green and blue.
	bool colored = false;

	void observe(const Color &in_pixel) {
		red = red || in_pixel.r > 0.001;
		green = green || in_pixel.g > 0.001;
		blue = blue || in_pixel.b > 0.001;
		alpha = alpha || in_pixel.a < 0.999;
		colored = colored || in_pixel.r != in_pixel.g || in_pixel.r != in_pixel.b;
	}

	// More pixels cannot change the answer once every channel is in use.
	bool is_settled(bool in_format_has_alpha) const {
		return red && green && blue && colored && (alpha || !in_format_has_alpha);
	}

	Image::UsedChannels smallest_set() const {
		if (!colored) {
			return alpha ? Image::USED_CHANNELS_LA : Image::USED_CHANNELS_L;
		}
		if (alpha) {
			return Image::USED_CHANNELS_RGBA;
		}
		if (blue) {
			return Image::USED_CHANNELS_RGB;
		}
		return green ? Image::USED_CHANNELS_RG : Image::USED_CHANNELS_R;
	}
};

// Indexed by Image::UsedChannels.
constexpr Image::Format RAW_FORMAT_FOR_CHANNELS[] = {
	Image::FORMAT_L8,
	Image::FORMAT_LA8,
	Image::FORMAT_R8,
	Image::FORMAT_RG8,
	Image::FORMAT_RGB8,
	Image::FORMAT_RGBA8,
};

} // namespace

Image::UsedChannels Image::detect_used_channels(CompressSource in_source) const {
	RETURN_VALUE_IF(data.is_empty(), USED_CHANNELS_RGBA);
	RETURN_VALUE_IF(is_compressed(), USED_CHANNELS_RGBA);

	if (in_source == COMPRESS_SOURCE_NORMAL) {
		return USED_CHANNELS_RG;
	}
	// These formats have no channel to drop.
	if (format == FORMAT_L8) {
		return USED_CHANNELS_L;
	}
	if (is_single_channel_format(format)) {
		return USED_CHANNELS_R;
	}

	ChannelUse use;
	const bool format_has_alpha = has_alpha_channel(format);
	const uint8_t *bytes = data.ptr();
	const uint32_t pixel_count = width * height;
	for (uint32_t i = 0; i < pixel_count && !use.is_settled(format_has_alpha); i++) {
		use.observe(_get_color_at_ofs(bytes, i));
	}

	UsedChannels channels = use.smallest_set();
	if (in_source == COMPRESS_SOURCE_SRGB && (channels == USED_CHANNELS_R || channels == USED_CHANNELS_RG)) {
		// The sRGB variants of the block formats need three channels.
		channels = USED_CHANNELS_RGB;
	}
	return channels;
}

void Image::optimize_channels() {
	convert(RAW_FORMAT_FOR_CHANNELS[detect_used_channels()]);
}

namespace {

// A codec converts one stored channel value to the float a Color holds and
// back. Reading and writing a pixel is then the same loop for every format
// that stores whole channels.
struct Unorm8 {
	using Stored = uint8_t;

	static float read(uint8_t in_stored) { return in_stored / 255.0; }
	static uint8_t write(float in_value) { return quantize_unit<uint8_t>(in_value, 255.0f); }
};

struct Unorm16 {
	using Stored = uint16_t;

	static float read(uint16_t in_stored) { return in_stored / 65535.0f; }
	static uint16_t write(float in_value) { return quantize_unit<uint16_t>(in_value, 65535.0f); }
};

struct Float32 {
	using Stored = float;

	static float read(float in_stored) { return in_stored; }
	static float write(float in_value) { return in_value; }
};

struct Half16 {
	using Stored = uint16_t;

	static float read(uint16_t in_stored) { return Math::half_to_float(in_stored); }
	static uint16_t write(float in_value) { return Math::make_half_float(in_value); }
};

// Integer formats keep the raw count, so 3 reads back as 3.0 and not as 3/65535.
struct Integer16 {
	using Stored = uint16_t;

	static float read(uint16_t in_stored) { return in_stored; }
	static uint16_t write(float in_value) { return uint16_t(CLAMP(in_value, 0.0f, 65535.0f)); }
};

// Reads pixel in_index from an array of pixels that hold CHANNELS channels.
// Channels the format lacks read as 0 and a missing alpha reads as 1.
template <typename Codec, int CHANNELS>
_FORCE_INLINE_ Color read_pixel(const uint8_t *in_pixels, uint32_t in_index) {
	const typename Codec::Stored *stored = reinterpret_cast<const typename Codec::Stored *>(in_pixels) + size_t(in_index) * CHANNELS;
	Color colour(0, 0, 0, 1);
	for (int channel = 0; channel < CHANNELS; channel++) {
		colour[channel] = Codec::read(stored[channel]);
	}
	return colour;
}

template <typename Codec, int CHANNELS>
_FORCE_INLINE_ void write_pixel(uint8_t *out_pixels, uint32_t in_index, const Color &in_colour) {
	typename Codec::Stored *stored = reinterpret_cast<typename Codec::Stored *>(out_pixels) + size_t(in_index) * CHANNELS;
	for (int channel = 0; channel < CHANNELS; channel++) {
		stored[channel] = Codec::write(in_colour[channel]);
	}
}

template <typename T>
_FORCE_INLINE_ const T *as_array(const uint8_t *in_bytes) {
	return reinterpret_cast<const T *>(in_bytes);
}

template <typename T>
_FORCE_INLINE_ T *as_array(uint8_t *in_bytes) {
	return reinterpret_cast<T *>(in_bytes);
}

} // namespace

// The switch stays a switch, and not a table of function pointers, so that
// loops over many pixels can inline the case for their format.
Color Image::_get_color_at_ofs(const uint8_t *in_pixels, uint32_t in_index) const {
	switch (format) {
		case FORMAT_L8: {
			const float luminance = Unorm8::read(in_pixels[in_index]);
			return Color(luminance, luminance, luminance, 1);
		}
		case FORMAT_LA8: {
			const float luminance = Unorm8::read(in_pixels[in_index * 2]);
			return Color(luminance, luminance, luminance, Unorm8::read(in_pixels[in_index * 2 + 1]));
		}
		case FORMAT_R8:
			return read_pixel<Unorm8, 1>(in_pixels, in_index);
		case FORMAT_RG8:
			return read_pixel<Unorm8, 2>(in_pixels, in_index);
		case FORMAT_RGB8:
			return read_pixel<Unorm8, 3>(in_pixels, in_index);
		case FORMAT_RGBA8:
			return read_pixel<Unorm8, 4>(in_pixels, in_index);
		case FORMAT_RGBA4444:
			return unpack_rgba4444(as_array<uint16_t>(in_pixels)[in_index]);
		case FORMAT_RGB565:
			return unpack_rgb565(as_array<uint16_t>(in_pixels)[in_index]);
		case FORMAT_RF:
			return read_pixel<Float32, 1>(in_pixels, in_index);
		case FORMAT_RGF:
			return read_pixel<Float32, 2>(in_pixels, in_index);
		case FORMAT_RGBF:
			return read_pixel<Float32, 3>(in_pixels, in_index);
		case FORMAT_RGBAF:
			return read_pixel<Float32, 4>(in_pixels, in_index);
		case FORMAT_RH:
			return read_pixel<Half16, 1>(in_pixels, in_index);
		case FORMAT_RGH:
			return read_pixel<Half16, 2>(in_pixels, in_index);
		case FORMAT_RGBH:
			return read_pixel<Half16, 3>(in_pixels, in_index);
		case FORMAT_RGBAH:
			return read_pixel<Half16, 4>(in_pixels, in_index);
		case FORMAT_RGBE9995:
			return unpack_rgbe9995(as_array<uint32_t>(in_pixels)[in_index]);
		case FORMAT_R16:
			return read_pixel<Unorm16, 1>(in_pixels, in_index);
		case FORMAT_RG16:
			return read_pixel<Unorm16, 2>(in_pixels, in_index);
		case FORMAT_RGB16:
			return read_pixel<Unorm16, 3>(in_pixels, in_index);
		case FORMAT_RGBA16:
			return read_pixel<Unorm16, 4>(in_pixels, in_index);
		case FORMAT_R16I:
			return read_pixel<Integer16, 1>(in_pixels, in_index);
		case FORMAT_RG16I:
			return read_pixel<Integer16, 2>(in_pixels, in_index);
		case FORMAT_RGB16I:
			return read_pixel<Integer16, 3>(in_pixels, in_index);
		case FORMAT_RGBA16I:
			return read_pixel<Integer16, 4>(in_pixels, in_index);
		default:
			RETURN_VALUE_AFTER_ERROR_MSG(Color(), "Can't get_pixel() on compressed image, sorry.");
	}
}

void Image::_set_color_at_ofs(uint8_t *out_pixels, uint32_t in_index, const Color &in_colour) {
	switch (format) {
		case FORMAT_L8:
			out_pixels[in_index] = Unorm8::write(in_colour.get_v());
			break;
		case FORMAT_LA8:
			out_pixels[in_index * 2] = Unorm8::write(in_colour.get_v());
			out_pixels[in_index * 2 + 1] = Unorm8::write(in_colour.a);
			break;
		case FORMAT_R8:
			write_pixel<Unorm8, 1>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RG8:
			write_pixel<Unorm8, 2>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGB8:
			write_pixel<Unorm8, 3>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBA8:
			write_pixel<Unorm8, 4>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBA4444:
			as_array<uint16_t>(out_pixels)[in_index] = pack_rgba4444(in_colour);
			break;
		case FORMAT_RGB565:
			as_array<uint16_t>(out_pixels)[in_index] = pack_rgb565(in_colour);
			break;
		case FORMAT_RF:
			write_pixel<Float32, 1>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGF:
			write_pixel<Float32, 2>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBF:
			write_pixel<Float32, 3>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBAF:
			write_pixel<Float32, 4>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RH:
			write_pixel<Half16, 1>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGH:
			write_pixel<Half16, 2>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBH:
			write_pixel<Half16, 3>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBAH:
			write_pixel<Half16, 4>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBE9995:
			as_array<uint32_t>(out_pixels)[in_index] = pack_rgbe9995(in_colour);
			break;
		case FORMAT_R16:
			write_pixel<Unorm16, 1>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RG16:
			write_pixel<Unorm16, 2>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGB16:
			write_pixel<Unorm16, 3>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBA16:
			write_pixel<Unorm16, 4>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_R16I:
			write_pixel<Integer16, 1>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RG16I:
			write_pixel<Integer16, 2>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGB16I:
			write_pixel<Integer16, 3>(out_pixels, in_index, in_colour);
			break;
		case FORMAT_RGBA16I:
			write_pixel<Integer16, 4>(out_pixels, in_index, in_colour);
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Can't set_pixel() on compressed image, sorry.");
	}
}

Color Image::get_pixel(int in_x, int in_y) const {
	// Release builds skip the range check because this runs once per pixel
	// in loops over whole images.
#ifdef DEBUG_ENABLED
	RETURN_VALUE_IF_BAD_INDEX(in_x, width, Color());
	RETURN_VALUE_IF_BAD_INDEX(in_y, height, Color());
#endif
	return _get_color_at_ofs(data.ptr(), in_y * width + in_x);
}

Color Image::get_pixelv(const Point2i &in_point) const {
	return get_pixel(in_point.x, in_point.y);
}

void Image::set_pixel(int in_x, int in_y, const Color &in_colour) {
#ifdef DEBUG_ENABLED
	RETURN_IF_BAD_INDEX(in_x, width);
	RETURN_IF_BAD_INDEX(in_y, height);
#endif
	_set_color_at_ofs(data.ptrw(), in_y * width + in_x, in_colour);
}

void Image::set_pixelv(const Point2i &in_point, const Color &in_colour) {
	set_pixel(in_point.x, in_point.y, in_colour);
}

void Image::_copy_internals_from(const Image &in_image) {
	format = in_image.format;
	width = in_image.width;
	height = in_image.height;
	mipmaps = in_image.mipmaps;
	data = in_image.data;
}

namespace {

// Only these formats can hold a pixel with alpha below one. RGB565 is on the
// list although its alpha is always one, so its used rect is the whole image.
bool is_used_rect_format(Image::Format in_format) {
	switch (in_format) {
		case Image::FORMAT_LA8:
		case Image::FORMAT_RGBA8:
		case Image::FORMAT_RGBAF:
		case Image::FORMAT_RGBAH:
		case Image::FORMAT_RGBA4444:
		case Image::FORMAT_RGB565:
			return true;
		default:
			return false;
	}
}

} // namespace

Rect2i Image::get_used_rect() const {
	if (!is_used_rect_format(format)) {
		return Rect2i(0, 0, width, height);
	}
	if (data.is_empty()) {
		return Rect2i();
	}

	int min_x = width;
	int min_y = height;
	int max_x = -1;
	int max_y = -1;
	const uint8_t *bytes = data.ptr();
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (_get_color_at_ofs(bytes, y * width + x).a > 0) {
				min_x = MIN(min_x, x);
				min_y = MIN(min_y, y);
				max_x = MAX(max_x, x);
				max_y = MAX(max_y, y);
			}
		}
	}

	if (max_x == -1) {
		return Rect2i();
	}
	return Rect2i(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1);
}

Ref<Image> Image::get_region(const Rect2i &in_area) const {
	Ref<Image> region = heap_new(Image(in_area.size.x, in_area.size.y, mipmaps, format));
	region->blit_rect(share(this), in_area, Point2i(0, 0));
	return region;
}

namespace {

// A stretch of pixels along one axis.
struct Run {
	int start;
	int length;
};

// Trims a copy so that it stays inside both images along one axis. A part
// that hangs over the left edge of either image is cut off from both runs.
// The destination run ends up as long as the source run.
void clip_runs(Run &io_source, Run &io_destination, int in_source_extent, int in_destination_extent) {
	if (io_source.start < 0) {
		io_destination.start -= io_source.start;
		io_source.length += io_source.start;
		io_source.start = 0;
	}
	if (io_destination.start < 0) {
		io_source.start -= io_destination.start;
		io_source.length += io_destination.start;
		io_destination.start = 0;
	}
	io_source.length = MAX(0, MIN(io_source.length, MIN(in_source_extent - io_source.start, in_destination_extent - io_destination.start)));
	io_destination.length = io_source.length;
}

// The part of a copy that lands inside both images.
struct CopyArea {
	Rect2i source;
	Rect2i destination;

	bool has_area() const { return source.has_area() && destination.has_area(); }
};

CopyArea clip_copy(const Image &in_destination, const Image &in_source, const Rect2i &in_source_rect, const Point2i &in_destination_position) {
	Run source_x = { in_source_rect.position.x, in_source_rect.size.x };
	Run source_y = { in_source_rect.position.y, in_source_rect.size.y };
	Run destination_x = { in_destination_position.x, 0 };
	Run destination_y = { in_destination_position.y, 0 };
	clip_runs(source_x, destination_x, in_source.get_width(), in_destination.get_width());
	clip_runs(source_y, destination_y, in_source.get_height(), in_destination.get_height());

	CopyArea area;
	area.source = Rect2i(source_x.start, source_y.start, source_x.length, source_y.length);
	area.destination = Rect2i(destination_x.start, destination_y.start, destination_x.length, destination_y.length);
	return area;
}

// Both images need pixels, and pixels can only move between equal formats.
bool can_exchange_pixels(const Image &in_destination, const Image &in_source) {
	RETURN_VALUE_IF_MSG(in_destination.is_empty(), false, "The destination image has no pixels.");
	RETURN_VALUE_IF_MSG(in_source.is_empty(), false, "The source image has no pixels.");
	RETURN_VALUE_IF_MSG(in_destination.get_format() != in_source.get_format(), false, "The source and destination images have different formats.");
	return true;
}

// A mask must cover exactly the pixels of the source image.
bool is_mask_for(const Image &in_mask, const Image &in_source) {
	RETURN_VALUE_IF_MSG(in_mask.is_empty(), false, "The mask image has no pixels.");
	RETURN_VALUE_IF_MSG(in_source.get_width() != in_mask.get_width(), false, "Source image width is different from mask width.");
	RETURN_VALUE_IF_MSG(in_source.get_height() != in_mask.get_height(), false, "Source image height is different from mask height.");
	return true;
}

// Calls in_visit(source_position, destination_position) for each pixel pair of the copy.
template <typename Visit>
void for_each_pixel_pair(const CopyArea &in_area, Visit in_visit) {
	for (int row = 0; row < in_area.destination.size.y; row++) {
		for (int column = 0; column < in_area.destination.size.x; column++) {
			in_visit(in_area.source.position + Point2i(column, row), in_area.destination.position + Point2i(column, row));
		}
	}
}

// Draws the source pixel over the destination pixel unless the source is clear.
void blend_pixel(Image &io_destination, const Image &in_source, const Point2i &in_source_position, const Point2i &in_destination_position) {
	const Color source = in_source.get_pixel(in_source_position.x, in_source_position.y);
	if (source.a == 0) {
		return;
	}
	const Color destination = io_destination.get_pixel(in_destination_position.x, in_destination_position.y);
	io_destination.set_pixel(in_destination_position.x, in_destination_position.y, destination.blend(source));
}

} // namespace

void Image::blit_rect(const Ref<Image> &in_src, const Rect2i &in_src_rect, const Point2i &in_dest) {
	RETURN_IF_MSG(in_src.is_null(), "Cannot blit_rect an image: invalid source Image object.");
	if (!can_exchange_pixels(*this, *in_src.ptr())) {
		return;
	}
	RETURN_IF_MSG(is_compressed(), "Cannot blit_rect in compressed image formats.");

	const CopyArea area = clip_copy(*this, *in_src.ptr(), in_src_rect, in_dest);
	if (!area.has_area()) {
		return;
	}

	const int64_t pixel_bytes = get_format_pixel_size(format);
	const int64_t source_width = in_src->width;
	uint8_t *destination_bytes = data.ptrw();
	const uint8_t *source_bytes = in_src->data.ptr();
	const int64_t row_bytes = area.destination.size.x * pixel_bytes;

	// Rows that span both images from edge to edge are one block of memory.
	const bool rows_are_contiguous = area.destination.size.x == width && source_width == width;
	const int64_t copy_rows = rows_are_contiguous ? 1 : area.destination.size.y;
	const int64_t bytes_per_copy = rows_are_contiguous ? row_bytes * area.destination.size.y : row_bytes;

	for (int64_t row = 0; row < copy_rows; row++) {
		const int64_t source_offset = ((area.source.position.y + row) * source_width + area.source.position.x) * pixel_bytes;
		const int64_t destination_offset = ((area.destination.position.y + row) * width + area.destination.position.x) * pixel_bytes;
		memcpy(destination_bytes + destination_offset, source_bytes + source_offset, bytes_per_copy);
	}
}

void Image::blit_rect_mask(const Ref<Image> &in_src, const Ref<Image> &in_mask, const Rect2i &in_src_rect, const Point2i &in_dest) {
	RETURN_IF_MSG(in_src.is_null(), "Cannot blit_rect_mask an image: invalid source Image object.");
	RETURN_IF_MSG(in_mask.is_null(), "Cannot blit_rect_mask an image: invalid mask Image object.");
	if (!can_exchange_pixels(*this, *in_src.ptr()) || !is_mask_for(*in_mask.ptr(), *in_src.ptr())) {
		return;
	}

	const CopyArea area = clip_copy(*this, *in_src.ptr(), in_src_rect, in_dest);
	if (!area.has_area()) {
		return;
	}

	const int pixel_bytes = get_format_pixel_size(format);
	uint8_t *destination_bytes = data.ptrw();
	const uint8_t *source_bytes = in_src->data.ptr();
	const int source_width = in_src->width;

	for_each_pixel_pair(area, [&](const Point2i &in_from, const Point2i &in_to) {
		if (in_mask->get_pixel(in_from.x, in_from.y).a != 0) {
			memcpy(destination_bytes + (in_to.y * width + in_to.x) * pixel_bytes, source_bytes + (in_from.y * source_width + in_from.x) * pixel_bytes, pixel_bytes);
		}
	});
}

void Image::blend_rect(const Ref<Image> &in_src, const Rect2i &in_src_rect, const Point2i &in_dest) {
	RETURN_IF_MSG(in_src.is_null(), "Cannot blend_rect an image: invalid source Image object.");
	if (!can_exchange_pixels(*this, *in_src.ptr())) {
		return;
	}

	const CopyArea area = clip_copy(*this, *in_src.ptr(), in_src_rect, in_dest);
	for_each_pixel_pair(area, [&](const Point2i &in_from, const Point2i &in_to) {
		blend_pixel(*this, *in_src.ptr(), in_from, in_to);
	});
}

void Image::blend_rect_mask(const Ref<Image> &in_src, const Ref<Image> &in_mask, const Rect2i &in_src_rect, const Point2i &in_dest) {
	RETURN_IF_MSG(in_src.is_null(), "Cannot blend_rect_mask an image: invalid source Image object.");
	RETURN_IF_MSG(in_mask.is_null(), "Cannot blend_rect_mask an image: invalid mask Image object.");
	if (!can_exchange_pixels(*this, *in_src.ptr()) || !is_mask_for(*in_mask.ptr(), *in_src.ptr())) {
		return;
	}

	const CopyArea area = clip_copy(*this, *in_src.ptr(), in_src_rect, in_dest);
	for_each_pixel_pair(area, [&](const Point2i &in_from, const Point2i &in_to) {
		if (in_mask->get_pixel(in_from.x, in_from.y).a != 0) {
			blend_pixel(*this, *in_src.ptr(), in_from, in_to);
		}
	});
}

namespace {

// Expects the first pixel to be written already and copies it over the
// following in_count - 1 pixels. Each memcpy doubles the filled run, so the
// number of calls grows with the logarithm of the count.
void repeat_first_pixel(uint8_t *io_first, int in_pixel_bytes, int64_t in_count) {
	int64_t filled = 1;
	for (int64_t run = 1; filled + run <= in_count; run *= 2) {
		memcpy(io_first + filled * in_pixel_bytes, io_first, run * in_pixel_bytes);
		filled += run;
	}
	if (filled < in_count) {
		memcpy(io_first + filled * in_pixel_bytes, io_first, (in_count - filled) * in_pixel_bytes);
	}
}

} // namespace

void Image::fill(const Color &in_colour) {
	if (data.is_empty()) {
		return;
	}
	RETURN_IF_MSG(is_compressed(), "Cannot fill in compressed image formats.");

	const int pixel_bytes = get_format_pixel_size(format);
	uint8_t *bytes = data.ptrw();
	// The format-aware writer encodes the first pixel and memcpy spreads it
	// over every mipmap level too.
	_set_color_at_ofs(bytes, 0, in_colour);
	repeat_first_pixel(bytes, pixel_bytes, data.size() / pixel_bytes);
}

void Image::fill_rect(const Rect2i &in_rect, const Color &in_colour) {
	if (data.is_empty()) {
		return;
	}
	RETURN_IF_MSG(is_compressed(), "Cannot fill rect in compressed image formats.");

	const Rect2i area = Rect2i(0, 0, width, height).intersection(in_rect.abs());
	if (!area.has_area()) {
		return;
	}

	const int pixel_bytes = get_format_pixel_size(format);
	uint8_t *first_pixel = data.ptrw() + (int64_t(area.position.y) * width + area.position.x) * pixel_bytes;
	_set_color_at_ofs(first_pixel, 0, in_colour);

	if (area.size.x == width) {
		// The rows touch, so the whole area is one run.
		repeat_first_pixel(first_pixel, pixel_bytes, int64_t(width) * area.size.y);
		return;
	}
	repeat_first_pixel(first_pixel, pixel_bytes, area.size.x);
	for (int row = 1; row < area.size.y; row++) {
		memcpy(first_pixel + int64_t(row) * width * pixel_bytes, first_pixel, int64_t(area.size.x) * pixel_bytes);
	}
}

namespace {

Image::Format find_format_by_name(const String &in_name) {
	for (int i = 0; i < Image::FORMAT_MAX; i++) {
		if (in_name == Image::get_format_name(Image::Format(i))) {
			return Image::Format(i);
		}
	}
	return Image::FORMAT_MAX;
}

Color adjust_brightness_contrast_saturation(Color in_colour, float in_brightness, float in_contrast, float in_saturation) {
	Vector3 rgb(in_colour.r, in_colour.g, in_colour.b);
	rgb *= in_brightness;
	// Contrast pushes each channel away from mid gray, saturation away from
	// the average of the three channels.
	rgb = Vector3(0.5, 0.5, 0.5).lerp(rgb, in_contrast);
	const float average = (rgb.x + rgb.y + rgb.z) / 3.0;
	rgb = Vector3(average, average, average).lerp(rgb, in_saturation);
	in_colour.r = rgb.x;
	in_colour.g = rgb.y;
	in_colour.b = rgb.z;
	return in_colour;
}

} // namespace

void Image::_set_data(const Dictionary &in_data) {
	for (const char *key : { "width", "height", "format", "mipmaps", "data" }) {
		RETURN_IF_MSG(!in_data.has(key), vformat("Image data is missing the '%s' entry.", key));
	}

	const Format data_format = find_format_by_name(in_data["format"]);
	RETURN_IF_MSG(data_format == FORMAT_MAX, "Image data names a format that does not exist.");

	initialize_data(in_data["width"], in_data["height"], in_data["mipmaps"], data_format, in_data["data"]);
}

Dictionary Image::_get_data() const {
	Dictionary result;
	result["width"] = width;
	result["height"] = height;
	result["format"] = get_format_name(format);
	result["mipmaps"] = mipmaps;
	result["data"] = data;
	return result;
}

void Image::adjust_bcs(float in_brightness, float in_contrast, float in_saturation) {
	RETURN_IF_MSG(is_compressed(), "Cannot adjust_bcs in compressed image formats.");

	// The count includes any mipmap levels, which are adjusted along with the base level.
	uint8_t *bytes = data.ptrw();
	const uint32_t pixel_count = data.size() / get_format_pixel_size(format);
	for (uint32_t i = 0; i < pixel_count; i++) {
		_set_color_at_ofs(bytes, i, adjust_brightness_contrast_saturation(_get_color_at_ofs(bytes, i), in_brightness, in_contrast, in_saturation));
	}
}

void Image::register_members() {
	// Size, format and raw storage.
	ClassRegistry::bind_method(D_METHOD("get_width"), &Image::get_width);
	ClassRegistry::bind_method(D_METHOD("get_height"), &Image::get_height);
	ClassRegistry::bind_method(D_METHOD("get_size"), &Image::get_size);
	ClassRegistry::bind_method(D_METHOD("has_mipmaps"), &Image::has_mipmaps);
	ClassRegistry::bind_method(D_METHOD("get_format"), &Image::get_format);
	ClassRegistry::bind_method(D_METHOD("get_data"), &Image::get_data);
	ClassRegistry::bind_method(D_METHOD("get_data_size"), &Image::get_data_size);

	// Format conversion.
	ClassRegistry::bind_method(D_METHOD("convert", "format"), &Image::convert);

	// Mipmap chain layout.
	ClassRegistry::bind_method(D_METHOD("get_mipmap_count"), &Image::get_mipmap_count);
	ClassRegistry::bind_method(D_METHOD("get_mipmap_offset", "mipmap"), &Image::get_mipmap_offset);

	// Resizing.
	ClassRegistry::bind_method(D_METHOD("resize_to_po2", "square", "interpolation"), &Image::resize_to_po2, DEFVAL(false), DEFVAL(INTERPOLATE_BILINEAR));
	ClassRegistry::bind_method(D_METHOD("resize", "width", "height", "interpolation"), &Image::resize, DEFVAL(INTERPOLATE_BILINEAR));
	ClassRegistry::bind_method(D_METHOD("shrink_x2"), &Image::shrink_x2);

	// Cropping, flipping and mipmap generation.
	ClassRegistry::bind_method(D_METHOD("crop", "width", "height"), &Image::crop);
	ClassRegistry::bind_method(D_METHOD("flip_x"), &Image::flip_x);
	ClassRegistry::bind_method(D_METHOD("flip_y"), &Image::flip_y);
	ClassRegistry::bind_method(D_METHOD("generate_mipmaps", "renormalize", "preserve_alpha_test_coverage", "alpha_test_threshold"), &Image::generate_mipmaps, DEFVAL(false), DEFVAL(false), DEFVAL(0.5f));
	ClassRegistry::bind_method(D_METHOD("clear_mipmaps"), &Image::clear_mipmaps);

	// Creating and replacing the pixel data.
	ClassRegistry::bind_static_method("Image", D_METHOD("create_empty", "width", "height", "use_mipmaps", "format"), &Image::create_empty);
	ClassRegistry::bind_static_method("Image", D_METHOD("create_from_data", "width", "height", "use_mipmaps", "format", "data"), &Image::create_from_data);
	ClassRegistry::bind_method(D_METHOD("set_data", "width", "height", "use_mipmaps", "format", "data"), &Image::set_data);

	// Emptiness.
	ClassRegistry::bind_method(D_METHOD("is_empty"), &Image::is_empty);

	// Reading and writing files and buffers.
	ClassRegistry::bind_method(D_METHOD("load", "path"), &Image::load);
	ClassRegistry::bind_static_method("Image", D_METHOD("load_from_file", "path"), &Image::load_from_file);
	ClassRegistry::bind_method(D_METHOD("save_png", "path"), &Image::save_png);
	ClassRegistry::bind_method(D_METHOD("save_png_to_buffer"), &Image::save_png_to_buffer);
	ClassRegistry::bind_method(D_METHOD("save_jpg", "path", "quality"), &Image::save_jpg, DEFVAL(0.75));
	ClassRegistry::bind_method(D_METHOD("save_jpg_to_buffer", "quality"), &Image::save_jpg_to_buffer, DEFVAL(0.75));
	ClassRegistry::bind_method(D_METHOD("save_exr", "path", "grayscale", "color_image", "max_linear_value"), &Image::save_exr, DEFVAL(false), DEFVAL(false), DEFVAL(-1.0));
	ClassRegistry::bind_method(D_METHOD("save_exr_to_buffer", "grayscale", "color_image", "max_linear_value"), &Image::save_exr_to_buffer, DEFVAL(false), DEFVAL(false), DEFVAL(-1.0));
	ClassRegistry::bind_method(D_METHOD("save_dds", "path"), &Image::save_dds);
	ClassRegistry::bind_method(D_METHOD("save_dds_to_buffer"), &Image::save_dds_to_buffer);

	// WebP needs the lossy flag and a quality.
	ClassRegistry::bind_method(D_METHOD("save_webp", "path", "lossy", "quality"), &Image::save_webp, DEFVAL(false), DEFVAL(0.75f));
	ClassRegistry::bind_method(D_METHOD("save_webp_to_buffer", "lossy", "quality"), &Image::save_webp_to_buffer, DEFVAL(false), DEFVAL(0.75f));

	// Inspecting the content.
	ClassRegistry::bind_method(D_METHOD("detect_alpha"), &Image::detect_alpha);
	ClassRegistry::bind_method(D_METHOD("is_invisible"), &Image::is_invisible);

	// GPU texture compression.
	ClassRegistry::bind_method(D_METHOD("detect_used_channels", "source"), &Image::detect_used_channels, DEFVAL(COMPRESS_SOURCE_GENERIC));
	ClassRegistry::bind_method(D_METHOD("compress", "mode", "source", "profile"), &Image::compress, DEFVAL(COMPRESS_SOURCE_GENERIC), DEFVAL(COMPRESS_PROFILE_AUTOMATIC));
	ClassRegistry::bind_method(D_METHOD("compress_from_channels", "mode", "channels", "profile"), &Image::compress_from_channels, DEFVAL(COMPRESS_PROFILE_AUTOMATIC));
	ClassRegistry::bind_method(D_METHOD("decompress"), &Image::decompress);
	ClassRegistry::bind_method(D_METHOD("is_compressed"), &Image::is_compressed);

	// Rotation.
	ClassRegistry::bind_method(D_METHOD("rotate_90", "direction"), &Image::rotate_90);
	ClassRegistry::bind_method(D_METHOD("rotate_180"), &Image::rotate_180);

	// Whole image colour operations.
	ClassRegistry::bind_method(D_METHOD("fix_alpha_edges"), &Image::fix_alpha_edges);
	ClassRegistry::bind_method(D_METHOD("premultiply_alpha"), &Image::premultiply_alpha);
	ClassRegistry::bind_method(D_METHOD("srgb_to_linear"), &Image::srgb_to_linear);
	ClassRegistry::bind_method(D_METHOD("linear_to_srgb"), &Image::linear_to_srgb);
	ClassRegistry::bind_method(D_METHOD("normal_map_to_xy"), &Image::normal_map_to_xy);
	ClassRegistry::bind_method(D_METHOD("rgbe_to_srgb"), &Image::rgbe_to_srgb);
	ClassRegistry::bind_method(D_METHOD("bump_map_to_normal_map", "bump_scale"), &Image::bump_map_to_normal_map, DEFVAL(1.0));

	// Comparing two images.
	ClassRegistry::bind_method(D_METHOD("compute_image_metrics", "compared_image", "use_luma"), &Image::compute_image_metrics);

	// Copying, blending and filling regions.
	ClassRegistry::bind_method(D_METHOD("blit_rect", "src", "src_rect", "dst"), &Image::blit_rect);
	ClassRegistry::bind_method(D_METHOD("blit_rect_mask", "src", "mask", "src_rect", "dst"), &Image::blit_rect_mask);
	ClassRegistry::bind_method(D_METHOD("blend_rect", "src", "src_rect", "dst"), &Image::blend_rect);
	ClassRegistry::bind_method(D_METHOD("blend_rect_mask", "src", "mask", "src_rect", "dst"), &Image::blend_rect_mask);
	ClassRegistry::bind_method(D_METHOD("fill", "color"), &Image::fill);
	ClassRegistry::bind_method(D_METHOD("fill_rect", "rect", "color"), &Image::fill_rect);

	// Cutting out regions.
	ClassRegistry::bind_method(D_METHOD("get_used_rect"), &Image::get_used_rect);
	ClassRegistry::bind_method(D_METHOD("get_region", "region"), &Image::get_region);

	// Copying one image into another.
	ClassRegistry::bind_method(D_METHOD("copy_from", "src"), &Image::copy_internals_from);

	// Serialization of the pixel data.
	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &Image::_set_data);
	ClassRegistry::bind_method(D_METHOD("_get_data"), &Image::_get_data);

	// Single pixel access.
	ClassRegistry::bind_method(D_METHOD("get_pixelv", "point"), &Image::get_pixelv);
	ClassRegistry::bind_method(D_METHOD("get_pixel", "x", "y"), &Image::get_pixel);
	ClassRegistry::bind_method(D_METHOD("set_pixelv", "point", "color"), &Image::set_pixelv);
	ClassRegistry::bind_method(D_METHOD("set_pixel", "x", "y", "color"), &Image::set_pixel);

	// Brightness, contrast and saturation.
	ClassRegistry::bind_method(D_METHOD("adjust_bcs", "brightness", "contrast", "saturation"), &Image::adjust_bcs);

	// Loading from encoded buffers.
	ClassRegistry::bind_method(D_METHOD("load_png_from_buffer", "buffer"), &Image::load_png_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_jpg_from_buffer", "buffer"), &Image::load_jpg_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_webp_from_buffer", "buffer"), &Image::load_webp_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_tga_from_buffer", "buffer"), &Image::load_tga_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_bmp_from_buffer", "buffer"), &Image::load_bmp_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_ktx_from_buffer", "buffer"), &Image::load_ktx_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_dds_from_buffer", "buffer"), &Image::load_dds_from_buffer);
	ClassRegistry::bind_method(D_METHOD("load_exr_from_buffer", "buffer"), &Image::load_exr_from_buffer);

	// Vector images are rasterized at a scale.
	ClassRegistry::bind_method(D_METHOD("load_svg_from_buffer", "buffer", "scale"), &Image::load_svg_from_buffer, DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("load_svg_from_string", "svg_str", "scale"), &Image::load_svg_from_string, DEFVAL(1.0));

	// The data property is only used to store the image in resource files.
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "_set_data", "_get_data");

	// Constants and enums. The order is part of the scripting API.
	BIND_CONSTANT(MAX_WIDTH);
	BIND_CONSTANT(MAX_HEIGHT);

	BIND_ENUM_VALUE(FORMAT_L8);
	BIND_ENUM_VALUE(FORMAT_LA8);
	BIND_ENUM_VALUE(FORMAT_R8);
	BIND_ENUM_VALUE(FORMAT_RG8);
	BIND_ENUM_VALUE(FORMAT_RGB8);
	BIND_ENUM_VALUE(FORMAT_RGBA8);
	BIND_ENUM_VALUE(FORMAT_RGBA4444);
	BIND_ENUM_VALUE(FORMAT_RGB565);
	BIND_ENUM_VALUE(FORMAT_RF);
	BIND_ENUM_VALUE(FORMAT_RGF);
	BIND_ENUM_VALUE(FORMAT_RGBF);
	BIND_ENUM_VALUE(FORMAT_RGBAF);
	BIND_ENUM_VALUE(FORMAT_RH);
	BIND_ENUM_VALUE(FORMAT_RGH);
	BIND_ENUM_VALUE(FORMAT_RGBH);
	BIND_ENUM_VALUE(FORMAT_RGBAH);
	BIND_ENUM_VALUE(FORMAT_RGBE9995);
	BIND_ENUM_VALUE(FORMAT_DXT1);
	BIND_ENUM_VALUE(FORMAT_DXT3);
	BIND_ENUM_VALUE(FORMAT_DXT5);
	BIND_ENUM_VALUE(FORMAT_RGTC_R);
	BIND_ENUM_VALUE(FORMAT_RGTC_RG);
	BIND_ENUM_VALUE(FORMAT_BPTC_RGBA);
	BIND_ENUM_VALUE(FORMAT_BPTC_RGBF);
	BIND_ENUM_VALUE(FORMAT_BPTC_RGBFU);
	BIND_ENUM_VALUE(FORMAT_ETC);
	BIND_ENUM_VALUE(FORMAT_ETC2_R11);
	BIND_ENUM_VALUE(FORMAT_ETC2_R11S);
	BIND_ENUM_VALUE(FORMAT_ETC2_RG11);
	BIND_ENUM_VALUE(FORMAT_ETC2_RG11S);
	BIND_ENUM_VALUE(FORMAT_ETC2_RGB8);
	BIND_ENUM_VALUE(FORMAT_ETC2_RGBA8);
	BIND_ENUM_VALUE(FORMAT_ETC2_RGB8A1);
	BIND_ENUM_VALUE(FORMAT_ETC2_RA_AS_RG);
	BIND_ENUM_VALUE(FORMAT_DXT5_RA_AS_RG);
	BIND_ENUM_VALUE(FORMAT_ASTC_4x4);
	BIND_ENUM_VALUE(FORMAT_ASTC_4x4_HDR);
	BIND_ENUM_VALUE(FORMAT_ASTC_8x8);
	BIND_ENUM_VALUE(FORMAT_ASTC_8x8_HDR);
	BIND_ENUM_VALUE(FORMAT_R16);
	BIND_ENUM_VALUE(FORMAT_RG16);
	BIND_ENUM_VALUE(FORMAT_RGB16);
	BIND_ENUM_VALUE(FORMAT_RGBA16);
	BIND_ENUM_VALUE(FORMAT_R16I);
	BIND_ENUM_VALUE(FORMAT_RG16I);
	BIND_ENUM_VALUE(FORMAT_RGB16I);
	BIND_ENUM_VALUE(FORMAT_RGBA16I);
	BIND_ENUM_VALUE(FORMAT_ASTC_6x6);
	BIND_ENUM_VALUE(FORMAT_ASTC_6x6_HDR);
	BIND_ENUM_VALUE(FORMAT_MAX);

	BIND_ENUM_VALUE(INTERPOLATE_NEAREST);
	BIND_ENUM_VALUE(INTERPOLATE_BILINEAR);
	BIND_ENUM_VALUE(INTERPOLATE_CUBIC);
	BIND_ENUM_VALUE(INTERPOLATE_TRILINEAR);
	BIND_ENUM_VALUE(INTERPOLATE_LANCZOS);

	BIND_ENUM_VALUE(ALPHA_NONE);
	BIND_ENUM_VALUE(ALPHA_BIT);
	BIND_ENUM_VALUE(ALPHA_BLEND);

	BIND_ENUM_VALUE(COMPRESS_S3TC);
	BIND_ENUM_VALUE(COMPRESS_ETC);
	BIND_ENUM_VALUE(COMPRESS_ETC2);
	BIND_ENUM_VALUE(COMPRESS_BPTC);
	BIND_ENUM_VALUE(COMPRESS_ASTC);
	BIND_ENUM_VALUE(COMPRESS_MAX);

	BIND_ENUM_VALUE(USED_CHANNELS_L);
	BIND_ENUM_VALUE(USED_CHANNELS_LA);
	BIND_ENUM_VALUE(USED_CHANNELS_R);
	BIND_ENUM_VALUE(USED_CHANNELS_RG);
	BIND_ENUM_VALUE(USED_CHANNELS_RGB);
	BIND_ENUM_VALUE(USED_CHANNELS_RGBA);

	BIND_ENUM_VALUE(COMPRESS_SOURCE_GENERIC);
	BIND_ENUM_VALUE(COMPRESS_SOURCE_SRGB);
	BIND_ENUM_VALUE(COMPRESS_SOURCE_NORMAL);

	BIND_ENUM_VALUE(COMPRESS_PROFILE_AUTOMATIC);
	BIND_ENUM_VALUE(COMPRESS_PROFILE_MAX_QUALITY);
	BIND_ENUM_VALUE(COMPRESS_PROFILE_COMPRESSED);
	BIND_ENUM_VALUE(COMPRESS_PROFILE_MAX_COMPRESSION);
	BIND_ENUM_VALUE(COMPRESS_PROFILE_MAX);
}

namespace {

// Calls in_edit(pixel) with a pointer to the four bytes of each RGBA8 pixel.
template <typename Edit>
void edit_rgba8_pixels(Vector<uint8_t> &io_data, Edit in_edit) {
	uint8_t *bytes = io_data.ptrw();
	const int byte_count = io_data.size();
	for (int offset = 0; offset + 3 < byte_count; offset += 4) {
		in_edit(bytes + offset);
	}
}

} // namespace

void Image::normal_map_to_xy() {
	convert(FORMAT_RGBA8);
	// A two channel normal map keeps x in alpha and y in the colour. LA8
	// then stores y as luminance and x as alpha.
	edit_rgba8_pixels(data, [](uint8_t *io_pixel) {
		io_pixel[3] = io_pixel[0];
		io_pixel[0] = io_pixel[1];
		io_pixel[2] = io_pixel[1];
	});
	convert(FORMAT_LA8);
}

void Image::convert_rg_to_ra_rgba8() {
	RETURN_IF(format != FORMAT_RGBA8);
	RETURN_IF(data.is_empty());
	edit_rgba8_pixels(data, [](uint8_t *io_pixel) {
		io_pixel[3] = io_pixel[1];
		io_pixel[1] = 0;
		io_pixel[2] = 0;
	});
}

void Image::convert_ra_rgba8_to_rg() {
	RETURN_IF(format != FORMAT_RGBA8);
	RETURN_IF(data.is_empty());
	edit_rgba8_pixels(data, [](uint8_t *io_pixel) {
		io_pixel[1] = io_pixel[3];
		io_pixel[2] = 0;
		io_pixel[3] = 255;
	});
}

void Image::convert_rgba8_to_bgra8() {
	RETURN_IF(format != FORMAT_RGBA8);
	RETURN_IF(data.is_empty());
	edit_rgba8_pixels(data, [](uint8_t *io_pixel) {
		SWAP(io_pixel[0], io_pixel[2]);
	});
}

Ref<Image> Image::rgbe_to_srgb() {
	if (data.is_empty()) {
		return Ref<Image>();
	}
	RETURN_VALUE_IF(format != FORMAT_RGBE9995, Ref<Image>());

	Ref<Image> result = create_empty(width, height, false, FORMAT_RGB8);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			result->set_pixel(x, y, get_pixel(x, y).linear_to_srgb());
		}
	}
	if (has_mipmaps()) {
		result->generate_mipmaps();
	}
	return result;
}

Ref<Image> Image::get_image_from_mipmap(int in_mipmap) const {
	RETURN_VALUE_IF_BAD_INDEX(in_mipmap, get_mipmap_count() + 1, Ref<Image>());

	int64_t offset;
	int64_t size;
	int level_width;
	int level_height;
	get_mipmap_offset_size_and_dimensions(in_mipmap, offset, size, level_width, level_height);

	Vector<uint8_t> level_data;
	level_data.resize(size);
	memcpy(level_data.ptrw(), data.ptr() + offset, size);

	Ref<Image> level;
	level.instantiate();
	level->width = level_width;
	level->height = level_height;
	level->format = format;
	level->data = level_data;
	level->mipmaps = false;
	return level;
}

namespace {

// Reads the heights as the red channel of an RF image and writes a RGBA8
// normal map. The map wraps around at the edges so that it tiles.
void write_normals_from_heights(const float *in_heights, int in_width, int in_height, float in_scale, uint8_t *out_rgba) {
	for (int y = 0; y < in_height; y++) {
		const int next_row = (y + 1) % in_height;
		for (int x = 0; x < in_width; x++) {
			const int next_column = (x + 1) % in_width;
			const float here = in_heights[y * in_width + x];
			const float to_right = in_heights[y * in_width + next_column];
			const float below = in_heights[next_row * in_width + x];

			const Vector3 up(0, 1, (here - below) * in_scale);
			const Vector3 across(1, 0, (to_right - here) * in_scale);
			const Vector3 normal = across.cross(up).normalized();

			uint8_t *pixel = out_rgba + (y * in_width + x) * 4;
			pixel[0] = 127.5 + normal.x * 127.5;
			pixel[1] = 127.5 + normal.y * 127.5;
			pixel[2] = 127.5 + normal.z * 127.5;
			pixel[3] = 255;
		}
	}
}

} // namespace

void Image::bump_map_to_normal_map(float in_bump_scale) {
	RETURN_IF(is_compressed());
	clear_mipmaps();
	convert(FORMAT_RF);

	Vector<uint8_t> normals;
	normals.resize(int64_t(width) * height * 4);

	const uint8_t *heights = data.ptr();
	RETURN_IF_NULL(heights);
	write_normals_from_heights(reinterpret_cast<const float *>(heights), width, height, in_bump_scale, normals.ptrw());

	format = FORMAT_RGBA8;
	data = normals;
}

namespace {

// True when some value is negative and not just negative zero. The sign bit is
// the top bit of the word and the other bits hold the magnitude.
template <typename Word>
bool has_negative_value(const Word *in_words, uint64_t in_count) {
	constexpr Word SIGN_BIT = Word(1) << (sizeof(Word) * 8 - 1);
	for (uint64_t i = 0; i < in_count; i++) {
		if ((in_words[i] & SIGN_BIT) != 0 && (in_words[i] & ~SIGN_BIT) != 0) {
			return true;
		}
	}
	return false;
}

} // namespace

bool Image::detect_signed(bool in_include_mips) const {
	RETURN_VALUE_IF(is_compressed(), false);

	const bool is_half = format >= FORMAT_RH && format <= FORMAT_RGBAH;
	const bool is_float = format >= FORMAT_RF && format <= FORMAT_RGBAF;
	if (!is_half && !is_float) {
		return false;
	}

	const uint64_t word_bytes = is_half ? 2 : 4;
	const uint64_t byte_count = in_include_mips ? uint64_t(data.size()) : uint64_t(width) * height * get_format_pixel_size(format);
	const uint64_t word_count = byte_count / word_bytes;
	if (is_half) {
		return has_negative_value(reinterpret_cast<const uint16_t *>(data.ptr()), word_count);
	}
	return has_negative_value(reinterpret_cast<const uint32_t *>(data.ptr()), word_count);
}

namespace {

using ByteTable = std::array<uint8_t, 256>;

double srgb_to_linear_curve(double in_encoded) {
	return in_encoded < 0.04045 ? in_encoded / 12.92 : Math::pow((in_encoded + 0.055) / 1.055, 2.4);
}

double linear_to_srgb_curve(double in_linear) {
	return in_linear < 0.0031308 ? in_linear * 12.92 : 1.055 * Math::pow(in_linear, 1.0 / 2.4) - 0.055;
}

// The nudge keeps 255 from landing a rounding error short, as the curves
// come out at 254.99999999999997 for full intensity.
template <typename Curve>
ByteTable build_byte_table(Curve in_curve) {
	ByteTable table;
	for (int value = 0; value < 256; value++) {
		table[value] = uint8_t(in_curve(value / 255.0) * 255.0 + 1e-9);
	}
	return table;
}

uint16_t half_srgb_to_linear(uint16_t in_half) {
	float value = Math::half_to_float(in_half);
	if (value < 0.04045) {
		value /= 12.92f;
	} else {
		value = Math::pow((value + 0.055f) / 1.055f, 2.4f);
	}
	return Math::make_half_float(value);
}

uint16_t half_linear_to_srgb(uint16_t in_half) {
	float value = Math::half_to_float(in_half);
	if (value < 0.0031308f) {
		value *= 12.92f;
	} else {
		value = 1.055f * Math::pow(value, 1.0f / 2.4f) - 0.055f;
	}
	return Math::make_half_float(value);
}

// One direction of the sRGB curve, for 8-bit and for half-float channels.
struct SrgbToLinear {
	static constexpr const char *HALF_RGB_TASK = "SRGB2LIN3";
	static constexpr const char *HALF_RGBA_TASK = "SRGB2LIN4";

	static const ByteTable &bytes() {
		static const ByteTable table = build_byte_table(srgb_to_linear_curve);
		return table;
	}
	static uint16_t half(uint16_t in_half) { return half_srgb_to_linear(in_half); }
};

struct LinearToSrgb {
	static constexpr const char *HALF_RGB_TASK = "LIN2SRGB3";
	static constexpr const char *HALF_RGBA_TASK = "LIN2SRGB4";

	static const ByteTable &bytes() {
		static const ByteTable table = build_byte_table(linear_to_srgb_curve);
		return table;
	}
	static uint16_t half(uint16_t in_half) { return half_linear_to_srgb(in_half); }
};

// Looks up the three colour bytes of each pixel. A fourth byte is alpha and stays as it is.
void map_colour_bytes(Image &io_image, int in_stride, const ByteTable &in_table) {
	const int64_t pixel_count = io_image.get_data_size() / in_stride;
	uint8_t *bytes = io_image.ptrw();
	for (int64_t pixel = 0; pixel < pixel_count; pixel++) {
		uint8_t *rgb = bytes + pixel * in_stride;
		rgb[0] = in_table[rgb[0]];
		rgb[1] = in_table[rgb[1]];
		rgb[2] = in_table[rgb[2]];
	}
}

// The thread pool hands out one image row per task.
struct HalfRowJob {
	uint16_t *halves;
	int64_t pixel_count;
	int pixels_per_row;
	int stride;
};

template <typename Curve>
void convert_half_row(void *in_job, uint32_t in_row) {
	const HalfRowJob &job = *static_cast<const HalfRowJob *>(in_job);
	const int64_t first = int64_t(in_row) * job.pixels_per_row;
	const int64_t end = MIN(first + job.pixels_per_row, job.pixel_count);
	for (int64_t pixel = first; pixel < end; pixel++) {
		uint16_t *rgb = job.halves + pixel * job.stride;
		rgb[0] = Curve::half(rgb[0]);
		rgb[1] = Curve::half(rgb[1]);
		rgb[2] = Curve::half(rgb[2]);
	}
}

template <typename Curve>
void map_colour_halves(Image &io_image, int in_stride, const char *in_task_name) {
	// Taking the writable pointer here copies shared data once, before the tasks run.
	HalfRowJob job;
	job.halves = reinterpret_cast<uint16_t *>(io_image.ptrw());
	job.pixel_count = io_image.get_data_size() / (in_stride * 2);
	job.pixels_per_row = io_image.get_width();
	job.stride = in_stride;

	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const int rows = Math::division_round_up(int(job.pixel_count), job.pixels_per_row);
	const WorkerThreadPool::GroupID group = pool->add_native_group_task(&convert_half_row<Curve>, &job, rows, -1, true, String(in_task_name));
	pool->wait_for_group_task_completion(group);
}

template <typename Curve>
void apply_transfer_curve(Image &io_image) {
	if (io_image.is_empty()) {
		return;
	}
	switch (io_image.get_format()) {
		case Image::FORMAT_RGB8:
			map_colour_bytes(io_image, 3, Curve::bytes());
			break;
		case Image::FORMAT_RGBA8:
			map_colour_bytes(io_image, 4, Curve::bytes());
			break;
		case Image::FORMAT_RGBH:
			map_colour_halves<Curve>(io_image, 3, Curve::HALF_RGB_TASK);
			break;
		case Image::FORMAT_RGBAH:
			map_colour_halves<Curve>(io_image, 4, Curve::HALF_RGBA_TASK);
			break;
		default:
			RETURN_AFTER_ERROR_MSG("Only RGB8, RGBA8, RGBH and RGBAH images have a transfer curve to change.");
	}
}

} // namespace

void Image::srgb_to_linear() {
	apply_transfer_curve<SrgbToLinear>(*this);
}

void Image::linear_to_srgb() {
	apply_transfer_curve<LinearToSrgb>(*this);
}

void Image::premultiply_alpha() {
	// Only RGBA8 stores an alpha next to colour bytes that can be scaled.
	if (data.is_empty() || format != FORMAT_RGBA8) {
		return;
	}

	uint8_t *bytes = data.ptrw();
	const int64_t pixel_count = int64_t(width) * height;
	for (int64_t pixel = 0; pixel < pixel_count; pixel++) {
		uint8_t *rgba = bytes + pixel * 4;
		for (int channel = 0; channel < 3; channel++) {
			// Dividing by 256 with a bias of 255 maps 255 * 255 back to 255.
			rgba[channel] = (uint16_t(rgba[channel]) * uint16_t(rgba[3]) + 255U) >> 8;
		}
	}
}

namespace {

constexpr int EDGE_SEARCH_RADIUS = 4;
constexpr int EDGE_ALPHA_THRESHOLD = 20;

// Looks around a transparent pixel for the closest pixel that is visible
// enough to carry a colour. Among equally close pixels the first one in
// reading order wins.
bool find_nearest_visible_colour(const uint8_t *in_rgba, int in_width, int in_height, int in_x, int in_y, uint8_t out_rgb[3]) {
	const int first_x = MAX(0, in_x - EDGE_SEARCH_RADIUS);
	const int last_x = MIN(in_width - 1, in_x + EDGE_SEARCH_RADIUS);
	const int first_y = MAX(0, in_y - EDGE_SEARCH_RADIUS);
	const int last_y = MIN(in_height - 1, in_y + EDGE_SEARCH_RADIUS);

	int closest_distance = INT32_MAX;
	for (int y = first_y; y <= last_y; y++) {
		for (int x = first_x; x <= last_x; x++) {
			const int distance = (in_y - y) * (in_y - y) + (in_x - x) * (in_x - x);
			const uint8_t *candidate = in_rgba + (y * in_width + x) * 4;
			if (distance >= closest_distance || candidate[3] < EDGE_ALPHA_THRESHOLD) {
				continue;
			}
			closest_distance = distance;
			memcpy(out_rgb, candidate, 3);
		}
	}
	return closest_distance != INT32_MAX;
}

} // namespace

// Transparent pixels get the colour of their nearest visible neighbor, so
// that filtering the texture does not pull in the colour hidden under alpha 0.
void Image::fix_alpha_edges() {
	if (data.is_empty() || format != FORMAT_RGBA8) {
		return;
	}

	// The search reads the original pixels while the result is written to the shared copy.
	const Vector<uint8_t> original = data;
	const uint8_t *source = original.ptr();
	uint8_t *result = data.ptrw();

	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const int offset = (y * width + x) * 4;
			if (source[offset + 3] >= EDGE_ALPHA_THRESHOLD) {
				continue;
			}
			uint8_t colour[3] = { 0 };
			if (find_nearest_visible_colour(source, width, height, x, y, colour)) {
				memcpy(result + offset, colour, 3);
			}
		}
	}
}

namespace {

String module_disabled_message(const char *in_label, const char *in_module) {
	return vformat("The %s module isn't enabled. Recompile the Orblit editor or export template binary with the `module_%s_enabled=yes` SCons option.", in_label, in_module);
}

} // namespace

Error Image::load_png_from_buffer(const Vector<uint8_t> &in_array) {
	return _load_from_buffer(in_array, _png_mem_loader_func);
}

Error Image::load_jpg_from_buffer(const Vector<uint8_t> &in_array) {
	return _load_from_buffer(in_array, _jpg_mem_loader_func);
}

Error Image::load_webp_from_buffer(const Vector<uint8_t> &in_array) {
	return _load_from_buffer(in_array, _webp_mem_loader_func);
}

Error Image::load_exr_from_buffer(const Vector<uint8_t> &in_array) {
	RETURN_VALUE_IF_NULL_MSG(_exr_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("TinyEXR", "tinyexr"));
	return _load_from_buffer(in_array, _exr_mem_loader_func);
}

Error Image::load_tga_from_buffer(const Vector<uint8_t> &in_array) {
	RETURN_VALUE_IF_NULL_MSG(_tga_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("TGA", "tga"));
	return _load_from_buffer(in_array, _tga_mem_loader_func);
}

Error Image::load_bmp_from_buffer(const Vector<uint8_t> &in_array) {
	RETURN_VALUE_IF_NULL_MSG(_bmp_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("BMP", "bmp"));
	return _load_from_buffer(in_array, _bmp_mem_loader_func);
}

Error Image::load_dds_from_buffer(const Vector<uint8_t> &in_array) {
	RETURN_VALUE_IF_NULL_MSG(_dds_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("DDS", "dds"));
	return _load_from_buffer(in_array, _dds_mem_loader_func);
}

Error Image::load_ktx_from_buffer(const Vector<uint8_t> &in_array) {
	RETURN_VALUE_IF_NULL_MSG(_ktx_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("KTX", "ktx"));
	return _load_from_buffer(in_array, _ktx_mem_loader_func);
}

Error Image::load_svg_from_buffer(const Vector<uint8_t> &in_array, float in_scale) {
	RETURN_VALUE_IF_NULL_MSG(_svg_scalable_mem_loader_func, ERR_UNAVAILABLE, module_disabled_message("SVG", "svg"));
	RETURN_VALUE_IF(in_array.is_empty(), ERR_INVALID_PARAMETER);

	Ref<Image> decoded = _svg_scalable_mem_loader_func(in_array.ptr(), in_array.size(), in_scale);
	RETURN_VALUE_IF(decoded.is_null(), ERR_PARSE_ERROR);

	copy_internals_from(decoded);
	return OK;
}

Error Image::load_svg_from_string(const String &in_svg_str, float in_scale) {
	return load_svg_from_buffer(in_svg_str.to_utf8_buffer(), in_scale);
}

Error Image::_load_from_buffer(const Vector<uint8_t> &in_array, ImageMemLoadFunc in_loader) {
	RETURN_VALUE_IF(in_array.is_empty(), ERR_INVALID_PARAMETER);
	RETURN_VALUE_IF_NULL(in_loader, ERR_INVALID_PARAMETER);

	Ref<Image> decoded = in_loader(in_array.ptr(), in_array.size());
	RETURN_VALUE_IF(decoded.is_null(), ERR_PARSE_ERROR);

	copy_internals_from(decoded);
	return OK;
}

Image::Image(const uint8_t *in_memory, int in_length) {
	// The loaders are tried in turn until one of them produces pixels.
	for (const ImageMemLoadFunc loader : { _png_mem_loader_func, _jpg_mem_loader_func, _webp_mem_loader_func }) {
		if (loader && is_empty()) {
			copy_internals_from(loader(in_memory, in_length));
		}
	}
}

Ref<Resource> Image::_duplicate(const DuplicateParams &in_params) const {
	Ref<Image> copy;
	copy.instantiate();
	copy->_copy_internals_from(*this);
	return copy;
}

void Image::set_as_black() {
	memset(data.ptrw(), 0, data.size());
}

void Image::copy_internals_from(const Ref<Image> &in_image) {
	RETURN_IF_MSG(in_image.is_null(), "Cannot copy image internals: invalid Image object.");
	_copy_internals_from(*in_image.ptr());
}

namespace {

constexpr int HISTOGRAM_BINS = 256;

bool is_hdr_format(Image::Format in_format) {
	return in_format >= Image::FORMAT_RH && in_format <= Image::FORMAT_RGBE9995;
}

bool exceeds_one(const Color &in_colour) {
	return in_colour.r > 1.0f || in_colour.g > 1.0f || in_colour.b > 1.0f || in_colour.a > 1.0f;
}

// Weights from Rec. 709, scaled to 16 bits.
int rec709_luma(const Color &in_colour) {
	return (13938U * in_colour.get_r8() + 46869U * in_colour.get_g8() + 4729U * in_colour.get_b8() + 32768U) >> 16U;
}

// Returns a copy that can be read pixel by pixel, or a null reference if it cannot be decompressed.
Ref<Image> readable_copy(const Image &in_image) {
	Ref<Image> copy = in_image.duplicate(true);
	if (copy->is_compressed() && copy->decompress() != OK) {
		return Ref<Image>();
	}
	return copy;
}

// Luma comparisons only check red, which is enough for the grayscale images they are meant for.
bool add_luma_difference(const Color &in_a, const Color &in_b, double (&io_histogram)[HISTOGRAM_BINS]) {
	RETURN_VALUE_IF_MSG(in_a.r > 1.0f || in_b.r > 1.0f, false, "Can't compare HDR colors.");
	io_histogram[Math::abs(rec709_luma(in_a) - rec709_luma(in_b))]++;
	return true;
}

bool add_channel_differences(const Color &in_a, const Color &in_b, double (&io_histogram)[HISTOGRAM_BINS]) {
	RETURN_VALUE_IF_MSG(exceeds_one(in_a) || exceeds_one(in_b), false, "Can't compare HDR colors.");
	io_histogram[Math::abs(in_a.get_r8() - in_b.get_r8())]++;
	io_histogram[Math::abs(in_a.get_g8() - in_b.get_g8())]++;
	io_histogram[Math::abs(in_a.get_b8() - in_b.get_b8())]++;
	io_histogram[Math::abs(in_a.get_a8() - in_b.get_a8())]++;
	return true;
}

// Counts how often each 8-bit difference occurs over the area both images
// share. Stops with false when a pixel holds a value above one, because the
// 8-bit comparison would clip it.
template <typename AddPixel>
bool count_differences(const Image &in_a, const Image &in_b, AddPixel in_add_pixel) {
	const int width = MIN(in_a.get_width(), in_b.get_width());
	const int height = MIN(in_a.get_height(), in_b.get_height());
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (!in_add_pixel(in_a.get_pixel(x, y), in_b.get_pixel(x, y))) {
				return false;
			}
		}
	}
	return true;
}

Dictionary summarise_differences(const double (&in_histogram)[HISTOGRAM_BINS], uint32_t in_pixel_count) {
	double largest = 0;
	double sum = 0;
	double sum_of_squares = 0;
	for (uint32_t difference = 0; difference < HISTOGRAM_BINS; difference++) {
		if (!in_histogram[difference]) {
			continue;
		}
		largest = difference;
		const double weighted_count = difference * in_histogram[difference];
		sum += weighted_count;
		sum_of_squares += difference * weighted_count;
	}

	// Each pixel contributes four differences. Luma counts one but is averaged the same way.
	const double value_count = double(in_pixel_count) * 4;
	const double mean = CLAMP(sum / value_count, 0.0f, 255.0f);
	const double mean_squared = CLAMP(sum_of_squares / value_count, 0.0f, 255.0f * 255.0f);
	const double root_mean_squared = std::sqrt(mean_squared);
	// A perfect match would divide by zero, so it gets a large fixed signal to noise ratio.
	const double peak_snr = root_mean_squared ? CLAMP(std::log10(255.0f / root_mean_squared) * 20.0f, 0.0f, 500.0f) : 1e+10f;

	Dictionary result;
	result["max"] = largest;
	result["mean"] = mean;
	result["mean_squared"] = mean_squared;
	result["root_mean_squared"] = root_mean_squared;
	result["peak_snr"] = peak_snr;
	return result;
}

} // namespace

Dictionary Image::compute_image_metrics(const Ref<Image> in_compared_image, bool in_luma_metric) {
	// The method follows the metrics of bc7enc_rdo, which is released under:
	// https://github.com/richgel999/bc7enc_rdo/blob/master/LICENSE
	//
	// This is free and unencumbered software released into the public domain.
	// Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
	// software, either in source code form or as a compiled binary, for any purpose,
	// commercial or non - commercial, and by any means.
	// In jurisdictions that recognize copyright laws, the author or authors of this
	// software dedicate any and all copyright interest in the software to the public
	// domain. We make this dedication for the benefit of the public at large and to
	// the detriment of our heirs and successors. We intend this dedication to be an
	// overt act of relinquishment in perpetuity of all present and future rights to
	// this software under copyright law.
	// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
	// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
	// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
	// AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
	// ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
	// WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

	// Failure leaves infinite errors and no signal.
	Dictionary result;
	result["max"] = Math::INF;
	result["mean"] = Math::INF;
	result["mean_squared"] = Math::INF;
	result["root_mean_squared"] = Math::INF;
	result["peak_snr"] = 0.0f;

	RETURN_VALUE_IF(in_compared_image.is_null(), result);
	const Ref<Image> own_copy = readable_copy(*this);
	RETURN_VALUE_IF(own_copy.is_null(), result);
	const Ref<Image> other_copy = readable_copy(*in_compared_image.ptr());
	RETURN_VALUE_IF(other_copy.is_null(), result);

	RETURN_VALUE_IF_MSG(is_hdr_format(own_copy->get_format()), result, "Metrics on HDR images are not supported.");
	RETURN_VALUE_IF_MSG(is_hdr_format(other_copy->get_format()), result, "Metrics on HDR images are not supported.");

	// The histogram approach is originally due to Charles Bloom.
	double histogram[HISTOGRAM_BINS] = {};
	const bool counted = in_luma_metric
			? count_differences(*own_copy.ptr(), *other_copy.ptr(), [&](const Color &in_a, const Color &in_b) { return add_luma_difference(in_a, in_b, histogram); })
			: count_differences(*own_copy.ptr(), *other_copy.ptr(), [&](const Color &in_a, const Color &in_b) { return add_channel_differences(in_a, in_b, histogram); });
	if (!counted) {
		return Dictionary();
	}
	const uint32_t pixel_count = uint32_t(MIN(own_copy->get_width(), other_copy->get_width())) * uint32_t(MIN(own_copy->get_height(), other_copy->get_height()));
	// See http://richg42.blogspot.com/2016/09/how-to-compute-psnr-from-old-berkeley.html
	return summarise_differences(histogram, pixel_count);
}
