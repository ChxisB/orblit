/**************************************************************************/
/*  image.h                                                               */

#pragma once

#include "core/io/resource.h"
#include "core/math/color.h"

class Image;

// Hooks that the codec modules install at startup. The core never links to a
// codec directly, so an editor or export template carries only the codecs it
// was built with. A null hook means the codec is missing.

typedef Error (*SavePNGFunc)(const String &in_path, const Ref<Image> &in_img);
typedef Vector<uint8_t> (*SavePNGBufferFunc)(const Ref<Image> &in_img, bool in_fast);

typedef Error (*SaveJPGFunc)(const String &in_path, const Ref<Image> &in_img, float in_quality);
typedef Vector<uint8_t> (*SaveJPGBufferFunc)(const Ref<Image> &in_img, float in_quality);

typedef Error (*SaveWebPFunc)(const String &in_path, const Ref<Image> &in_img, const bool in_lossy, const float in_quality);
typedef Vector<uint8_t> (*SaveWebPBufferFunc)(const Ref<Image> &in_img, const bool in_lossy, const float in_quality);

typedef Error (*SaveEXRFunc)(const String &in_path, const Ref<Image> &in_img, bool in_grayscale, bool in_color_image, float in_max_value);
typedef Vector<uint8_t> (*SaveEXRBufferFunc)(const Ref<Image> &in_img, bool in_grayscale, bool in_color_image, float in_max_value);

typedef Error (*SaveDDSFunc)(const String &in_path, const Ref<Image> &in_img);
typedef Vector<uint8_t> (*SaveDDSBufferFunc)(const Ref<Image> &in_img);

typedef Ref<Image> (*ImageMemLoadFunc)(const uint8_t *in_data, int in_size);
typedef Ref<Image> (*ScalableImageMemLoadFunc)(const uint8_t *in_data, int in_size, float in_scale);

// A block of pixels held in memory, with optional mipmaps. It can hold plain
// colour data or GPU-compressed data. It is loaded from a file, built in code,
// or handed to the renderer as a texture source.
class Image : public Resource {
	ORBLIT_CLASS(Image, Resource);

public:
	// Size limits, enforced when an image is created.
	enum {
		MAX_WIDTH = (1 << 24),
		MAX_HEIGHT = (1 << 24),
		MAX_PIXELS = 268435456 // 16384 x 16384.
	};

	// The order is part of the scripting API and of saved files, so a new format goes last, before FORMAT_MAX.
	enum Format : int32_t {
		// Uncompressed, 8 bits per channel.
		FORMAT_L8, // One gray channel.
		FORMAT_LA8, // Gray and alpha.
		FORMAT_R8,
		FORMAT_RG8,
		FORMAT_RGB8,
		FORMAT_RGBA8,
		// Uncompressed, packed into 16 or 32 bits.
		FORMAT_RGBA4444,
		FORMAT_RGB565,
		// Uncompressed, 32-bit float channels.
		FORMAT_RF,
		FORMAT_RGF,
		FORMAT_RGBF,
		FORMAT_RGBAF,
		// Uncompressed, 16-bit half-float channels.
		FORMAT_RH,
		FORMAT_RGH,
		FORMAT_RGBH,
		FORMAT_RGBAH,
		// Shared-exponent HDR colour in 32 bits.
		FORMAT_RGBE9995,
		// S3TC and RGTC block compression, also known as BC1 to BC5.
		FORMAT_DXT1,
		FORMAT_DXT3,
		FORMAT_DXT5,
		FORMAT_RGTC_R,
		FORMAT_RGTC_RG,
		// BPTC block compression, also known as BC7 and BC6.
		FORMAT_BPTC_RGBA,
		FORMAT_BPTC_RGBF, // BC6 with signed values.
		FORMAT_BPTC_RGBFU, // BC6 with unsigned values.
		// ETC and ETC2 block compression, common on mobile GPUs.
		FORMAT_ETC,
		FORMAT_ETC2_R11,
		FORMAT_ETC2_R11S, // Signed values. This is not an sRGB format.
		FORMAT_ETC2_RG11,
		FORMAT_ETC2_RG11S, // Signed values. This is not an sRGB format.
		FORMAT_ETC2_RGB8,
		FORMAT_ETC2_RGBA8,
		FORMAT_ETC2_RGB8A1,
		// Normal maps keep X in red and Y in alpha. Shaders swizzle them back to RG.
		FORMAT_ETC2_RA_AS_RG,
		FORMAT_DXT5_RA_AS_RG,
		// ASTC block compression. The number is the block edge in pixels.
		FORMAT_ASTC_4x4,
		FORMAT_ASTC_4x4_HDR,
		FORMAT_ASTC_8x8,
		FORMAT_ASTC_8x8_HDR,
		// Uncompressed, 16-bit integer channels.
		FORMAT_R16,
		FORMAT_RG16,
		FORMAT_RGB16,
		FORMAT_RGBA16,
		FORMAT_R16I,
		FORMAT_RG16I,
		FORMAT_RGB16I,
		FORMAT_RGBA16I,
		FORMAT_ASTC_6x6,
		FORMAT_ASTC_6x6_HDR,
		FORMAT_MAX
	};

