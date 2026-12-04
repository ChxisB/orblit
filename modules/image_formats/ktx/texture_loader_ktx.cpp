/**************************************************************************/
/*  texture_loader_ktx.cpp                                                */

#include "texture_loader_ktx.h"

#include "core/io/file_access.h"
#include "core/io/file_access_memory.h"
#include "core/object/class_registry.h"
#include "scene/resources/image_texture.h"
#include "systems/rendering/rendering_system.h"

#include <ktx.h>
#include <vk_format.h>

namespace {

struct FormatRow {
	uint32_t source;
	Image::Format format;
	bool srgb = false;
};

// KTX 1 names formats by their OpenGL value. Signed EAC and punchthrough
// alpha are left out because nothing here decompresses them.
const FormatRow GL_FORMATS[] = {
	{ GL_LUMINANCE, Image::FORMAT_L8 },
	{ GL_LUMINANCE_ALPHA, Image::FORMAT_LA8 },
	{ GL_SRGB8, Image::FORMAT_RGB8, true },
	{ GL_SRGB8_ALPHA8, Image::FORMAT_RGBA8, true },
	{ GL_R8, Image::FORMAT_R8 },
	{ GL_R8UI, Image::FORMAT_R8 },
	{ GL_RG8, Image::FORMAT_RG8 },
	{ GL_RGB8, Image::FORMAT_RGB8 },
	{ GL_RGBA8, Image::FORMAT_RGBA8 },
	{ GL_RGBA4, Image::FORMAT_RGBA4444 },
	{ GL_RGB565, Image::FORMAT_RGB565 },
	{ GL_R32F, Image::FORMAT_RF },
	{ GL_RG32F, Image::FORMAT_RGF },
	{ GL_RGB32F, Image::FORMAT_RGBF },
	{ GL_RGBA32F, Image::FORMAT_RGBAF },
	{ GL_R16F, Image::FORMAT_RH },
	{ GL_RG16F, Image::FORMAT_RGH },
	{ GL_RGB16F, Image::FORMAT_RGBH },
	{ GL_RGBA16F, Image::FORMAT_RGBAH },
	{ GL_RGB9_E5, Image::FORMAT_RGBE9995 },
	{ GL_R16, Image::FORMAT_R16 },
	{ GL_RG16, Image::FORMAT_RG16 },
	{ GL_RGB16, Image::FORMAT_RGB16 },
	{ GL_RGBA16, Image::FORMAT_RGBA16 },
	{ GL_R16UI, Image::FORMAT_R16I },
	{ GL_RG16UI, Image::FORMAT_RG16I },
	{ GL_RGB16UI, Image::FORMAT_RGB16I },
	{ GL_RGBA16UI, Image::FORMAT_RGBA16I },
	{ GL_COMPRESSED_RGB_S3TC_DXT1_EXT, Image::FORMAT_DXT1 },
	{ GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, Image::FORMAT_DXT1 },
	{ GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, Image::FORMAT_DXT3 },
	{ GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, Image::FORMAT_DXT5 },
	{ GL_COMPRESSED_RED_RGTC1, Image::FORMAT_RGTC_R },
	{ GL_COMPRESSED_RG_RGTC2, Image::FORMAT_RGTC_RG },
	{ GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT, Image::FORMAT_BPTC_RGBFU },
	{ GL_COMPRESSED_RGBA_BPTC_UNORM, Image::FORMAT_BPTC_RGBA },
	{ GL_ETC1_RGB8_OES, Image::FORMAT_ETC },
	{ GL_COMPRESSED_R11_EAC, Image::FORMAT_ETC2_R11 },
	{ GL_COMPRESSED_RG11_EAC, Image::FORMAT_ETC2_RG11 },
	{ GL_COMPRESSED_RGB8_ETC2, Image::FORMAT_ETC2_RGB8 },
	{ GL_COMPRESSED_RGBA8_ETC2_EAC, Image::FORMAT_ETC2_RGBA8 },
	{ GL_COMPRESSED_SRGB8_ALPHA8_ASTC_4x4_KHR, Image::FORMAT_ASTC_4x4 },
	{ GL_COMPRESSED_RGBA_ASTC_4x4_KHR, Image::FORMAT_ASTC_4x4_HDR },
	{ GL_COMPRESSED_SRGB8_ALPHA8_ASTC_6x6_KHR, Image::FORMAT_ASTC_6x6 },
	{ GL_COMPRESSED_RGBA_ASTC_6x6_KHR, Image::FORMAT_ASTC_6x6_HDR },
	{ GL_COMPRESSED_SRGB8_ALPHA8_ASTC_8x8_KHR, Image::FORMAT_ASTC_8x8 },
	{ GL_COMPRESSED_RGBA_ASTC_8x8_KHR, Image::FORMAT_ASTC_8x8_HDR },
};

// KTX 2 names formats by their Vulkan value, with the same ones left out.
const FormatRow VK_FORMATS[] = {
	{ VK_FORMAT_R8_UNORM, Image::FORMAT_L8 },
	{ VK_FORMAT_R8G8_UNORM, Image::FORMAT_LA8 },
	{ VK_FORMAT_R8G8B8_SRGB, Image::FORMAT_RGB8, true },
	{ VK_FORMAT_R8G8B8A8_SRGB, Image::FORMAT_RGBA8, true },
	{ VK_FORMAT_R8_UINT, Image::FORMAT_R8 },
	{ VK_FORMAT_R8G8_UINT, Image::FORMAT_RG8 },
	{ VK_FORMAT_R8G8B8_UINT, Image::FORMAT_RGB8 },
	{ VK_FORMAT_R8G8B8A8_UINT, Image::FORMAT_RGBA8 },
	{ VK_FORMAT_R4G4B4A4_UNORM_PACK16, Image::FORMAT_RGBA4444 },
	{ VK_FORMAT_R5G6B5_UNORM_PACK16, Image::FORMAT_RGB565 },
	{ VK_FORMAT_R32_SFLOAT, Image::FORMAT_RF },
	{ VK_FORMAT_R32G32_SFLOAT, Image::FORMAT_RGF },
	{ VK_FORMAT_R32G32B32_SFLOAT, Image::FORMAT_RGBF },
	{ VK_FORMAT_R32G32B32A32_SFLOAT, Image::FORMAT_RGBAF },
	{ VK_FORMAT_R16_SFLOAT, Image::FORMAT_RH },
	{ VK_FORMAT_R16G16_SFLOAT, Image::FORMAT_RGH },
	{ VK_FORMAT_R16G16B16_SFLOAT, Image::FORMAT_RGBH },
	{ VK_FORMAT_R16G16B16A16_SFLOAT, Image::FORMAT_RGBAH },
	{ VK_FORMAT_E5B9G9R9_UFLOAT_PACK32, Image::FORMAT_RGBE9995 },
	{ VK_FORMAT_R16_UNORM, Image::FORMAT_R16 },
	{ VK_FORMAT_R16G16_UNORM, Image::FORMAT_RG16 },
	{ VK_FORMAT_R16G16B16_UNORM, Image::FORMAT_RGB16 },
	{ VK_FORMAT_R16G16B16A16_UNORM, Image::FORMAT_RGBA16 },
	{ VK_FORMAT_R16_UINT, Image::FORMAT_R16I },
	{ VK_FORMAT_R16G16_UINT, Image::FORMAT_RG16I },
	{ VK_FORMAT_R16G16B16_UINT, Image::FORMAT_RGB16I },
	{ VK_FORMAT_R16G16B16A16_UINT, Image::FORMAT_RGBA16I },
	{ VK_FORMAT_BC1_RGB_UNORM_BLOCK, Image::FORMAT_DXT1 },
	{ VK_FORMAT_BC1_RGBA_UNORM_BLOCK, Image::FORMAT_DXT1 },
	{ VK_FORMAT_BC2_UNORM_BLOCK, Image::FORMAT_DXT3 },
	{ VK_FORMAT_BC3_UNORM_BLOCK, Image::FORMAT_DXT5 },
	{ VK_FORMAT_BC4_UNORM_BLOCK, Image::FORMAT_RGTC_R },
	{ VK_FORMAT_BC5_UNORM_BLOCK, Image::FORMAT_RGTC_RG },
	{ VK_FORMAT_BC6H_UFLOAT_BLOCK, Image::FORMAT_BPTC_RGBFU },
	{ VK_FORMAT_BC6H_SFLOAT_BLOCK, Image::FORMAT_BPTC_RGBF },
	{ VK_FORMAT_BC7_UNORM_BLOCK, Image::FORMAT_BPTC_RGBA },
	{ VK_FORMAT_EAC_R11_UNORM_BLOCK, Image::FORMAT_ETC2_R11 },
	{ VK_FORMAT_EAC_R11G11_UNORM_BLOCK, Image::FORMAT_ETC2_RG11 },
	{ VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, Image::FORMAT_ETC2_RGB8 },
	{ VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK, Image::FORMAT_ETC2_RGBA8 },
	{ VK_FORMAT_ASTC_4x4_SRGB_BLOCK, Image::FORMAT_ASTC_4x4 },
	{ VK_FORMAT_ASTC_4x4_UNORM_BLOCK, Image::FORMAT_ASTC_4x4_HDR },
	{ VK_FORMAT_ASTC_6x6_SRGB_BLOCK, Image::FORMAT_ASTC_6x6 },
	{ VK_FORMAT_ASTC_6x6_UNORM_BLOCK, Image::FORMAT_ASTC_6x6_HDR },
	{ VK_FORMAT_ASTC_8x8_SRGB_BLOCK, Image::FORMAT_ASTC_8x8 },
	{ VK_FORMAT_ASTC_8x8_UNORM_BLOCK, Image::FORMAT_ASTC_8x8_HDR },
};

struct TranscodeChoice {
	const char *feature;
	ktx_transcode_fmt_e format;
};

// What to transcode one to four components to, best first. A device with
// none of them gets plain RGBA8.
const TranscodeChoice TRANSCODE_CHOICES[4][4] = {
	{ { "rgtc", KTX_TTF_BC4_R } },
	{ { "rgtc", KTX_TTF_BC5_RG } },
	{ { "bptc", KTX_TTF_BC7_RGBA }, { "s3tc", KTX_TTF_BC1_RGB }, { "etc2", KTX_TTF_ETC1_RGB } },
	{ { "astc", KTX_TTF_ASTC_4x4_RGBA }, { "bptc", KTX_TTF_BC7_RGBA }, { "s3tc", KTX_TTF_BC3_RGBA }, { "etc2", KTX_TTF_ETC2_RGBA } },
};

struct KtxHandle {
	ktxTexture *texture = nullptr;

