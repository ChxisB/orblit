/**************************************************************************/
/*  atlas_texture.h                                                       */

#pragma once

#include "scene/resources/texture.h"

class AtlasTexture : public Texture2D {
	ORBLIT_CLASS(AtlasTexture, Texture2D);
	RES_BASE_EXTENSION("atlastex");

	Rect2 _get_region_rect() const;

protected:
	Ref<Texture2D> atlas;
	Rect2 region; // Only for property value.
	Rect2 rounded_region; // Region with rounded size (image size is always integer).
	Rect2 margin;
	bool filter_clip = false;

	static void register_members();

public:
	virtual int get_width() const override;
	virtual int get_height() const override;
	virtual RID get_rid() const override;

	virtual bool has_alpha() const override;

	void set_atlas(const Ref<Texture2D> &in_atlas);
	Ref<Texture2D> get_atlas() const;

	void set_region(const Rect2 &in_region_arg);
	Rect2 get_region() const;

	void set_margin(const Rect2 &in_margin);
	Rect2 get_margin() const;

	void set_filter_clip(const bool in_enable);
	bool has_filter_clip() const;

	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;
	virtual bool get_rect_region(const Rect2 &in_rect_arg, const Rect2 &in_src_rect, Rect2 &out_rect_arg, Rect2 &out_src_rect) const override;

	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	virtual Ref<Image> get_image() const override;
};