	static const char *format_names[FORMAT_MAX];

	enum Interpolation {
		INTERPOLATE_NEAREST,
		INTERPOLATE_BILINEAR,
		INTERPOLATE_CUBIC,
		INTERPOLATE_TRILINEAR,
		INTERPOLATE_LANCZOS,
	};

	// Which channels carry data. A compressor uses this to spend its bits where they matter.
	enum UsedChannels {
		USED_CHANNELS_L,
		USED_CHANNELS_LA,
		USED_CHANNELS_R,
		USED_CHANNELS_RG,
		USED_CHANNELS_RGB,
		USED_CHANNELS_RGBA,
	};

	enum BPTCFormat {
		BPTC_DETECT,
		BPTC_FORCE_SIGNED,
		BPTC_FORCE_UNSIGNED,
	};

	enum RoughnessChannel {
		ROUGHNESS_CHANNEL_R,
		ROUGHNESS_CHANNEL_G,
		ROUGHNESS_CHANNEL_B,
		ROUGHNESS_CHANNEL_A,
		ROUGHNESS_CHANNEL_L,
	};

	enum Image3DValidateError {
		VALIDATE_3D_OK,
		VALIDATE_3D_ERR_IMAGE_EMPTY,
		VALIDATE_3D_ERR_MISSING_IMAGES,
		VALIDATE_3D_ERR_EXTRA_IMAGES,
		VALIDATE_3D_ERR_IMAGE_SIZE_MISMATCH,
		VALIDATE_3D_ERR_IMAGE_FORMAT_MISMATCH,
		VALIDATE_3D_ERR_IMAGE_HAS_MIPMAPS,
	};

	enum CompressMode {
		COMPRESS_S3TC,
		COMPRESS_ETC,
		COMPRESS_ETC2,
		COMPRESS_BPTC,
		COMPRESS_ASTC,
		COMPRESS_MAX,
	};

	// What the pixels mean. The compressor picks its error metric from this.
	enum CompressSource {
		COMPRESS_SOURCE_GENERIC,
		COMPRESS_SOURCE_SRGB,
		COMPRESS_SOURCE_NORMAL,
		COMPRESS_SOURCE_MAX,
	};

	enum CompressProfile {
		COMPRESS_PROFILE_AUTOMATIC,
		COMPRESS_PROFILE_MAX_QUALITY,
		COMPRESS_PROFILE_COMPRESSED,
		COMPRESS_PROFILE_MAX_COMPRESSION,
		COMPRESS_PROFILE_MAX
	};

	enum AlphaMode {
		ALPHA_NONE,
		ALPHA_BIT,
		ALPHA_BLEND
	};

