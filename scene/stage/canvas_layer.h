/**************************************************************************/
/*  canvas_layer.h                                                        */

#pragma once

#include "scene/stage/entity.h"

class Viewport;

class CanvasLayer : public Entity {
	ORBLIT_CLASS(CanvasLayer, Entity);

	mutable bool locrotscale_dirty = false;
	mutable Vector2 ofs;
	mutable Size2 scale = Vector2(1, 1);
	mutable real_t rot = 0.0;
	int layer = 1;
	Transform2D transform;
	RID canvas;

	ObjectID custom_viewport_id; // to check validity
	Viewport *custom_viewport = nullptr;

	RID viewport;
	Viewport *vp = nullptr;

	int sort_index = 0;
	bool visible = true;

	bool follow_viewport = false;
	float follow_viewport_scale = 1.0;

	void _update_xform();
	void _update_locrotscale() const;
	void _update_follow_viewport(bool in_force_exit = false);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void update_draw_order();

	void set_layer(int in_xform);
	int get_layer() const;

	void set_visible(bool in_visible);
	bool is_visible() const;
	void show();
	void hide();

	void set_transform(const Transform2D &in_xform);
	Transform2D get_transform() const;
	Transform2D get_final_transform() const;

	void set_offset(const Vector2 &in_offset_arg);
	Vector2 get_offset() const;

	void set_rotation(real_t in_radians);
	real_t get_rotation() const;

	void set_scale(const Size2 &in_scale);
	Size2 get_scale() const;

	Size2 get_viewport_size() const;

	RID get_viewport() const;

	void set_custom_viewport(Entity *in_viewport);
	Entity *get_custom_viewport() const;

	void reset_sort_index();
	int get_sort_index();

	void set_follow_viewport(bool in_enable);
	bool is_following_viewport() const;

	void set_follow_viewport_scale(float in_ratio);
	float get_follow_viewport_scale() const;

	RID get_canvas() const;

	CanvasLayer();
	~CanvasLayer();
};
