/**************************************************************************/
/*  image_compress_basisu.cpp                                             */

#include "image_compress_basisu.h"

#include "core/config/project_settings.h"
#include "core/io/image.h"
#include "core/io/marshalls.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "systems/rendering/rendering_system.h"

ORBLIT_GCC_WARNING_PUSH
ORBLIT_GCC_WARNING_IGNORE("-Wenum-conversion")
ORBLIT_GCC_WARNING_IGNORE("-Wshadow")
ORBLIT_GCC_WARNING_IGNORE("-Wunused-value")
// Basis Universal adds values of different enums, which C++20 deprecates.
ORBLIT_GCC_WARNING_IGNORE("-Wdeprecated-enum-enum-conversion")
ORBLIT_CLANG_WARNING_PUSH_AND_IGNORE("-Wdeprecated-enum-enum-conversion")
ORBLIT_CLANG_WARNING_IGNORE("-Wdeprecated-anon-enum-enum-conversion")
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(5054)

#include <transcoder/basisu_transcoder.h>
#ifdef TOOLS_ENABLED
#include <encoder/basisu_comp.h>
#endif

ORBLIT_MSVC_WARNING_POP
ORBLIT_CLANG_WARNING_POP
ORBLIT_GCC_WARNING_POP

namespace {

#ifdef TOOLS_ENABLED
// In the order of Image::UsedChannels.
constexpr BasisDecompressFormat LDR_KINDS[] = {
	BASIS_DECOMPRESS_RGB,
	BASIS_DECOMPRESS_RGBA,
	BASIS_DECOMPRESS_R,
	BASIS_DECOMPRESS_RG,
	BASIS_DECOMPRESS_RGB,
	BASIS_DECOMPRESS_RGBA,
};

BasisDecompressFormat kind_for(Image::UsedChannels in_channels, bool in_hdr) {
	if (in_hdr) {
		return BASIS_DECOMPRESS_HDR_RGB;
	}
	return uint32_t(in_channels) < std_size(LDR_KINDS) ? LDR_KINDS[in_channels] : BASIS_DECOMPRESS_MAX;
}

void configure(basisu::basis_compressor_params &r_params, const Image::BasisUniversalPackerParams &in_settings) {
	r_params.m_uastc = true;
	r_params.m_pack_uastc_ldr_4x4_flags &= ~basisu::cPackUASTCLevelMask;
	r_params.m_pack_uastc_ldr_4x4_flags |= in_settings.uastc_level;

	r_params.m_rdo_uastc_ldr_4x4 = in_settings.rdo_quality_loss >= 0.01;
	r_params.m_rdo_uastc_ldr_4x4_quality_scalar = in_settings.rdo_quality_loss;
	r_params.m_rdo_uastc_ldr_4x4_dict_size = GET_PROJECT_SETTING_CACHED(int, "rendering/textures/basis_universal/rdo_dict_size");

	const bool zstd = GET_PROJECT_SETTING_CACHED(bool, "rendering/textures/basis_universal/zstd_supercompression");
	r_params.m_create_ktx2_file = true;
	r_params.m_ktx2_uastc_supercompression = zstd ? basist::KTX2_SS_ZSTANDARD : basist::KTX2_SS_NONE;
	r_params.m_ktx2_zstd_supercompression_level = GET_PROJECT_SETTING_CACHED(int, "rendering/textures/basis_universal/zstd_supercompression_level");

	r_params.m_mip_fast = true;
	r_params.m_multithreading = true;
	r_params.m_check_for_alpha = false;

	if (!OS::get_singleton()->is_stdout_verbose()) {
		r_params.m_print_stats = false;
		r_params.m_compute_stats = false;
		r_params.m_status_output = false;
	}
}

template <typename BasisImage>
BasisImage copy_level(const Image &in_image, int in_level) {
	int64_t offset = 0;
	int64_t size = 0;
	int width = 0;
	int height = 0;
	in_image.get_mipmap_offset_size_and_dimensions(in_level, offset, size, width, height);
	BasisImage copy(width, height);
	memcpy(reinterpret_cast<uint8_t *>(copy.get_ptr()), in_image.ptr() + offset, size);
	return copy;
}

// The encoder takes level 0 and the smaller levels in separate lists.
template <typename BasisImage>
void add_levels(const Image &in_image, basisu::vector<BasisImage> &r_sources, basisu::vector<basisu::vector<BasisImage>> &r_mipmaps) {
	r_sources.push_back(copy_level<BasisImage>(in_image, 0));
	basisu::vector<BasisImage> smaller;
	for (int i = 1; i <= in_image.get_mipmap_count(); i++) {
		smaller.push_back(copy_level<BasisImage>(in_image, i));
	}
	r_mipmaps.push_back(smaller);
}
#endif // TOOLS_ENABLED

struct Target {
	const char *feature; // Null for the uncompressed fallback.
	basist::transcoder_texture_format transcode;
	Image::Format format;
};

using basist::transcoder_texture_format;

// Each list is best first and ends with the fallback.
constexpr Target R_TARGETS[] = {
	{ "etc2", transcoder_texture_format::cTFETC2_EAC_R11, Image::FORMAT_ETC2_R11 },
	{ "rgtc", transcoder_texture_format::cTFBC4_R, Image::FORMAT_RGTC_R },
	{ "s3tc", transcoder_texture_format::cTFBC1, Image::FORMAT_DXT1 },
	{ nullptr, transcoder_texture_format::cTFRGBA32, Image::FORMAT_RGBA8 },
};
constexpr Target RG_TARGETS[] = {
	{ "etc2", transcoder_texture_format::cTFETC2_EAC_RG11, Image::FORMAT_ETC2_RG11 },
	{ "rgtc", transcoder_texture_format::cTFBC5_RG, Image::FORMAT_RGTC_RG },
	{ "s3tc", transcoder_texture_format::cTFBC3, Image::FORMAT_DXT5_RA_AS_RG },
	{ nullptr, transcoder_texture_format::cTFRGBA32, Image::FORMAT_RGBA8 },
};
constexpr Target RGB_TARGETS[] = {
	{ "astc", transcoder_texture_format::cTFASTC_4x4_RGBA, Image::FORMAT_ASTC_4x4 },
	{ "bptc", transcoder_texture_format::cTFBC7_M6_OPAQUE_ONLY, Image::FORMAT_BPTC_RGBA },
	{ "etc2", transcoder_texture_format::cTFETC1, Image::FORMAT_ETC2_RGB8 },
	{ "s3tc", transcoder_texture_format::cTFBC1, Image::FORMAT_DXT1 },
	{ nullptr, transcoder_texture_format::cTFRGBA32, Image::FORMAT_RGBA8 },
};
constexpr Target RGBA_TARGETS[] = {
	{ "astc", transcoder_texture_format::cTFASTC_4x4_RGBA, Image::FORMAT_ASTC_4x4 },
	{ "bptc", transcoder_texture_format::cTFBC7_M5, Image::FORMAT_BPTC_RGBA },
	{ "etc2", transcoder_texture_format::cTFETC2, Image::FORMAT_ETC2_RGBA8 },
	{ "s3tc", transcoder_texture_format::cTFBC3, Image::FORMAT_DXT5 },
	{ nullptr, transcoder_texture_format::cTFRGBA32, Image::FORMAT_RGBA8 },
};
constexpr Target HDR_TARGETS[] = {
	{ "astc_hdr", transcoder_texture_format::cTFASTC_HDR_4x4_RGBA, Image::FORMAT_ASTC_4x4_HDR },
	{ "bptc", transcoder_texture_format::cTFBC6H, Image::FORMAT_BPTC_RGBFU },
	{ nullptr, transcoder_texture_format::cTFRGB_9E5, Image::FORMAT_RGBE9995 },
};

const Target *first_supported(const Target *in_targets) {
	while (in_targets->feature && !RS::get_singleton()->has_os_feature(in_targets->feature)) {
		in_targets++;
	}
	return in_targets;
}

const Target *choose_target(uint32_t in_kind) {
	switch (in_kind) {
		case BASIS_DECOMPRESS_R:
			return first_supported(R_TARGETS);
		case BASIS_DECOMPRESS_RG:
		case BASIS_DECOMPRESS_RG_AS_RA:
			return first_supported(RG_TARGETS);
		case BASIS_DECOMPRESS_RGB:
			return first_supported(RGB_TARGETS);
		case BASIS_DECOMPRESS_RGBA:
			return first_supported(RGBA_TARGETS);
		case BASIS_DECOMPRESS_HDR_RGB:
			return first_supported(HDR_TARGETS);
		default:
			return nullptr;
	}
}

struct Layout {
	uint32_t width;
	uint32_t height;
	uint32_t levels;
	Image::Format format;
};

// Compressed targets are sized in blocks, the others in pixels.
template <typename LevelInfo>
uint32_t output_units(const LevelInfo &in_info, Image::Format in_format) {
	return Image::is_format_compressed(in_format) ? in_info.m_total_blocks : in_info.m_orig_width * in_info.m_orig_height;
}

// A level that fails stays zeroed, as do the ones after it.
template <typename TranscodeLevel>
Ref<Image> collect_levels(const Layout &in_layout, TranscodeLevel in_transcode_level) {
	const bool mipmaps = in_layout.levels > 1;
	Vector<uint8_t> data;
	data.resize(Image::get_image_data_size(in_layout.width, in_layout.height, in_layout.format, mipmaps));
	uint8_t *to = data.ptrw();
	memset(to, 0, data.size());

	for (uint32_t i = 0; i < in_layout.levels; i++) {
		if (!in_transcode_level(i, to + Image::get_image_mipmap_offset(in_layout.width, in_layout.height, in_layout.format, i))) {
			print_line(vformat("BasisUniversal cannot unpack level %d.", i));
			break;
		}
	}
	return Image::create_from_data(in_layout.width, in_layout.height, mipmaps, in_layout.format, data);
}

Ref<Image> unpack_ktx2(const uint8_t *in_data, int in_size, const Target &in_target) {
	basist::ktx2_transcoder transcoder;
	RETURN_VALUE_IF(!transcoder.init(in_data, in_size), Ref<Image>());
	transcoder.start_transcoding();

	const Layout layout = { transcoder.get_width(), transcoder.get_height(), transcoder.get_levels(), in_target.format };
	return collect_levels(layout, [&](uint32_t in_level, uint8_t *r_blocks) {
		basist::ktx2_image_level_info info;
		transcoder.get_image_level_info(info, in_level, 0, 0);
		return transcoder.transcode_image_level(in_level, 0, 0, r_blocks, output_units(info, in_target.format), in_target.transcode);
	});
}

Ref<Image> unpack_basis(const uint8_t *in_data, int in_size, const Target &in_target) {
	basist::basisu_transcoder transcoder;
	RETURN_VALUE_IF(!transcoder.validate_header(in_data, in_size), Ref<Image>());
	transcoder.start_transcoding(in_data, in_size);

	basist::basisu_image_info image_info;
	transcoder.get_image_info(in_data, in_size, image_info, 0);

	const Layout layout = { image_info.m_width, image_info.m_height, image_info.m_total_levels, in_target.format };
	return collect_levels(layout, [&](uint32_t in_level, uint8_t *r_blocks) {
		basist::basisu_image_level_info info;
		transcoder.get_image_level_info(in_data, in_size, info, 0, in_level);
		return transcoder.transcode_image_level(in_data, in_size, 0, in_level, r_blocks, output_units(info, in_target.format), in_target.transcode);
	});
}

// Basis has no uncompressed one or two channel output, so RGBA8 is cut down.
void trim_to_channels(const Ref<Image> &in_image, uint32_t in_kind) {
	if (in_kind == BASIS_DECOMPRESS_R) {
		in_image->convert(Image::FORMAT_R8);
	} else if (in_kind == BASIS_DECOMPRESS_RG || in_kind == BASIS_DECOMPRESS_RG_AS_RA) {
		in_image->convert_ra_rgba8_to_rg();
		in_image->convert(Image::FORMAT_RG8);
	}
}

} // namespace

