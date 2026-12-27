/**************************************************************************/
/*  renderer_viewport.h                                                   */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/display/display_system_enums.h"
#include "systems/rendering/dynamic_resolution.h"
#include "systems/rendering/renderer_scene_render.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/storage/render_scene_buffers.h"

class RendererViewport {
public:
	struct CanvasBase {
	};

	struct Viewport {
		RID self;
		RID parent;

		// use xr interface to override camera positioning and projection matrices and control output
		bool use_xr = false;

		Size2i internal_size;
		Size2i size;
		uint32_t view_count;
		RID camera;
		RID scenario;

		RenderingSystemEnums::ViewportScaling3DMode scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
		float scaling_3d_scale = 1.0;
		float fsr_sharpness = 0.2f;
		float texture_mipmap_bias = 0.0f;
		RenderingSystemEnums::ViewportAnisotropicFiltering anisotropic_filtering_level = RenderingSystemEnums::VIEWPORT_ANISOTROPY_4X;
		bool fsr_enabled = false;
		// Dynamic resolution is off while the budget is zero.
		DynamicResolution dynamic_resolution;
		double dynamic_budget_ms = 0.0;
		double dynamic_refresh_fps = 0.0;
		float dynamic_min_scale = 0.5;
		uint64_t previous_begin_cpu = 0;
		uint64_t drawn_frame = 0;
		uint64_t previous_drawn_frame = 0;
		uint32_t jitter_phase_count = 0;
		RenderingSystemEnums::ViewportUpdateMode update_mode = RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE;
		RID render_target;
		RID render_target_texture;
		Ref<RenderSceneBuffers> render_buffers;

		RenderingSystemEnums::ViewportMSAA msaa_2d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
		RenderingSystemEnums::ViewportMSAA msaa_3d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
		RenderingSystemEnums::ViewportScreenSpaceAA screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
		bool use_taa = false;
		bool use_debanding = false;
		bool force_motion_vectors = false;

		RendererSceneRender::CameraData prev_camera_data;
		uint64_t prev_camera_data_frame = 0;

		bool use_occlusion_culling = false;
		bool occlusion_buffer_dirty = false;

		DisplaySystemEnums::WindowID viewport_to_screen = DisplaySystemEnums::INVALID_WINDOW_ID;
		Rect2 viewport_to_screen_rect;
		bool viewport_render_direct_to_screen = false;

		bool disable_planar = false;
		RenderingSystemEnums::ViewportEnvironmentMode disable_environment = RenderingSystemEnums::VIEWPORT_ENVIRONMENT_INHERIT;
		bool disable_spatial = false;
		bool measure_render_time = false;

		bool snap_2d_transforms_to_pixel = false;
		bool snap_2d_vertices_to_pixel = false;

		uint64_t time_cpu_begin;
		uint64_t time_cpu_end;

		uint64_t time_gpu_begin;
		uint64_t time_gpu_end;

		RID shadow_atlas;
		int shadow_atlas_size = 2048;
		bool shadow_atlas_16_bits = true;

		bool sdf_active = false;

		float mesh_lod_threshold = 1.0;

		uint64_t last_pass = 0;

		RenderingSystemEnums::ViewportDebugDraw debug_draw = RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLED;

		RenderingSystemEnums::ViewportClearMode clear_mode = RenderingSystemEnums::VIEWPORT_CLEAR_ALWAYS;

		RenderingSystemEnums::CanvasItemTextureFilter texture_filter = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_LINEAR;
		RenderingSystemEnums::CanvasItemTextureRepeat texture_repeat = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED;

		bool transparent_bg = false;
		bool use_hdr_2d = false;
		float window_output_max_value = 1.0;

		uint32_t canvas_cull_mask = 0xffffffff;

		struct CanvasKey {
			int64_t stacking;
			RID canvas;
			bool operator<(const CanvasKey &in_canvas) const {
				if (stacking == in_canvas.stacking) {
					return canvas < in_canvas.canvas;
				}
				return stacking < in_canvas.stacking;
			}
			CanvasKey() {
				stacking = 0;
			}
			CanvasKey(const RID &in_canvas, int in_layer, int in_sublayer) {
				canvas = in_canvas;
				int64_t sign = in_layer < 0 ? -1 : 1;
				stacking = sign * (((int64_t)Math::abs(in_layer)) << 32) + in_sublayer;
			}
			int get_layer() const { return stacking >> 32; }
		};

		struct CanvasData {
			CanvasBase *canvas = nullptr;
			Transform2D transform;
			int layer;
			int sublayer;
		};

		Transform2D global_transform;