	struct BasisUniversalPackerParams {
		int uastc_level = 0;
		float rdo_quality_loss = 0;
	};

	// File and buffer writers.
	static inline SavePNGFunc save_png_func = nullptr;
	static inline SaveJPGFunc save_jpg_func = nullptr;
	static inline SaveEXRFunc save_exr_func = nullptr;
	static inline SaveWebPFunc save_webp_func = nullptr;
	static inline SaveDDSFunc save_dds_func = nullptr;
	static inline SavePNGBufferFunc save_png_buffer_func = nullptr;
	static inline SaveEXRBufferFunc save_exr_buffer_func = nullptr;
	static inline SaveJPGBufferFunc save_jpg_buffer_func = nullptr;
	static inline SaveWebPBufferFunc save_webp_buffer_func = nullptr;
	static inline SaveDDSBufferFunc save_dds_buffer_func = nullptr;

	// Decoders for image bytes held in memory.
	static inline ImageMemLoadFunc _png_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _png_mem_unpacker_func = nullptr;
	static inline ImageMemLoadFunc _jpg_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _webp_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _tga_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _bmp_mem_loader_func = nullptr;
	static inline ScalableImageMemLoadFunc _svg_scalable_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _ktx_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _dds_mem_loader_func = nullptr;
	static inline ImageMemLoadFunc _exr_mem_loader_func = nullptr;

	// GPU texture compressors.
	static inline void (*_image_compress_bc_func)(Image *, UsedChannels in_channels) = nullptr;
	static inline void (*_image_compress_bptc_func)(Image *, UsedChannels in_channels, BPTCFormat in_bptc_format) = nullptr;
	static inline void (*_image_compress_etc1_func)(Image *) = nullptr;
	static inline void (*_image_compress_etc2_func)(Image *, UsedChannels in_channels) = nullptr;
	static inline void (*_image_compress_astc_func)(Image *, UsedChannels in_channels, CompressProfile in_profile) = nullptr;
	// Rate-distortion variants, which trade time for a smaller file.
	static inline Error (*_image_compress_bptc_rd_func)(Image *, UsedChannels in_channels, BPTCFormat in_bptc_format) = nullptr;
	static inline Error (*_image_compress_bc_rd_func)(Image *, UsedChannels in_channels) = nullptr;

	// GPU texture decompressors.
	static inline void (*_image_decompress_bc)(Image *) = nullptr;
	static inline void (*_image_decompress_bptc)(Image *) = nullptr;
	static inline void (*_image_decompress_etc1)(Image *) = nullptr;
	static inline void (*_image_decompress_etc2)(Image *) = nullptr;
	static inline void (*_image_decompress_astc)(Image *) = nullptr;

	// Packers and unpackers that store a whole image inside another file, such as a resource.
	static inline Vector<uint8_t> (*webp_lossy_packer)(const Ref<Image> &in_image, float in_quality) = nullptr;
	static inline Vector<uint8_t> (*webp_lossless_packer)(const Ref<Image> &in_image) = nullptr;
	static inline Vector<uint8_t> (*png_packer)(const Ref<Image> &in_image) = nullptr;
	static inline Vector<uint8_t> (*basis_universal_packer)(const Ref<Image> &in_image, UsedChannels in_channels, const BasisUniversalPackerParams &in_basisu_params) = nullptr;
	static inline Ref<Image> (*webp_unpacker)(const Vector<uint8_t> &in_buffer) = nullptr;
	static inline Ref<Image> (*png_unpacker)(const Vector<uint8_t> &in_buffer) = nullptr;
	static inline Ref<Image> (*basis_universal_unpacker)(const Vector<uint8_t> &in_buffer) = nullptr;
	static inline Ref<Image> (*basis_universal_unpacker_ptr)(const uint8_t *in_data, int in_size) = nullptr;

protected:
	virtual Ref<Resource> _duplicate(const DuplicateParams &in_params) const override;