	~KtxHandle() {
		if (texture) {
			ktxTexture_Destroy(texture);
		}
	}
};

Ref<FileAccess> &file_of(ktxStream *in_stream) {
	return *reinterpret_cast<Ref<FileAccess> *>(in_stream->data.custom_ptr.address);
}

KTX_error_code stream_read(ktxStream *in_stream, void *r_data, const ktx_size_t in_count) {
	// libktx only stops at the end of the file if the read reports it.
	const uint64_t count = file_of(in_stream)->get_buffer(reinterpret_cast<uint8_t *>(r_data), in_count);
	return count == in_count ? KTX_SUCCESS : KTX_FILE_UNEXPECTED_EOF;
}

KTX_error_code stream_skip(ktxStream *in_stream, const ktx_size_t in_count) {
	Ref<FileAccess> &file = file_of(in_stream);
	file->seek(file->get_position() + in_count);
	return KTX_SUCCESS;
}

KTX_error_code stream_write(ktxStream *in_stream, const void *in_data, const ktx_size_t in_size, const ktx_size_t in_count) {
	file_of(in_stream)->store_buffer(reinterpret_cast<const uint8_t *>(in_data), in_size * in_count);
	return KTX_SUCCESS;
}

KTX_error_code stream_get_position(ktxStream *in_stream, ktx_off_t *const r_offset) {
	*r_offset = file_of(in_stream)->get_position();
	return KTX_SUCCESS;
}

KTX_error_code stream_set_position(ktxStream *in_stream, const ktx_off_t in_offset) {
	file_of(in_stream)->seek(in_offset);
	return KTX_SUCCESS;
}

KTX_error_code stream_get_size(ktxStream *in_stream, ktx_size_t *const r_size) {
	*r_size = file_of(in_stream)->get_length();
	return KTX_SUCCESS;
}

void stream_destruct(ktxStream *) {}

// The stream borrows the file, which must outlive it.
ktxStream stream_over(Ref<FileAccess> *in_file) {
	ktxStream stream;
	stream.read = stream_read;
	stream.skip = stream_skip;
	stream.write = stream_write;
	stream.getpos = stream_get_position;
	stream.setpos = stream_set_position;
	stream.getsize = stream_get_size;
	stream.destruct = stream_destruct;
	stream.type = eStreamTypeCustom;
	stream.data.custom_ptr.address = in_file;
	stream.data.custom_ptr.allocatorAddress = nullptr;
	stream.data.custom_ptr.size = 0;
	stream.readpos = 0;
	stream.closeOnDestruct = false;
	return stream;
}

// Why the texture is not a single flat image, or null if it is one.
const char *find_shape_problem(const ktxTexture *in_texture) {
	if (in_texture->numDimensions != 2) {
		return "Unsupported non-2D KTX texture file.";
	}
	if (in_texture->isCubemap || in_texture->numFaces != 1) {
		return "Unsupported cube map KTX texture file.";
	}
	return in_texture->isArray ? "Unsupported array KTX texture file." : nullptr;
}

ktx_transcode_fmt_e transcode_target(ktxTexture2 *in_texture, uint32_t in_components) {
	// Loaded sRGB data is converted to linear, which needs it uncompressed.
	if (ktxTexture2_GetOETF_e(in_texture) == KHR_DF_TRANSFER_SRGB) {
		return KTX_TTF_RGBA32;
	}
	for (const TranscodeChoice &choice : TRANSCODE_CHOICES[in_components - 1]) {
		if (choice.feature && RS::get_singleton()->has_os_feature(choice.feature)) {
			return choice.format;
		}
	}
	return KTX_TTF_RGBA32;
}

// Basis compressed files carry no format until they are transcoded. Returns
// what went wrong, or null.
const char *transcode_basis(ktxTexture *in_texture) {
	if (in_texture->classId != ktxTexture2_c) {
		return nullptr;
	}
	ktxTexture2 *texture = reinterpret_cast<ktxTexture2 *>(in_texture);
	if (texture->vkFormat != VK_FORMAT_UNDEFINED) {
		return nullptr;
	}
	if (!ktxTexture2_NeedsTranscoding(texture)) {
		return "Invalid VK_FORMAT_UNDEFINED of KTX2 texture file.";
	}
	const uint32_t components = ktxTexture2_GetNumComponents(texture);
	if (components < 1 || components > 4) {
		return "Invalid components of KTX2 texture file.";
	}
	const ktx_transcode_fmt_e target = transcode_target(texture, components);
	return ktxTexture2_TranscodeBasis(texture, target, 0) == KTX_SUCCESS ? nullptr : "Failed to transcode KTX2 texture file.";
}

template <size_t Count>
const FormatRow *find_row(const FormatRow (&in_rows)[Count], uint32_t in_source) {
	for (const FormatRow &row : in_rows) {
		if (row.source == in_source) {
			return &row;
		}
	}
	return nullptr;
}

// How many levels can be copied as they are. KTX pads rows to four bytes and
// Image cannot take padding, so a padded first level gives 0 and a padded
// smaller level drops all but the first.
uint32_t count_usable_levels(ktxTexture *in_texture, Image::Format in_format) {
	const int pixel_size = Image::get_format_pixel_size(in_format);
	const int block = Image::get_format_block_size(in_format);
	int min_width, min_height;
	Image::get_format_min_pixel_size(in_format, min_width, min_height);

	int width = in_texture->baseWidth;
	int height = in_texture->baseHeight;
	for (uint32_t i = 0; i < in_texture->numLevels; i++) {
		size_t size = size_t(Math::division_round_up(width, block) * block) * size_t(Math::division_round_up(height, block) * block) * pixel_size;
		size = Image::get_format_pixels_shifted(in_format, size);
		if (ktxTexture_GetImageSize(in_texture, i) != static_cast<ktx_size_t>(size)) {
			return i == 0 ? 0 : 1;
		}
		width = MAX(min_width, width >> 1);
		height = MAX(min_height, height >> 1);
	}
	return in_texture->numLevels;
}

// Appends the levels in order. Returns false if one of them cannot be found
// or the file holds less of it than the image size needs.
bool copy_levels(ktxTexture *in_texture, uint32_t in_count, Vector<uint8_t> &r_data) {
	for (uint32_t i = 0; i < in_count; i++) {
		ktx_size_t offset;
		if (ktxTexture_GetImageOffset(in_texture, i, 0, 0, &offset) != KTX_SUCCESS) {
			return false;
		}
		const ktx_size_t size = ktxTexture_GetImageSize(in_texture, i);
		// libktx sizes its buffer from the file, not from the dimensions.
		if (offset + size > in_texture->dataSize) {
			return false;
		}
		const int end = r_data.size();
		r_data.resize(end + size);
		memcpy(r_data.ptrw() + end, ktxTexture_GetData(in_texture) + offset, size);
	}
	return true;
}

// Only writes out_error on success, so callers set the failure they want first.
Ref<Image> load_from_file_access(Ref<FileAccess> in_file, Error *out_error_arg) {
	ktxStream stream = stream_over(&in_file);
	KtxHandle handle;
	const KTX_error_code result = ktxTexture_CreateFromStream(&stream, KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &handle.texture);
	RETURN_VALUE_IF_MSG(result != KTX_SUCCESS, Ref<Image>(), "Invalid or unsupported KTX texture file.");
	ktxTexture *texture = handle.texture;

	const char *problem = find_shape_problem(texture);
	RETURN_VALUE_IF_MSG(problem, Ref<Image>(), problem);
	const bool is_ktx1 = texture->classId == ktxTexture1_c;
	RETURN_VALUE_IF_MSG(!is_ktx1 && texture->classId != ktxTexture2_c, Ref<Image>(), "Unsupported version KTX texture file.");
	problem = transcode_basis(texture);
	RETURN_VALUE_IF_MSG(problem, Ref<Image>(), problem);

	const uint32_t source = is_ktx1 ? reinterpret_cast<ktxTexture1 *>(texture)->glInternalformat : reinterpret_cast<ktxTexture2 *>(texture)->vkFormat;
	const FormatRow *row = is_ktx1 ? find_row(GL_FORMATS, source) : find_row(VK_FORMATS, source);
	RETURN_VALUE_IF_MSG(!row, Ref<Image>(), "Unsupported format " + itos(source) + (is_ktx1 ? " of KTX1 texture file." : " of KTX2 texture file."));

	const uint32_t levels = count_usable_levels(texture, row->format);
	RETURN_VALUE_IF_MSG(levels == 0, Ref<Image>(), "Unsupported padded KTX texture file.");
	Vector<uint8_t> data;
	RETURN_VALUE_IF_MSG(!copy_levels(texture, levels, data), Ref<Image>(), "Invalid KTX texture file.");

	Ref<Image> image = heap_new(Image(texture->baseWidth, texture->baseHeight, levels - 1, row->format, data));
	if (row->srgb) {
		image->srgb_to_linear();
	}
	if (out_error_arg) {
		*out_error_arg = OK;
	}
	return image;
}

} // namespace