void basis_universal_init() {
	basist::basisu_transcoder_init();
}

#ifdef TOOLS_ENABLED
Vector<uint8_t> basis_universal_packer(const Ref<Image> &in_image_arg, Image::UsedChannels in_channels_arg, const Image::BasisUniversalPackerParams &in_basisu_params) {
	// A function static is initialized once, whichever thread gets here first.
	[[maybe_unused]] static const bool encoder_ready = basisu::basisu_encoder_init();
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();

	Ref<Image> image = in_image_arg->duplicate();
	const Image::Format format = image->get_format();
	const bool is_hdr = format > Image::FORMAT_RGB565 && format <= Image::FORMAT_RGBE9995;
	if (format <= Image::FORMAT_RGBE9995) {
		image->convert(is_hdr ? Image::FORMAT_RGBAF : Image::FORMAT_RGBA8);
	}

	const BasisDecompressFormat kind = kind_for(in_channels_arg, is_hdr);
	RETURN_VALUE_IF(kind == BASIS_DECOMPRESS_MAX, Vector<uint8_t>());

	basisu::basis_compressor_params params;
	configure(params, in_basisu_params);
	basisu::job_pool job_pool(OS::get_singleton()->get_processor_count());
	params.m_pJob_pool = &job_pool;
	if (is_hdr) {
		params.m_hdr = true;
		params.m_uastc_hdr_4x4_options.set_quality_level(in_basisu_params.uastc_level);
	}
	if (kind == BASIS_DECOMPRESS_RGBA || kind == BASIS_DECOMPRESS_RG) {
		params.m_force_alpha = true;
	}
	if (kind == BASIS_DECOMPRESS_RG) {
		image->convert_rg_to_ra_rgba8();
	}

	// The blocks are 4x4, so the top level has to be a multiple of that.
	const int width = (image->get_width() + 3) & ~3;
	const int height = (image->get_height() + 3) & ~3;
	if (image->get_width() != width || image->get_height() != height) {
		image->resize(width, height, Image::INTERPOLATE_NEAREST);
	}
	if (is_hdr) {
		add_levels(**image, params.m_source_images_hdr, params.m_source_mipmap_images_hdr);
	} else {
		add_levels(**image, params.m_source_images, params.m_source_mipmap_images);
	}

	basisu::basis_compressor compressor;
	compressor.init(params);
	RETURN_VALUE_IF(compressor.process() != basisu::basis_compressor::cECSuccess, Vector<uint8_t>());
	const basisu::uint8_vec &encoded = compressor.get_output_ktx2_file();

	Vector<uint8_t> packed;
	packed.resize(encoded.size() + 4);
	uint8_t *to = packed.ptrw();
	encode_uint32(kind | BASIS_DECOMPRESS_FLAG_KTX2, to);
	memcpy(to + 4, encoded.get_ptr(), encoded.size());

	print_verbose(vformat("BasisU: Encoding a %dx%d image with %d mipmaps took %d ms.", in_image_arg->get_width(), in_image_arg->get_height(), in_image_arg->get_mipmap_count(), OS::get_singleton()->get_ticks_msec() - start_time));

	return packed;
}
#endif // TOOLS_ENABLED