	static void register_members();

private:
	// Pixels are stored row by row, top row first. The base level comes first
	// and each mipmap level follows it, down to 1x1.
	Format format = FORMAT_L8;
	Vector<uint8_t> data;
	int width = 0;
	int height = 0;
	bool mipmaps = false;

	// The byte size and level count of a mipmap chain. next_size is the size
	// of the level after the last one counted.
	struct MipmapChain {
		int64_t bytes = 0;
		int mipmap_count = 0;
		Size2i next_size;
	};

	// One mipmap level inside the pixel storage.
	struct LevelView {
		uint8_t *pixels;
		uint32_t width;
		uint32_t height;
	};

	// Storage layout.
	void _locate_mipmap(int in_level, int64_t &out_offset, int &out_width, int &out_height) const;
	static MipmapChain _measure_chain(int in_width, int in_height, Format in_format, int in_last_level);

	// Whole-image operations that the public methods build on.
	void _copy_internals_from(const Image &in_image);
	void _convert_by_channels(Format in_new_format);
	void _convert_by_color(Format in_new_format);
	void _resize_unchecked(int in_width, int in_height, Interpolation in_interpolation);
	void _resample_into(Image &out_image, Interpolation in_interpolation) const;
	void _scale_level_into(Image &out_image, int in_level, Interpolation in_interpolation) const;
	void _copy_visible_rows(Image &out_image, const Rect2i &in_area) const;

	// Reads and writes one pixel of an uncompressed format. in_index counts pixels, not bytes.
	Color _get_color_at_ofs(const uint8_t *in_pixels, uint32_t in_index) const;
	void _set_color_at_ofs(uint8_t *out_pixels, uint32_t in_index, const Color &in_colour);

	// Alpha coverage, used to keep cut-out shapes from thinning out in the small mipmap levels.
	float _alpha_test_coverage(const LevelView &in_level, float in_alpha_ref, float in_alpha_scale) const;
	void _scale_alpha_to_coverage(const LevelView &in_level, float in_desired_coverage, float in_alpha_ref);
	void _scale_mipmap_alpha_bias(const LevelView &in_level, float in_scale, float in_bias);

	// Scripting access to the whole image as one dictionary.
	void _set_data(const Dictionary &in_data);
	Dictionary _get_data() const;

	Error _load_from_buffer(const Vector<uint8_t> &in_array, ImageMemLoadFunc in_loader);

public:
	// Size, format and raw storage.
	int get_width() const;
	int get_height() const;
	Size2i get_size() const;
	Format get_format() const;
	bool is_empty() const;
	bool is_compressed() const;
	const Vector<uint8_t> &get_data() const _LIFETIME_BOUND_;
	int64_t get_data_size() const;
	const uint8_t *ptr() const;
	uint8_t *ptrw();

	// Mipmap chain of this image.
	bool has_mipmaps() const;
	int get_mipmap_count() const;
	int64_t get_mipmap_offset(int in_mipmap) const;
	void get_mipmap_offset_and_size(int in_mipmap, int64_t &out_ofs, int64_t &out_size) const;
	void get_mipmap_offset_size_and_dimensions(int in_mipmap, int64_t &out_ofs, int64_t &out_size, int &out_w, int &out_h) const;
	Ref<Image> get_image_from_mipmap(int in_mipmap) const;
	Error generate_mipmaps(bool in_renormalize = false, bool in_preserve_alpha_test_coverage = false, float in_alpha_test_threshold = 0.5);
	Error generate_mipmap_roughness(RoughnessChannel in_roughness_channel, const Ref<Image> &in_normal_map);
	void clear_mipmaps();

