/**************************************************************************/
/*  sprite_planar.h                                                           */

#pragma once

#include "scene/planar/entity_planar.h"
#include "scene/resources/texture.h"

class Sprite2D : public Entity2D {
	ORBLIT_CLASS(Sprite2D, Entity2D);

	Ref<Texture2D> texture;

#ifdef DEBUG_ENABLED
	bool dragging_to_resize_rect = false;
#endif // DEBUG_ENABLED

	bool centered = true;
	Point2 offset;

	bool hflip = false;
	bool vflip = false;
	bool region_enabled = false;
	Rect2 region_rect;
	bool region_filter_clip_enabled = false;

	int frame = 0;

	int vframes = 1;
	int hframes = 1;

	void _get_rects(Rect2 &out_src_rect, Rect2 &out_dst_rect, bool &out_filter_clip_enabled) const;
	Point2 _get_rect_offset(const Size2i &in_size_arg) const;

	void _texture_changed();
	void _emit_region_rect_enabled();

protected:
	void _notification(int in_what);

	static void register_members();

	void _validate_property(PropertyInfo &in_property) const;

public:
#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_pivot(const Point2 &in_pivot) override;
	virtual Point2 _edit_get_pivot() const override;
	virtual bool _edit_use_pivot() const override;

	virtual void _edit_set_rect(const Rect2 &in_rect_arg) override;

	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const override;

	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

#ifdef TOOLS_ENABLED
	void _editor_set_dragging_to_resize_rect(bool in_dragging_to_resize_rect);
	bool _editor_is_dragging_to_resiz_rect() const;
#endif

	bool is_pixel_opaque(const Point2 &in_point) const;
	bool is_editor_region_rect_draggable() const;

	void set_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture() const;

	void set_centered(bool in_center);
	bool is_centered() const;

	void set_offset(const Point2 &in_offset_arg);
	Point2 get_offset() const;

	void set_flip_h(bool in_flip);
	bool is_flipped_h() const;

	void set_flip_v(bool in_flip);
	bool is_flipped_v() const;

	void set_region_enabled(bool in_enabled);
	bool is_region_enabled() const;

	void set_region_filter_clip_enabled(bool in_enabled);
	bool is_region_filter_clip_enabled() const;

	void set_region_rect(const Rect2 &in_region_rect);
	Rect2 get_region_rect() const;

	void set_frame(int in_frame_arg);
	int get_frame() const;

	void set_frame_coords(const Vector2i &in_coord);
	Vector2i get_frame_coords() const;

	void set_vframes(int in_amount);
	int get_vframes() const;

	void set_hframes(int in_amount);
	int get_hframes() const;

	Rect2 get_rect() const;
	virtual Rect2 get_anchorable_rect() const override;

	Sprite2D();
};