Ref<Image> basis_universal_unpacker_ptr(const uint8_t *in_data_arg, int in_size_arg) {
	const uint64_t start_time = OS::get_singleton()->get_ticks_msec();
	RETURN_VALUE_IF_MSG(in_data_arg == nullptr || in_size_arg < 4, Ref<Image>(), "Cannot unpack invalid BasisUniversal data.");

	const uint32_t header = decode_uint32(in_data_arg);
	const uint32_t kind = header & ~BASIS_DECOMPRESS_FLAG_KTX2;
	const Target *target = choose_target(kind);
	if (target == nullptr) {
		RETURN_VALUE_AFTER_ERROR(Ref<Image>());
	}

	const uint8_t *payload = in_data_arg + 4;
	const int size = in_size_arg - 4;
	const Ref<Image> image = (header & BASIS_DECOMPRESS_FLAG_KTX2) ? unpack_ktx2(payload, size, *target) : unpack_basis(payload, size, *target);
	if (image.is_null()) {
		return image;
	}
	// Only the fallback is RGBA8.
	if (target->format == Image::FORMAT_RGBA8) {
		trim_to_channels(image, kind);
	}

	print_verbose(vformat("BasisU: Transcoding a %dx%d image with %d mipmaps into %s took %d ms.",
			image->get_width(), image->get_height(), image->get_mipmap_count(), Image::get_format_name(target->format), OS::get_singleton()->get_ticks_msec() - start_time));

	return image;
}

Ref<Image> basis_universal_unpacker(const Vector<uint8_t> &in_buffer_arg) {
	return basis_universal_unpacker_ptr(in_buffer_arg.ptr(), in_buffer_arg.size());
}
