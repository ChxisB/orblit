/**************************************************************************/
/*  style_box_texture.h                                                   */

#pragma once

#include "scene/resources/style_box.h"
#include "scene/resources/texture.h"

class StyleBoxTexture : public StyleBox {
	ORBLIT_CLASS(StyleBoxTexture, StyleBox);

public:
	enum AxisStretchMode {
		AXIS_STRETCH_MODE_STRETCH,
		AXIS_STRETCH_MODE_TILE,
		AXIS_STRETCH_MODE_TILE_FIT,
	};

private:
	float expand_margin[4] = {};
	float texture_margin[4] = {};
	Rect2 region_rect;
	Ref<Texture2D> texture;
	bool draw_center = true;
	Color modulate = Color(1, 1, 1, 1);
	AxisStretchMode axis_h = AXIS_STRETCH_MODE_STRETCH;
	AxisStretchMode axis_v = AXIS_STRETCH_MODE_STRETCH;

protected:
	virtual float get_style_margin(Side in_side) const override;
	static void register_members();

public:
	void set_texture(Ref<Texture2D> in_texture);
	Ref<Texture2D> get_texture() const;

	void set_texture_margin(Side in_side, float in_size_arg);
	void set_texture_margin_all(float in_size_arg);
	void set_texture_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom);
	float get_texture_margin(Side in_side) const;

	void set_expand_margin(Side in_expand_side, float in_size_arg);
	void set_expand_margin_all(float in_expand_margin_size);
	void set_expand_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom);
	float get_expand_margin(Side in_expand_side) const;

	void set_region_rect(const Rect2 &in_region_rect);
	Rect2 get_region_rect() const;

	void set_draw_center(bool in_enabled);
	bool is_draw_center_enabled() const;

	void set_h_axis_stretch_mode(AxisStretchMode in_mode);
	AxisStretchMode get_h_axis_stretch_mode() const;

	void set_v_axis_stretch_mode(AxisStretchMode in_mode);
	AxisStretchMode get_v_axis_stretch_mode() const;

	void set_modulate(const Color &in_modulate);
	Color get_modulate() const;

	virtual Rect2 get_draw_rect(const Rect2 &in_rect_arg) const override;
	virtual void draw(RID in_canvas_item, const Rect2 &in_rect_arg) const override;
};

DECLARE_VARIANT_ENUM(StyleBoxTexture::AxisStretchMode)