	// Storage sizes for any width, height and format, without needing an image.
	static int get_format_pixel_size(Format in_format);
	static uint64_t get_format_pixels_shifted(Format in_format, uint64_t in_pixels);
	static int get_format_block_size(Format in_format);
	static void get_format_min_pixel_size(Format in_format, int &out_w, int &out_h);
	static String get_format_name(Format in_format);
	static uint32_t get_format_component_mask(Format in_format);
	static bool is_format_compressed(Format in_format);
	static int64_t get_image_data_size(int in_width, int in_height, Format in_format, bool in_mipmaps = false);
	static int get_image_required_mipmaps(int in_width, int in_height, Format in_format);
	static Size2i get_image_mipmap_size(int in_width, int in_height, Format in_format, int in_mipmap);
	static int64_t get_image_mipmap_offset(int in_width, int in_height, Format in_format, int in_mipmap);
	static int64_t get_image_mipmap_offset_and_dimensions(int in_width, int in_height, Format in_format, int in_mipmap, int &out_w, int &out_h);

	// Layers of a 3D texture must all agree on size and format.
	static Image3DValidateError validate_3d_image(Format in_format, int in_width, int in_height, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_images);
	static String get_3d_image_validation_error_text(Image3DValidateError in_error);

	// Creating an image or replacing its pixels.
	Image() = default;
	Image(int in_width, int in_height, bool in_use_mipmaps, Format in_format);
	Image(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data);
	// Decodes a PNG, JPG or WebP held in memory.
	Image(const uint8_t *in_memory, int in_length);
	// An embedded array passes its own size to the decoder.
	template <size_t N>
	explicit Image(const uint8_t (&in_memory)[N]) :
			Image(in_memory, int(N)) {}
	Image(const char **in_xpm);