		HashMap<RID, CanvasData> canvas_map;

		RenderingSystemTypes::RenderInfo render_info;

		Viewport() {
			view_count = 1;
			update_mode = RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE;
			clear_mode = RenderingSystemEnums::VIEWPORT_CLEAR_ALWAYS;
			transparent_bg = false;
			use_hdr_2d = false;
			window_output_max_value = 1.0;

			viewport_to_screen = DisplaySystemEnums::INVALID_WINDOW_ID;
			shadow_atlas_size = 0;
			measure_render_time = false;

			debug_draw = RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLED;
			screen_space_aa = RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED;
			use_debanding = false;
			use_occlusion_culling = false;
			occlusion_buffer_dirty = true;

			snap_2d_transforms_to_pixel = false;
			snap_2d_vertices_to_pixel = false;

			use_xr = false;
			sdf_active = false;

			time_cpu_begin = 0;
			time_cpu_end = 0;

			time_gpu_begin = 0;
			time_gpu_end = 0;
		}
	};

	HashMap<String, RID> timestamp_vp_map;

	uint64_t draw_viewports_pass = 0;

	mutable RID_Owner<Viewport, true> viewport_owner;

	Vector<Viewport *> active_viewports;
	Vector<Viewport *> sorted_active_viewports;
	bool sorted_active_viewports_dirty = false;

	int total_objects_drawn = 0;
	int total_vertices_drawn = 0;
	int total_draw_calls_used = 0;

	int num_viewports_with_motion_vectors = 0;

private:
	Vector<Viewport *> _sort_active_viewports();
	void _viewport_set_size(Viewport *in_viewport, int in_width_arg, int in_height_arg, uint32_t in_view_count);
	bool _viewport_requires_motion_vectors(Viewport *in_viewport);
	void _viewport_set_force_motion_vectors(Viewport *in_viewport, bool in_force_motion_vectors);
	void _adjust_dynamic_resolution(Viewport *out_viewport, double in_viewports_ms);
	void _configure_3d_render_buffers(Viewport *in_viewport);
	void _draw_3d(Viewport *in_viewport);
	void _draw_viewport(Viewport *in_viewport);
	DisplaySystemEnums::WindowID _get_containing_window(Viewport *in_viewport);

	int occlusion_rays_per_thread = 512;

	void _resize_occlusion_culling_buffer(const Size2i &in_size_arg);

public:
	RID viewport_allocate();
	void viewport_initialize(RID in_rid);

#ifndef XR_DISABLED
	void viewport_set_use_xr(RID in_viewport, bool in_use_xr);
#endif // XR_DISABLED

	void viewport_set_size(RID in_viewport, int in_width_arg, int in_height_arg, int in_view_count = 1);

	void viewport_attach_to_screen(RID in_viewport, const Rect2 &in_rect_arg = Rect2(), DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID);
	void viewport_set_render_direct_to_screen(RID in_viewport, bool in_enable);

	void viewport_set_active(RID in_viewport, bool in_active);
	void viewport_set_parent_viewport(RID in_viewport, RID in_parent_viewport);

	void viewport_set_scaling_3d_mode(RID in_viewport, RenderingSystemEnums::ViewportScaling3DMode in_mode);
	void viewport_set_scaling_3d_scale(RID in_viewport, float in_scaling_3d_scale);
	void viewport_set_dynamic_resolution(RID in_viewport, int in_target_fps, float in_min_scale);
	// Call once every timestamp of a frame has been handled.
	void adjust_dynamic_resolutions(uint64_t in_frame);
	void viewport_set_fsr_sharpness(RID in_viewport, float in_sharpness);
	void viewport_set_texture_mipmap_bias(RID in_viewport, float in_mipmap_bias);
	void viewport_set_anisotropic_filtering_level(RID in_viewport, RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level);

	void viewport_set_update_mode(RID in_viewport, RenderingSystemEnums::ViewportUpdateMode in_mode);
	RenderingSystemEnums::ViewportUpdateMode viewport_get_update_mode(RID in_viewport) const;
	void viewport_set_vflip(RID in_viewport, bool in_enable);

	void viewport_set_clear_mode(RID in_viewport, RenderingSystemEnums::ViewportClearMode in_clear_mode);

	RID viewport_get_render_target(RID in_viewport) const;
	RID viewport_get_texture(RID in_viewport) const;
	RID viewport_get_occluder_debug_texture(RID in_viewport) const;

	void viewport_set_prev_camera_data(RID in_viewport, const RendererSceneRender::CameraData *in_camera_data);
	const RendererSceneRender::CameraData *viewport_get_prev_camera_data(RID in_viewport);

