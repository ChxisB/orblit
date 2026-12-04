/**************************************************************************/
/*  compressed_texture.h                                                  */

#pragma once

#include "scene/resources/texture.h"
#include "systems/rendering/rendering_system_enums.h"

class BitMap;

class CompressedTexture2D : public Texture2D {
	ORBLIT_CLASS(CompressedTexture2D, Texture2D);

public:
	enum DataFormat {
		DATA_FORMAT_IMAGE,
		DATA_FORMAT_PNG,
		DATA_FORMAT_WEBP,
		DATA_FORMAT_BASIS_UNIVERSAL,
	};

	enum {
		FORMAT_VERSION = 1
	};

	enum FormatBits {
		FORMAT_BIT_HAS_MIPMAPS = 1 << 23,
		FORMAT_BIT_DETECT_3D = 1 << 24,
		//FORMAT_BIT_DETECT_SRGB = 1 << 25,
		FORMAT_BIT_DETECT_NORMAL = 1 << 26,
		FORMAT_BIT_DETECT_ROUGNESS = 1 << 27,
	};

private:
	String path_to_file;
	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;
	int w = 0;
	int h = 0;
	bool mipmaps = false;
	mutable Ref<BitMap> alpha_cache;

	Error _load_data(const String &in_path, int &out_width_arg, int &out_height_arg, Ref<Image> &image, bool &out_request_3d, bool &out_request_normal, bool &out_request_roughness, int &mipmap_limit);
	virtual void reload_from_file() override;

	static void _requested_3d(void *in_ud);
	static void _requested_roughness(void *in_ud, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel);
	static void _requested_normal(void *in_ud);

protected:
	static void register_members();

public:
	static Ref<Image> load_image_from_file(Ref<FileAccess> in_file);

	typedef void (*TextureFormatRequestCallback)(const Ref<CompressedTexture2D> &);
	typedef void (*TextureFormatRoughnessRequestCallback)(const Ref<CompressedTexture2D> &, const String &in_normal_path, RenderingSystemEnums::TextureDetectRoughnessChannel in_roughness_channel);

	static TextureFormatRequestCallback request_3d_callback;
	static TextureFormatRoughnessRequestCallback request_roughness_callback;
	static TextureFormatRequestCallback request_normal_callback;

	virtual Image::Format get_format() const override;
	virtual int get_mipmap_count() const override;
	virtual bool has_mipmaps() const override;
	Error load(const String &in_path);
	String get_load_path() const;

	int get_width() const override;
	int get_height() const override;
	virtual RID get_rid() const override;

	virtual void set_path(const String &in_path, bool in_take_over) override;

	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	virtual bool has_alpha() const override;
	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	virtual Ref<Image> get_image() const override;

	~CompressedTexture2D();
};

class CompressedTextureLayered : public TextureLayered {
	ORBLIT_CLASS(CompressedTextureLayered, TextureLayered);

public:
	enum DataFormat {
		DATA_FORMAT_IMAGE,
		DATA_FORMAT_PNG,
		DATA_FORMAT_WEBP,
		DATA_FORMAT_BASIS_UNIVERSAL,
	};

	enum {
		FORMAT_VERSION = 1
	};

	enum FormatBits {
		FORMAT_BIT_HAS_MIPMAPS = 1 << 23,
	};

private:
	Error _load_data(const String &in_path, Vector<Ref<Image>> &images, int &mipmap_limit);
	String path_to_file;
	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;
	int w = 0;
	int h = 0;
	int layers = 0;
	bool mipmaps = false;
	LayeredType layered_type = LayeredType::LAYERED_TYPE_2D_ARRAY;

	virtual void reload_from_file() override;

protected:
	static void register_members();

public:
	Image::Format get_format() const override;
	Error load(const String &in_path);
	String get_load_path() const;
	virtual LayeredType get_layered_type() const override;

	int get_width() const override;
	int get_height() const override;
	int get_layers() const override;
	virtual bool has_mipmaps() const override;
	virtual RID get_rid() const override;

	virtual void set_path(const String &in_path, bool in_take_over) override;

	virtual Ref<Image> get_layer_data(int in_layer) const override;

	CompressedTextureLayered(LayeredType in_layered_type);
	~CompressedTextureLayered();
};

class CompressedTexture2DArray : public CompressedTextureLayered {
	ORBLIT_CLASS(CompressedTexture2DArray, CompressedTextureLayered)
public:
	CompressedTexture2DArray() :
			CompressedTextureLayered(LAYERED_TYPE_2D_ARRAY) {}
};

class CompressedCubemap : public CompressedTextureLayered {
	ORBLIT_CLASS(CompressedCubemap, CompressedTextureLayered);

public:
	CompressedCubemap() :
			CompressedTextureLayered(LAYERED_TYPE_CUBEMAP) {}
};

class CompressedCubemapArray : public CompressedTextureLayered {
	ORBLIT_CLASS(CompressedCubemapArray, CompressedTextureLayered);

public:
	CompressedCubemapArray() :
			CompressedTextureLayered(LAYERED_TYPE_CUBEMAP_ARRAY) {}
};

class CompressedTexture3D : public Texture3D {
	ORBLIT_CLASS(CompressedTexture3D, Texture3D);

public:
	enum DataFormat {
		DATA_FORMAT_IMAGE,
		DATA_FORMAT_PNG,
		DATA_FORMAT_WEBP,
		DATA_FORMAT_BASIS_UNIVERSAL,
	};

	enum {
		FORMAT_VERSION = 1
	};

	enum FormatBits {
		FORMAT_BIT_HAS_MIPMAPS = 1 << 23,
	};

private:
	Error _load_data(const String &in_path, Vector<Ref<Image>> &out_data_arg, Image::Format &out_format, int &out_width_arg, int &out_height_arg, int &out_depth, bool &out_mipmaps);
	String path_to_file;
	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;
	int w = 0;
	int h = 0;
	int d = 0;
	bool mipmaps = false;

	virtual void reload_from_file() override;

protected:
	static void register_members();

public:
	Image::Format get_format() const override;
	Error load(const String &in_path);
	String get_load_path() const;

	int get_width() const override;
	int get_height() const override;
	int get_depth() const override;
	virtual bool has_mipmaps() const override;
	virtual RID get_rid() const override;

	virtual void set_path(const String &in_path, bool in_take_over) override;

	virtual Vector<Ref<Image>> get_data() const override;

	~CompressedTexture3D();
};