	static Ref<Image> create_empty(int in_width, int in_height, bool in_use_mipmaps, Format in_format);
	static Ref<Image> create_from_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data);
	void set_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data);
	void initialize_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format);
	void initialize_data(int in_width, int in_height, bool in_use_mipmaps, Format in_format, const Vector<uint8_t> &in_data);
	void initialize_data(const char **in_xpm);
	void copy_internals_from(const Ref<Image> &in_image);
	void set_as_black();

	// Loading and saving files and byte buffers.
	Error load(const String &in_path);
	static Ref<Image> load_from_file(const String &in_path);
	Error load_png_from_buffer(const Vector<uint8_t> &in_array);
	Error load_jpg_from_buffer(const Vector<uint8_t> &in_array);
	Error load_webp_from_buffer(const Vector<uint8_t> &in_array);
	Error load_tga_from_buffer(const Vector<uint8_t> &in_array);
	Error load_bmp_from_buffer(const Vector<uint8_t> &in_array);
	Error load_ktx_from_buffer(const Vector<uint8_t> &in_array);
	Error load_dds_from_buffer(const Vector<uint8_t> &in_array);
	Error load_exr_from_buffer(const Vector<uint8_t> &in_array);
	Error load_svg_from_buffer(const Vector<uint8_t> &in_array, float in_scale = 1.0);
	Error load_svg_from_string(const String &in_svg_str, float in_scale = 1.0);

	Error save_png(const String &in_path) const;
	Error save_jpg(const String &in_path, float in_quality = 0.75) const;
	Error save_dds(const String &in_path) const;
	Error save_exr(const String &in_path, bool in_grayscale = false, bool in_color_image = false, float in_max_value = -1.0f) const;
	Error save_webp(const String &in_path, const bool in_lossy = false, const float in_quality = 0.75f) const;
	Vector<uint8_t> save_png_to_buffer() const;
	Vector<uint8_t> _save_png_to_buffer(bool in_fast = false) const;
	Vector<uint8_t> save_jpg_to_buffer(float in_quality = 0.75) const;
	Vector<uint8_t> save_exr_to_buffer(bool in_grayscale = false, bool in_color_image = false, float in_max_value = -1.0f) const;
	Vector<uint8_t> save_dds_to_buffer() const;
	Vector<uint8_t> save_webp_to_buffer(const bool in_lossy = false, const float in_quality = 0.75f) const;

	// Changing the pixel format. Conversion only targets uncompressed formats.
	void convert(Format in_new_format);
	UsedChannels detect_used_channels(CompressSource in_source = COMPRESS_SOURCE_GENERIC) const;
	void optimize_channels();
	AlphaMode detect_alpha() const;
	bool is_invisible() const;

	// GPU texture compression. decompress() is the reverse and needs the matching codec module.
	Error compress(CompressMode in_mode, CompressSource in_source = COMPRESS_SOURCE_GENERIC, CompressProfile in_profile = COMPRESS_PROFILE_AUTOMATIC);
	Error compress_from_channels(CompressMode in_mode, UsedChannels in_channels, CompressProfile in_profile = COMPRESS_PROFILE_AUTOMATIC);
	Error _compress_from_channels(CompressMode in_mode, UsedChannels in_channels, CompressProfile in_profile, BPTCFormat in_bptc_format);
	Error decompress();
	static bool can_decompress(const String &in_format_tag);

	// Geometry.
	void resize_to_po2(bool in_square = false, Interpolation in_interpolation = INTERPOLATE_BILINEAR);
	void resize(int in_width, int in_height, Interpolation in_interpolation = INTERPOLATE_BILINEAR);
	void shrink_x2();
	bool is_size_po2() const;
	// Cropping to a larger size fills the new area with black.
	void crop_from_point(int in_x, int in_y, int in_width, int in_height);
	void crop(int in_width, int in_height);
	void rotate_90(ClockDirection in_direction);
	void rotate_180();
	void flip_x();
	void flip_y();
	Rect2i get_used_rect() const;
	Ref<Image> get_region(const Rect2i &in_area) const;

	// Whole-image colour operations.
	void normalize();
	void fix_alpha_edges();
	void premultiply_alpha();
	void srgb_to_linear();
	void linear_to_srgb();
	void normal_map_to_xy();
	Ref<Image> rgbe_to_srgb();
	void bump_map_to_normal_map(float in_bump_scale = 1.0);
	bool detect_signed(bool in_include_mips = true) const;
	void convert_rg_to_ra_rgba8();
	void convert_ra_rgba8_to_rg();
	void convert_rgba8_to_bgra8();
	void adjust_bcs(float in_brightness, float in_contrast, float in_saturation);

	// Single pixels and rectangles.
	Color get_pixelv(const Point2i &in_point) const;
	Color get_pixel(int in_x, int in_y) const;
	void set_pixelv(const Point2i &in_point, const Color &in_colour);
	void set_pixel(int in_x, int in_y, const Color &in_colour);
	void blit_rect(const Ref<Image> &in_src, const Rect2i &in_src_rect, const Point2i &in_dest);
	void blit_rect_mask(const Ref<Image> &in_src, const Ref<Image> &in_mask, const Rect2i &in_src_rect, const Point2i &in_dest);
	void blend_rect(const Ref<Image> &in_src, const Rect2i &in_src_rect, const Point2i &in_dest);
	void blend_rect_mask(const Ref<Image> &in_src, const Ref<Image> &in_mask, const Rect2i &in_src_rect, const Point2i &in_dest);
	void fill(const Color &in_colour);
	void fill_rect(const Rect2i &in_rect, const Color &in_colour);

	// Compares two images of the same size. The result holds the keys the scripting API documents.
	Dictionary compute_image_metrics(const Ref<Image> in_compared_image, bool in_luma_metric = true);
};

DECLARE_VARIANT_ENUM(Image::Format)
DECLARE_VARIANT_ENUM(Image::Interpolation)
DECLARE_VARIANT_ENUM(Image::CompressMode)
DECLARE_VARIANT_ENUM(Image::CompressSource)
DECLARE_VARIANT_ENUM(Image::UsedChannels)
DECLARE_VARIANT_ENUM(Image::AlphaMode)
DECLARE_VARIANT_ENUM(Image::RoughnessChannel)
DECLARE_VARIANT_ENUM(Image::CompressProfile)
