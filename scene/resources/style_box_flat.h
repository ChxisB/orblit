/**************************************************************************/
/*  style_box_flat.h                                                      */

#pragma once

#include "scene/resources/style_box.h"

class StyleBoxFlatMesh;

class StyleBoxFlat : public StyleBox {
	ORBLIT_CLASS(StyleBoxFlat, StyleBox);

	Color bg_color = Color(0.6, 0.6, 0.6);
	Color shadow_color = Color(0, 0, 0, 0.6);
	Color border_color = Color(0.8, 0.8, 0.8);

	real_t border_width[4] = {};
	real_t expand_margin[4] = {};
	real_t corner_radius[4] = {};

	bool draw_center = true;
	bool blend_border = false;
	Vector2 skew;
	bool anti_aliased = true;

	int corner_detail = 8;
	int shadow_size = 0;
	Point2 shadow_offset;
	real_t aa_size = 1;

	// The rects and radii one draw works with.
	struct Layout {
		Rect2 style_rect; // The given rect plus the expand margins.
		Rect2 frame; // The style rect, pulled in where an outer edge fades.
		Rect2 infill; // Inside the border.
		real_t radius[4] = { 1000000, 1000000, 1000000, 1000000 };
		real_t feather = 0; // Width of the anti-aliasing fade, 0 when off.
	};

	bool _has_border() const;
	real_t _get_feather() const;
	Color _get_color_inside_border() const;
	Layout _lay_out(const Rect2 &in_style_rect) const;
	void _add_shadow(StyleBoxFlatMesh &r_mesh, const Rect2 &in_style_rect) const;
	void _add_hard_body(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const;
	void _add_soft_body(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const;
	void _add_soft_center(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const;
	void _add_soft_border(StyleBoxFlatMesh &r_mesh, const Layout &in_layout) const;

protected:
	virtual float get_style_margin(Side in_side) const override;
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_bg_color(const Color &in_color);
	Color get_bg_color() const;

	void set_border_color(const Color &in_color);
	Color get_border_color() const;

	void set_border_width_all(int in_size_arg);
	int get_border_width_min() const;

	void set_border_width(Side in_side, int in_width_arg);
	int get_border_width(Side in_side) const;

	void set_border_blend(bool in_blend);
	bool get_border_blend() const;

	void set_corner_radius_all(int radius);
	void set_corner_radius_individual(const int radius_top_left, const int radius_top_right, const int radius_bottom_right, const int radius_bottom_left);
	void set_corner_radius(Corner in_corner, const int radius);
	int get_corner_radius(Corner in_corner) const;

	void set_corner_detail(const int &in_corner_detail);
	int get_corner_detail() const;

	void set_expand_margin(Side in_expand_side, float in_size_arg);
	void set_expand_margin_all(float in_expand_margin_size);
	void set_expand_margin_individual(float in_left_arg, float in_top, float in_right_arg, float in_bottom);
	float get_expand_margin(Side in_expand_side) const;

	void set_draw_center(bool in_enabled);
	bool is_draw_center_enabled() const;

	void set_skew(Vector2 in_skew);
	Vector2 get_skew() const;

	void set_shadow_color(const Color &in_color);
	Color get_shadow_color() const;

	void set_shadow_size(const int &in_size_arg);
	int get_shadow_size() const;

	void set_shadow_offset(const Point2 &in_offset_arg);
	Point2 get_shadow_offset() const;

	void set_anti_aliased(const bool &in_anti_aliased);
	bool is_anti_aliased() const;
	void set_aa_size(const real_t in_aa_size);
	real_t get_aa_size() const;

	virtual Rect2 get_draw_rect(const Rect2 &in_rect_arg) const override;
	virtual void draw(RID in_canvas_item, const Rect2 &in_rect_arg) const override;
};
