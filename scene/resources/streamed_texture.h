/**************************************************************************/
/*  streamed_texture.h                                                    */

#pragma once

#include "core/io/resource_loader.h"
#include "scene/resources/texture.h"
#include "systems/rendering/rendering_system_types.h"

#include <atomic>

class BitMap;
class ResourceImporterStreamedTexture;

class StreamedTexture2D : public Texture2D {
	ORBLIT_CLASS(StreamedTexture2D, Texture2D);

	// Maximum LOD level supported (13 = ~8192px down to 1px)
	static constexpr int MAX_LOD_LEVEL = 13;

	struct StreamedTexture2DLoadData {
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t mipmap_count = 0;
		Image::Format format = Image::FORMAT_DXT1;
		Ref<Image> image;
		bool request_normal = false;
		bool request_roughness = false;
		uint32_t streaming_min = 0;
		uint32_t streaming_max = 0;
	};

	struct StreamedTextureFileHeader {
		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t data_size = 0;
		Image::Format format = Image::FORMAT_DXT1;
		uint32_t num_mipmaps = 0;
		LocalVector<Pair<uint32_t, uint32_t>> mipmap_offset_size;
		uint32_t flags = 0;
		uint32_t streaming_min = 0;
		uint32_t streaming_max = 0;
	};

	enum FormatBits {
		FORMAT_BIT_DETECT_NORMAL = 1 << 0,
		FORMAT_BIT_DETECT_ROUGHNESS = 1 << 1,
	};

	static Error _parse_header(const String &in_path, StreamedTextureFileHeader &out_header_arg, Ref<FileAccess> &out_file);
	static Error _load_mips_from_file(Ref<FileAccess> in_file, const StreamedTextureFileHeader &in_header, uint32_t in_start_mip, uint32_t in_mip_count, Vector<uint8_t> &out_mip_data);
	static Error _load_data(const String &in_path, const uint8_t in_mip_level, struct StreamedTexture2DLoadData &in_load_data);
	static Error _save_data(const String &in_path, const Ref<Image> &in_image_arg, uint32_t in_flags_arg, uint32_t in_streaming_min, uint32_t in_streaming_max);
	uint8_t _get_initial_streaming_mip(uint32_t in_streaming_min, uint32_t in_streaming_max) const;

	Ref<Image> _load_image(const String &in_path, uint8_t in_mip_level) const {
		StreamedTexture2DLoadData load_data;
		load_data.image = Ref<Image>();
		load_data.image.instantiate();

		Error err = _load_data(in_path, in_mip_level, load_data);
		if (err != OK) {
			return Ref<Image>();
		}

		return load_data.image;
	}

	void _save_image(const String &in_path, const Ref<Image> &in_image_arg) const {
		_save_data(in_path, in_image_arg, 0, 0, 0);
	}

	void update_texture();
	void texture_reload(uint8_t in_mip_level);
	std::atomic<uint8_t> _current_mip = 0; // Atomic for thread-safe access from I/O thread
	bool use_streaming = false;

	RID streaming_state;

	// LOD override settings (0 = use default from project settings)
	int min_lod_override = 0;
	int max_lod_override = 0;

	Error _load_internal(const String &in_path, bool in_load_settings = true);

	String path_to_file;
	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;
	int w = 0;
	int h = 0;
	uint32_t num_mipmaps = 0;
	mutable Ref<BitMap> alpha_cache;

	typedef void (*TextureFormatRequestCallback)(const Ref<StreamedTexture2D> &);
	typedef void (*TextureFormatRoughnessRequestCallback)(const Ref<StreamedTexture2D> &, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel);

	static void _requested_roughness(void *in_ud, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel);
	static void _requested_normal(void *in_ud);

protected:
	static void register_members();
	virtual void reload_from_file() override;

public:
	static TextureFormatRoughnessRequestCallback request_roughness_callback;
	static TextureFormatRequestCallback request_normal_callback;

	void set_max_lod_override(int in_max_lod);
	int get_max_lod_override() const;

	void set_min_lod_override(int in_min_lod);
	int get_min_lod_override() const;

	Error load(const String &in_path);

	virtual Image::Format get_format() const override;
	String get_load_path() const;

	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual RID get_rid() const override;

	virtual void set_path(const String &in_path, bool in_take_over) override;

	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	virtual bool has_alpha() const override;
	virtual bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	virtual Ref<Image> get_image() const override;

	StreamedTexture2D();
	~StreamedTexture2D();

	friend class ResourceImporterStreamedTexture; // For saving to stex format
};

class ResourceFormatLoaderStreamedTexture2D : public ResourceFormatLoader {
	ORBLIT_SOFTCLASS(ResourceFormatLoaderStreamedTexture2D, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *in_extensions) const override;
	virtual bool handles_type(const String &in_type_arg) const override;
	virtual String get_resource_type(const String &in_path) const override;
};