Ref<Resource> ResourceFormatKTX::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_CANT_OPEN;
	}

	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	if (f.is_null()) {
		return Ref<Resource>();
	}

	if (out_error_arg) {
		*out_error_arg = ERR_FILE_CORRUPT;
	}

	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), "Unable to open KTX texture file '" + in_path + "'.");
	Ref<Image> img = load_from_file_access(f, out_error_arg);
	Ref<ImageTexture> texture = ImageTexture::create_from_image(img);
	return texture;
}

static Ref<Image> _ktx_mem_loader_func(const uint8_t *in_ktx, int in_size_arg) {
	Ref<FileAccessMemory> f;
	f.instantiate();
	f->open_custom(in_ktx, in_size_arg);
	Error err = ERR_FILE_CORRUPT;
	Ref<Image> img = load_from_file_access(f, &err);
	RETURN_VALUE_IF(err, Ref<Image>());
	return img;
}

void ResourceFormatKTX::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("ktx");
	in_extensions->push_back("ktx2");
}

bool ResourceFormatKTX::handles_type(const String &in_type_arg) const {
	return ClassRegistry::is_parent_class(in_type_arg, "Texture2D");
}

String ResourceFormatKTX::get_resource_type(const String &in_path) const {
	if (in_path.has_extension("ktx") || in_path.has_extension("ktx2")) {
		return "ImageTexture";
	}
	return "";
}

ResourceFormatKTX::ResourceFormatKTX() {
	Image::_ktx_mem_loader_func = _ktx_mem_loader_func;
}
