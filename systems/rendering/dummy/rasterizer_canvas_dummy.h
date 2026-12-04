/**************************************************************************/
/*  rasterizer_canvas_dummy.h                                             */

#pragma once

#include "systems/rendering/renderer_canvas_render.h"

class RasterizerCanvasDummy : public RendererCanvasRender {
public:
	PolygonID request_polygon(const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), const Vector<int> &in_bones = Vector<int>(), const Vector<float> &in_weights = Vector<float>(), int in_count = -1) override { return 0; }
	void free_polygon(PolygonID in_polygon) override {}

	void canvas_render_items(RID in_to_render_target, Item *in_item_list, const Color &in_modulate, Light *in_light_list, Light *in_directional_list, const Transform2D &in_canvas_transform, RenderingSystemEnums::CanvasItemTextureFilter in_default_filter, RenderingSystemEnums::CanvasItemTextureRepeat in_default_repeat, bool in_snap_2d_vertices_to_pixel, bool &out_sdf_used, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) override {}

	RID light_create() override { return RID(); }
	void light_set_texture(RID in_rid, RID in_texture) override {}
	void light_set_use_shadow(RID in_rid, bool in_enable) override {}
	void light_update_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_near, float in_far, LightOccluderInstance *in_occluders, const Rect2 &in_light_rect) override {}
	void light_update_directional_shadow(RID in_rid, int in_shadow_index, const Transform2D &in_light_xform, int in_light_mask, float in_cull_distance, const Rect2 &in_clip_rect, LightOccluderInstance *in_occluders) override {}

	void render_sdf(RID in_render_target, LightOccluderInstance *in_occluders) override {}
	RID occluder_polygon_create() override { return RID(); }
	void occluder_polygon_set_shape(RID in_occluder, const Vector<Vector2> &in_points_arg, bool in_closed) override {}
	void occluder_polygon_set_cull_mode(RID in_occluder, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode) override {}
	void set_shadow_texture_size(int in_size_arg) override {}

	bool free(RID in_rid) override { return true; }
	void update() override {}

	virtual void set_debug_redraw(bool in_enabled, double in_time, const Color &in_color) override {}
	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) override { return 0; }

	RasterizerCanvasDummy() {}
	~RasterizerCanvasDummy() {}
};
