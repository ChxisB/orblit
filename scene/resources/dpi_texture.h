/**************************************************************************/
/*  dpi_texture.h                                                         */

#pragma once

#include "scene/resources/texture.h"

class BitMap;

class DPITexture : public Texture2D {
	ORBLIT_CLASS(DPITexture, Texture2D);
	RES_BASE_EXTENSION("dpitex");

	String source;
	float base_scale = 1.0;
	float saturation = 1.0;
	Dictionary color_map;
	Size2 size_override;
	bool fix_alpha_border = false;
	bool premult_alpha = false;

	struct ScalingLevel {
		HashSet<DPITexture *> textures;
		int32_t refcount = 1;
	};
	static Mutex mutex;
	static HashMap<double, ScalingLevel> scaling_levels;

	mutable RID base_texture;
	mutable HashMap<double, RID> texture_cache;
	mutable Ref<BitMap> alpha_cache;
	mutable HashMap<Color, Color> cmap;
	mutable Size2 base_size;
	mutable Size2 size;

	void _remove_scale(double in_scale);
	RID _ensure_scale(double in_scale) const;
	RID _load_at_scale(double in_scale, bool in_set_size) const;
	void _update_texture();
	void _clear();

protected:
	static void register_members();

public:
	static Ref<DPITexture> create_from_string(const String &in_source, float in_scale = 1.0, float in_saturation = 1.0, const Dictionary &in_color_map = Dictionary());

	void set_source(const String &in_source);
	String get_source() const;

	void set_fix_alpha_border(bool in_enabled);
	bool get_fix_alpha_border() const;

	void set_premult_alpha(bool in_enabled);
	bool get_premult_alpha() const;

	void set_base_scale(float in_scale);
	float get_base_scale() const;

	void set_color_map(const Dictionary &in_color_map);
	Dictionary get_color_map() const;

	void set_saturation(float in_saturation);
	float get_saturation() const;

	Ref<Image> get_image() const override;

	int get_width() const override;
	int get_height() const override;

	virtual RID get_rid() const override;

	bool has_alpha() const override;
	virtual RID get_scaled_rid() const override;
	virtual void draw(RID in_canvas_item, const Point2 &in_pos_arg, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect(RID in_canvas_item, const Rect2 &in_rect_arg, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) const override;
	virtual void draw_rect_region(RID in_canvas_item, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = true) const override;

	void set_size_override(const Size2i &in_size_arg);
	bool is_pixel_opaque(int in_x_arg, int in_y_arg) const override;

	static void reference_scaling_level(double in_scale);
	static void unreference_scaling_level(double in_scale);

	~DPITexture();
};
