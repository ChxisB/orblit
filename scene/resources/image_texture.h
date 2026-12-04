/**************************************************************************/
/*  image_texture.h                                                       */

#pragma once

#include "scene/resources/texture.h"

class BitMap;

class ImageTexture : public Texture2D {
	ORBLIT_CLASS(ImageTexture, Texture2D);
	RES_BASE_EXTENSION("tex");

	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;
	bool mipmaps = false;
	int w = 0;
	int h = 0;
	Size2 size_override;
	mutable Ref<BitMap> alpha_cache;
	bool image_stored = false;

protected:
	virtual void reload_from_file() override;
	static void register_members();

public:
	void set_image(const Ref<Image> &in_image_arg);
	static Ref<ImageTexture> create_from_image(const Ref<Image> &in_image_arg);

	virtual Image::Format get_format() const override;

	void update(const Ref<Image> &in_image_arg);
	Ref<Image> get_image() const override;

	int get_width() const override;
	int get_height() const override;

	virtual RID get_rid() const override;

	bool has_alpha() const override;
	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	void draw_msdf_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), int in_outline_size = 0, float in_px_range = 1.0, float in_scale = 1.0) const;
	void draw_lcd_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1)) const;

	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	void set_size_override(const Size2i &in_size_arg);

	virtual void set_path(const String &in_path, bool in_take_over = false) override;

	~ImageTexture();
};

class ImageTextureLayered : public TextureLayered {
	ORBLIT_CLASS(ImageTextureLayered, TextureLayered);

	LayeredType layered_type;

	mutable RID texture;
	Image::Format format = Image::FORMAT_L8;

	int width = 0;
	int height = 0;
	int layers = 0;
	bool mipmaps = false;

	Error _create_from_images(const TypedArray<Image> &in_images);

	TypedArray<Image> _get_images() const;
	void _set_images(const TypedArray<Image> &in_images);

protected:
	static void register_members();

public:
	virtual Image::Format get_format() const override;
	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual int get_layers() const override;
	virtual bool has_mipmaps() const override;
	virtual LayeredType get_layered_type() const override;

	Error create_from_images(Vector<Ref<Image>> in_images);
	void update_layer(const Ref<Image> &in_image_arg, int in_layer);
	virtual Ref<Image> get_layer_data(int in_layer) const override;

	virtual RID get_rid() const override;
	virtual void set_path(const String &in_path, bool in_take_over = false) override;

	ImageTextureLayered(LayeredType in_layered_type);
	~ImageTextureLayered();
};

class ImageTexture3D : public Texture3D {
	ORBLIT_CLASS(ImageTexture3D, Texture3D);

	mutable RID texture;

	Image::Format format = Image::FORMAT_L8;
	int width = 1;
	int height = 1;
	int depth = 1;
	bool mipmaps = false;
	bool images_stored = false;

	TypedArray<Image> _get_images() const;
	void _set_images(const TypedArray<Image> &in_images);

protected:
	static void register_members();

	Error _create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const TypedArray<Image> &in_data_arg);
	void _update(const TypedArray<Image> &in_data_arg);

public:
	virtual Image::Format get_format() const override;
	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual int get_depth() const override;
	virtual bool has_mipmaps() const override;

	Error create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg);
	void update(const Vector<Ref<Image>> &in_data_arg);
	virtual Vector<Ref<Image>> get_data() const override;

	virtual RID get_rid() const override;
	virtual void set_path(const String &in_path, bool in_take_over = false) override;

	ImageTexture3D();
	~ImageTexture3D();
};

class Texture2DArray : public ImageTextureLayered {
	ORBLIT_CLASS(Texture2DArray, ImageTextureLayered)

protected:
	static void register_members();

public:
	Texture2DArray() :
			ImageTextureLayered(LAYERED_TYPE_2D_ARRAY) {}

	virtual Ref<Resource> create_placeholder() const;
};

class Cubemap : public ImageTextureLayered {
	ORBLIT_CLASS(Cubemap, ImageTextureLayered);

protected:
	static void register_members();

public:
	Cubemap() :
			ImageTextureLayered(LAYERED_TYPE_CUBEMAP) {}

	virtual Ref<Resource> create_placeholder() const;
};

class CubemapArray : public ImageTextureLayered {
	ORBLIT_CLASS(CubemapArray, ImageTextureLayered);

protected:
	static void register_members();

public:
	CubemapArray() :
			ImageTextureLayered(LAYERED_TYPE_CUBEMAP_ARRAY) {}

	virtual Ref<Resource> create_placeholder() const;
};