	void viewport_set_disable_planar(RID in_viewport, bool in_disable);
	void viewport_set_environment_mode(RID in_viewport, RenderingSystemEnums::ViewportEnvironmentMode in_mode);
	void viewport_set_disable_spatial(RID in_viewport, bool in_disable);

	bool viewport_is_environment_disabled(Viewport *viewport);

	void viewport_attach_camera(RID in_viewport, RID in_camera);
	void viewport_set_scenario(RID in_viewport, RID in_scenario);
	void viewport_attach_canvas(RID in_viewport, RID in_canvas);
	void viewport_remove_canvas(RID in_viewport, RID in_canvas);
	void viewport_set_canvas_transform(RID in_viewport, RID in_canvas, const Transform2D &in_offset_arg);
	void viewport_set_transparent_background(RID in_viewport, bool in_enabled);
	void viewport_set_use_hdr_2d(RID in_viewport, bool in_use_hdr_2d);

	bool viewport_is_using_hdr_2d(RID in_viewport) const;

	void viewport_set_global_canvas_transform(RID in_viewport, const Transform2D &in_transform);
	void viewport_set_canvas_stacking(RID in_viewport, RID in_canvas, int in_layer, int in_sublayer);

	void viewport_set_canvas_cull_mask(RID in_viewport, uint32_t in_canvas_cull_mask);

	void viewport_set_positional_shadow_atlas_size(RID in_viewport, int in_size_arg, bool in_16_bits = true);
	void viewport_set_positional_shadow_atlas_quadrant_subdivision(RID in_viewport, int in_quadrant, int in_subdiv);

	void viewport_set_msaa_2d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa);
	void viewport_set_msaa_3d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa);
	void viewport_set_screen_space_aa(RID in_viewport, RenderingSystemEnums::ViewportScreenSpaceAA in_mode);
	void viewport_set_use_taa(RID in_viewport, bool in_use_taa);
	void viewport_set_use_debanding(RID in_viewport, bool in_use_debanding);
	void viewport_set_force_motion_vectors(RID in_viewport, bool in_force_motion_vectors);
	void viewport_set_use_occlusion_culling(RID in_viewport, bool in_use_occlusion_culling);
	void viewport_set_occlusion_rays_per_thread(int in_rays_per_thread);
	void viewport_set_occlusion_culling_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality);
	void viewport_set_mesh_lod_threshold(RID in_viewport, float in_pixels);

	virtual int viewport_get_render_info(RID in_viewport, RenderingSystemEnums::ViewportRenderInfoType in_type_arg, RenderingSystemEnums::ViewportRenderInfo in_info);
	virtual void viewport_set_debug_draw(RID in_viewport, RenderingSystemEnums::ViewportDebugDraw in_draw);

	void viewport_set_measure_render_time(RID in_viewport, bool in_enable);
	float viewport_get_measured_render_time_cpu(RID in_viewport) const;
	float viewport_get_measured_render_time_gpu(RID in_viewport) const;

	void viewport_set_snap_2d_transforms_to_pixel(RID in_viewport, bool in_enabled);
	void viewport_set_snap_2d_vertices_to_pixel(RID in_viewport, bool in_enabled);

	void viewport_set_default_canvas_item_texture_filter(RID in_viewport, RenderingSystemEnums::CanvasItemTextureFilter in_filter);
	void viewport_set_default_canvas_item_texture_repeat(RID in_viewport, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat);

	void viewport_set_sdf_oversize_and_scale(RID in_viewport, RenderingSystemEnums::ViewportSDFOversize in_over_size, RenderingSystemEnums::ViewportSDFScale in_scale);

	virtual RID viewport_find_from_screen_attachment(DisplaySystemEnums::WindowID in_id_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const;

	void viewport_set_vrs_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSMode in_mode);
	void viewport_set_vrs_update_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSUpdateMode in_mode);
	void viewport_set_vrs_texture(RID in_viewport, RID in_texture);

	void handle_timestamp(String in_timestamp, uint64_t in_cpu_time, uint64_t in_gpu_time);

	void draw_viewports(bool in_swap_buffers);

	bool free(RID in_rid);

	int get_total_objects_drawn() const;
	int get_total_primitives_drawn() const;
	int get_total_draw_calls_used() const;
	int get_num_viewports_with_motion_vectors() const;

	// Workaround for setting this on thread.
	void call_set_vsync_mode(DisplaySystemEnums::VSyncMode in_mode, DisplaySystemEnums::WindowID in_window_arg);

	RendererViewport();
	virtual ~RendererViewport() {}
};
