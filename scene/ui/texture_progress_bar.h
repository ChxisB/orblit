/**************************************************************************/
/*  texture_progress_bar.h                                                */

#pragma once

#include "scene/ui/range.h"

class TextureProgressBar : public Range {
	ORBLIT_CLASS(TextureProgressBar, Range);

	Ref<Texture2D> under;
	Ref<Texture2D> progress;
	Ref<Texture2D> over;

protected:
	static void register_members();
	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

public:
	enum FillMode {
		FILL_LEFT_TO_RIGHT = 0,
		FILL_RIGHT_TO_LEFT,
		FILL_TOP_TO_BOTTOM,
		FILL_BOTTOM_TO_TOP,
		FILL_CLOCKWISE,
		FILL_COUNTER_CLOCKWISE,
		FILL_BILINEAR_LEFT_AND_RIGHT,
		FILL_BILINEAR_TOP_AND_BOTTOM,
		FILL_CLOCKWISE_AND_COUNTER_CLOCKWISE,
		FILL_MODE_MAX,
	};

	void set_fill_mode(int in_fill);
	int get_fill_mode();

	void set_progress_offset(Point2 in_offset_arg);
	Point2 get_progress_offset() const;

	void set_radial_initial_angle(float in_angle);
	float get_radial_initial_angle();

	void set_fill_degrees(float in_angle);
	float get_fill_degrees();

	void set_radial_center_offset(const Point2 &in_off);
	Point2 get_radial_center_offset();

	void set_under_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_under_texture() const;

	void set_progress_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_progress_texture() const;

	void set_over_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_over_texture() const;

	void set_stretch_margin(Side in_side, int in_size_arg);
	int get_stretch_margin(Side in_side) const;

	void set_nine_patch_stretch(bool in_stretch);
	bool get_nine_patch_stretch() const;

	void set_tint_under(const Color &in_tint);
	Color get_tint_under() const;

	void set_tint_progress(const Color &in_tint);
	Color get_tint_progress() const;

	void set_tint_over(const Color &in_tint);
	Color get_tint_over() const;

	Size2 get_minimum_size() const override;

	TextureProgressBar();

private:
	FillMode mode = FILL_LEFT_TO_RIGHT;
	Point2 progress_offset;
	float rad_init_angle = 0.0;
	float rad_max_degrees = 360.0;
	Point2 rad_center_off;
	bool nine_patch_stretch = false;
	int stretch_margin[4] = {};
	Color tint_under = Color(1, 1, 1);
	Color tint_progress = Color(1, 1, 1);
	Color tint_over = Color(1, 1, 1);

	void _set_texture(Ref<Texture2D> *in_destination, const Ref<Texture2D> &in_texture);
	void _texture_changed();
	Point2 unit_val_to_uv(float val);
	Point2 get_relative_center();
	void draw_nine_patch_stretched(const Ref<Texture2D> &in_texture, FillMode in_mode, double in_ratio, const Color &in_modulate);
};

DECLARE_VARIANT_ENUM(TextureProgressBar::FillMode);
