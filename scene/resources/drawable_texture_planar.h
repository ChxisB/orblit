/**************************************************************************/
/*  drawable_texture_planar.h                                                 */

#pragma once

#include "scene/resources/texture.h"

class Material;

class DrawableTexture2D : public Texture2D {
	ORBLIT_CLASS(DrawableTexture2D, Texture2D);
	RES_BASE_EXTENSION("tex");

public:
	enum DrawableFormat {
		DRAWABLE_FORMAT_RGBA8,
		DRAWABLE_FORMAT_RGBA8_SRGB,
		DRAWABLE_FORMAT_RGBAH,
		DRAWABLE_FORMAT_RGBAF,
	};

private:
	mutable RID texture;
	int width = 64;
	int height = 64;
	bool mipmaps = false;
	DrawableFormat format = DRAWABLE_FORMAT_RGBA8;

	Color base_color = Color(1, 1, 1, 1);

	RID default_material;

	void _initialize();

protected:
	static void register_members();

public:
	int get_width() const override;
	int get_height() const override;

	void set_drawable_format(DrawableFormat in_format_arg);
	DrawableFormat get_drawable_format() const;
	void set_use_mipmaps(bool in_mipmaps);
	bool get_use_mipmaps() const;

	virtual Image::Format get_format() const override;
	virtual RID get_rid() const override;

	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	void setup(int in_width_arg, int in_height_arg, DrawableFormat in_format_arg, const Color &in_modulate = Color(1, 1, 1, 1), bool in_use_mipmaps = false);

	void blit_rect(const Rect2i in_rect_arg, const Ref<Texture2D> &in_source, const Color &in_modulate = Color(1, 1, 1, 1), int in_mipmap = 0, const Ref<Material> &in_material = Ref<Material>());
	void blit_rect_multi(const Rect2i in_rect_arg, const TypedArray<Texture2D> &in_sources, const TypedArray<DrawableTexture2D> &in_extra_targets, const Color &in_modulate = Color(1, 1, 1, 1), int in_mipmap = 0, const Ref<Material> &in_material = Ref<Material>());

	virtual Ref<Image> get_image() const override;

	void generate_mipmaps();

	DrawableTexture2D();
	~DrawableTexture2D();
};

DECLARE_VARIANT_ENUM(DrawableTexture2D::DrawableFormat)
