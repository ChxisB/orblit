/**************************************************************************/
/*  renderer_viewport.cpp                                                 */

#include "renderer_viewport.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/math/transform_interpolator.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/profiling/profiling.h"
#include "systems/display/display_system.h"
#include "systems/rendering/renderer_canvas_cull.h"
#include "systems/rendering/renderer_compositor.h"
#include "systems/rendering/renderer_scene_occlusion_cull.h"
#include "systems/rendering/rendering_device.h"
#include "systems/rendering/rendering_method.h"
#include "systems/rendering/rendering_system_globals.h"
#include "systems/rendering/storage/texture_storage.h"

#ifndef XR_DISABLED
#include "systems/xr/xr_interface.h"
#include "systems/xr/xr_system.h"
#endif // XR_DISABLED

static Transform2D _canvas_get_transform(RendererViewport::Viewport *in_viewport, RendererCanvasCull::Canvas *in_canvas, RendererViewport::Viewport::CanvasData *in_canvas_data, const Vector2 &in_vp_size) {
	Transform2D xf = in_viewport->global_transform;

	Vector2 pixel_snap_offset;
	if (in_viewport->snap_2d_transforms_to_pixel) {
		// We use `floor(p + 0.5)` to snap canvas items, but `ceil(p - 0.5)`
		// to snap viewport transform because the viewport transform is inverse
		// to the camera transform. Also, if the viewport size is not divisible
		// by 2, the center point is offset by 0.5 px and we need to add 0.5
		// before rounding to cancel it out.
		pixel_snap_offset.x = (in_viewport->size.width % 2) ? 0.0 : -0.5;
		pixel_snap_offset.y = (in_viewport->size.height % 2) ? 0.0 : -0.5;
	}

	float scale = 1.0;
	if (in_viewport->canvas_map.has(in_canvas->parent)) {
		Transform2D c_xform = in_viewport->canvas_map[in_canvas->parent].transform;
		if (in_viewport->snap_2d_transforms_to_pixel) {
			c_xform.columns[2] = (c_xform.columns[2] * in_canvas->parent_scale + pixel_snap_offset).ceil() / in_canvas->parent_scale;
		}
		xf = xf * c_xform;
		scale = in_canvas->parent_scale;
	}

	Transform2D c_xform = in_canvas_data->transform;
	if (in_viewport->snap_2d_transforms_to_pixel) {
		c_xform.columns[2] = (c_xform.columns[2] + pixel_snap_offset).ceil();
	}
	xf = xf * c_xform;

	if (scale != 1.0 && !RSG::canvas->disable_scale) {
		Vector2 pivot = in_vp_size * 0.5;
		Transform2D xfpivot;
		xfpivot.set_origin(pivot);
		Transform2D xfscale;
		xfscale.scale(Vector2(scale, scale));

		xf = xfpivot.affine_inverse() * xf;
		xf = xfscale * xf;
		xf = xfpivot * xf;
	}

	return xf;
}

Vector<RendererViewport::Viewport *> RendererViewport::_sort_active_viewports() {
	// We need to sort the viewports in a "topological order", children first and
	// parents last. We also need to keep sibling viewports in the original order
	// from top to bottom.

	Vector<Viewport *> result;
	List<Viewport *> nodes;

	for (int i = active_viewports.size() - 1; i >= 0; --i) {
		Viewport *viewport = active_viewports[i];
		if (viewport->parent.is_valid()) {
			continue;
		}

		nodes.push_back(viewport);
		result.insert(0, viewport);
	}

	while (!nodes.is_empty()) {
		const Viewport *node = nodes.front()->get();
		nodes.pop_front();

		for (int i = active_viewports.size() - 1; i >= 0; --i) {
			Viewport *child = active_viewports[i];
			if (child->parent != node->self) {
				continue;
			}

			if (!nodes.find(child)) {
				nodes.push_back(child);
				result.insert(0, child);
			}
		}
	}

	return result;
}

void RendererViewport::_configure_3d_render_buffers(Viewport *in_viewport) {
	if (in_viewport->render_buffers.is_valid()) {
		if (in_viewport->size.width == 0 || in_viewport->size.height == 0) {
			in_viewport->render_buffers.unref();
		} else {
			const float EPSILON = 0.0001;
			float scaling_3d_scale = in_viewport->dynamic_budget_ms > 0.0 ? in_viewport->dynamic_resolution.get_scale() : in_viewport->scaling_3d_scale;
			RenderingSystemEnums::ViewportScaling3DMode scaling_3d_mode = in_viewport->scaling_3d_mode;
			bool upscaler_available = in_viewport->fsr_enabled;
			RenderingSystemEnums::ViewportScaling3DType scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);

			if ((!upscaler_available || (scaling_type == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_SPATIAL)) && scaling_3d_scale >= (1.0 - EPSILON) && scaling_3d_scale <= (1.0 + EPSILON)) {
				// No 3D scaling for spatial modes? Ignore scaling mode, this just introduces overhead.
				// - Mobile can't perform optimal path
				// - FSR does an extra pass (or 2 extra passes if 2D-MSAA is enabled)
				// Scaling = 1.0 on FSR2 and MetalFX temporal has benefits
				scaling_3d_scale = 1.0;
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
			}

			if (scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF && scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR && scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_NEAREST && OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
				scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);
				PRINT_WARNING_ONCE("MetalFX and FSR upscaling are not supported in the Compatibility renderer. Falling back to bilinear scaling.");
			}

			if ((scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR || scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2 || scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL) && OS::get_singleton()->get_current_rendering_method() == "mobile") {
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
				scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);
				PRINT_WARNING_ONCE("MetalFX temporal and FSR upscaling are not supported in the Mobile renderer. Falling back to bilinear scaling.");
			}

			RenderingSystemEnums::ViewportMSAA msaa_3d = in_viewport->msaa_3d;

#ifdef RD_ENABLED
			if (scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL && !RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_METALFX_TEMPORAL)) {
				if (RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_METALFX_SPATIAL)) {
					// Prefer MetalFX spatial if it is supported, which will be much more efficient than FSR2,
					// as the hardware already will struggle with FSR2.
					scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL;
					PRINT_WARNING_ONCE("MetalFX temporal upscaling is not supported by the current renderer or hardware. Falling back to MetalFX Spatial scaling.");
				} else {
					scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2;
					PRINT_WARNING_ONCE("MetalFX upscaling is not supported by the current renderer or hardware. Falling back to FSR 2 scaling.");
				}
				scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);
			}

			if (scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL && !RenderingDevice::get_singleton()->has_feature(RenderingDevice::SUPPORTS_METALFX_SPATIAL)) {
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR;
				PRINT_WARNING_ONCE("MetalFX spatial upscaling is not supported by the current renderer or hardware. Falling back to FSR scaling.");
			}

			// If MetalFX Temporal upscaling is supported, verify limits.
			if (scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL) {
				double min_scale = (double)RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_METALFX_TEMPORAL_SCALER_MIN_SCALE) / 1000'000.0;
				double max_scale = (double)RenderingDevice::get_singleton()->limit_get(RenderingDevice::LIMIT_METALFX_TEMPORAL_SCALER_MAX_SCALE) / 1000'000.0;
				if ((double)scaling_3d_scale < min_scale || (double)scaling_3d_scale > max_scale) {
					scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2;
					PRINT_WARNING_ONCE(vformat("MetalFX temporal upscaling scale is outside limits; scale must be between %f and %f. Falling back to FSR 2 3D resolution scaling.", min_scale, max_scale));
				} else if (msaa_3d != RenderingSystemEnums::VIEWPORT_MSAA_DISABLED) {
					PRINT_WARNING_ONCE("MetalFX temporal upscaling does not support 3D MSAA. Disabling 3D MSAA internally.");
					msaa_3d = RenderingSystemEnums::VIEWPORT_MSAA_DISABLED;
				}
			}
#else
			if (scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL) {
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2;
				PRINT_WARNING_ONCE("MetalFX upscaling is not supported by the current renderer or hardware. Falling back to FSR 2 scaling.");
			} else if (scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL) {
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR;
				PRINT_WARNING_ONCE("MetalFX spatial upscaling is not supported by the current renderer or hardware. Falling back to FSR scaling.");
			}
#endif // RD_ENABLED

			bool scaling_3d_is_not_bilinear = scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF && scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
			bool use_taa = in_viewport->use_taa;

			if (scaling_3d_is_not_bilinear && scaling_3d_scale >= (1.0 + EPSILON)) {
				// FSR, MetalFX, and nearest-neighbor scaling are not designed for downsampling.
				// Fall back to bilinear scaling.
				PRINT_WARNING_ONCE("FSR, MetalFX, and nearest-neighbor 3D resolution scaling are not designed for downsampling. Falling back to bilinear 3D resolution scaling.");
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
				scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);
			}

			if (scaling_3d_is_not_bilinear && scaling_3d_mode != RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_NEAREST && !upscaler_available) {
				// FSR is not actually available.
				// Fall back to bilinear scaling.
				PRINT_WARNING_ONCE("FSR 3D resolution scaling is not available. Falling back to bilinear 3D resolution scaling.");
				scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR;
				scaling_type = RenderingSystemEnums::scaling_3d_mode_type(scaling_3d_mode);
			}

			if (use_taa && scaling_type == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL) {
				// Temporal upscalers can't be used with TAA.
				// Turn it off and prefer using the temporal upscaler.
				PRINT_WARNING_ONCE("FSR 2 or MetalFX Temporal is not compatible with TAA. Disabling TAA internally.");
				use_taa = false;
			}

			int target_width;
			int target_height;
			int render_width;
			int render_height;

			switch (scaling_3d_mode) {
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_BILINEAR:
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_NEAREST:
					// Clamp 3D rendering resolution to reasonable values supported on most hardware.
					// This prevents freezing the engine or outright crashing on lower-end GPUs.
					target_width = in_viewport->size.width;
					target_height = in_viewport->size.height;
					render_width = CLAMP(target_width * scaling_3d_scale, 1, 16384);
					render_height = CLAMP(target_height * scaling_3d_scale, 1, 16384);
					break;
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL:
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL:
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR:
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2:
					target_width = in_viewport->size.width;
					target_height = in_viewport->size.height;
					render_width = MAX(target_width * scaling_3d_scale, 1.0); // target_width / (target_width * scaling)
					render_height = MAX(target_height * scaling_3d_scale, 1.0);
					break;
				case RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF:
					target_width = in_viewport->size.width;
					target_height = in_viewport->size.height;
					render_width = target_width;
					render_height = target_height;
					break;
				default:
					// This is an unknown mode.
					PRINT_WARNING_ONCE(vformat("Unknown scaling mode: %d. Disabling 3D resolution scaling.", scaling_3d_mode));
					scaling_3d_mode = RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_OFF;
					scaling_3d_scale = 1.0;
					target_width = in_viewport->size.width;
					target_height = in_viewport->size.height;
					render_width = target_width;
					render_height = target_height;
					break;
			}

			uint32_t jitter_phase_count = 0;
			if (scaling_type == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL) {
				// Implementation has been copied from ffxFsr2GetJitterPhaseCount.
				// Also used for MetalFX Temporal scaling.
				jitter_phase_count = uint32_t(8.0f * std::pow(float(target_width) / render_width, 2.0f));
			} else if (use_taa) {
				// Default jitter count for TAA.
				jitter_phase_count = 16;
			}

			in_viewport->internal_size = Size2(render_width, render_height);
			in_viewport->jitter_phase_count = jitter_phase_count;

			// At resolution scales lower than 1.0, use negative texture mipmap bias
			// to compensate for the loss of sharpness.
			const float texture_mipmap_bias = std::log2(MIN(scaling_3d_scale, 1.0)) + in_viewport->texture_mipmap_bias;

			RenderSceneBuffersConfiguration rb_config;
			rb_config.set_render_target(in_viewport->render_target);
			rb_config.set_internal_size(Size2i(render_width, render_height));
			rb_config.set_target_size(Size2(target_width, target_height));
			rb_config.set_view_count(in_viewport->view_count);
			rb_config.set_scaling_3d_mode(scaling_3d_mode);
			rb_config.set_msaa_3d(msaa_3d);
			rb_config.set_screen_space_aa(in_viewport->screen_space_aa);
			rb_config.set_fsr_sharpness(in_viewport->fsr_sharpness);
			rb_config.set_texture_mipmap_bias(texture_mipmap_bias);
			rb_config.set_anisotropic_filtering_level(in_viewport->anisotropic_filtering_level);
			rb_config.set_use_taa(use_taa);
			rb_config.set_use_debanding(in_viewport->use_debanding);

			in_viewport->render_buffers->configure(&rb_config);
		}
	}
}

void RendererViewport::_draw_3d(Viewport *in_viewport) {
#ifndef SPATIAL_DISABLED
	RENDER_TIMESTAMP("> Render 3D Scene");

	if (in_viewport->use_occlusion_culling) {
		if (in_viewport->occlusion_buffer_dirty) {
			float aspect = in_viewport->size.aspect();
			int max_size = occlusion_rays_per_thread * WorkerThreadPool::get_singleton()->get_thread_count();

			int viewport_size = in_viewport->size.width * in_viewport->size.height;
			max_size = CLAMP(max_size, viewport_size / (32 * 32), viewport_size / (2 * 2)); // At least one depth pixel for every 16x16 region. At most one depth pixel for every 2x2 region.

			float height = Math::sqrt(max_size / aspect);
			Size2i new_size = Size2i(height * aspect, height);
			RendererSceneOcclusionCull::get_singleton()->buffer_set_size(in_viewport->self, new_size);
			in_viewport->occlusion_buffer_dirty = false;
		}
	}

	float screen_mesh_lod_threshold = in_viewport->mesh_lod_threshold / float(in_viewport->size.width);
	RSG::scene->render_camera(in_viewport->render_buffers, in_viewport->camera, in_viewport->scenario, in_viewport->self, in_viewport->internal_size, in_viewport->jitter_phase_count, screen_mesh_lod_threshold, in_viewport->shadow_atlas, in_viewport->window_output_max_value, &in_viewport->render_info);

	RENDER_TIMESTAMP("< Render 3D Scene");
#endif // SPATIAL_DISABLED
}

void RendererViewport::_draw_viewport(Viewport *in_viewport) {
	if (in_viewport->measure_render_time || in_viewport->dynamic_budget_ms > 0.0) {
		String rt_id = "vp_begin_" + itos(in_viewport->self.get_id());
		RSG::utilities->capture_timestamp(rt_id);
		timestamp_vp_map[rt_id] = in_viewport->self;
	}

	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
		// This is currently needed for GLES to keep the current window being rendered to up to date
		DisplaySystem::get_singleton()->gl_window_make_current(in_viewport->viewport_to_screen);
	}

	/* Camera should always be BEFORE any other 3D */

	bool can_draw_2d = !in_viewport->disable_planar && in_viewport->view_count == 1; // Stereo rendering does not support 2D, no depth data
	bool scenario_draw_canvas_bg = false; //draw canvas, or some layer of it, as BG for 3D instead of in front
	int scenario_canvas_max_layer = 0;
	bool force_clear_render_target = false;

	for (int i = 0; i < RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_MAX; i++) {
		for (int j = 0; j < RenderingSystemEnums::VIEWPORT_RENDER_INFO_MAX; j++) {
			in_viewport->render_info.info[i][j] = 0;
		}
	}

	if (RSG::scene->is_scenario(in_viewport->scenario)) {
		RID environment = RSG::scene->scenario_get_environment(in_viewport->scenario);
		if (RSG::scene->is_environment(environment)) {
			if (can_draw_2d && !viewport_is_environment_disabled(in_viewport)) {
				scenario_draw_canvas_bg = RSG::scene->environment_get_background(environment) == RenderingSystemEnums::ENV_BG_CANVAS;
				scenario_canvas_max_layer = RSG::scene->environment_get_canvas_max_layer(environment);
			} else if (RSG::scene->environment_get_background(environment) == RenderingSystemEnums::ENV_BG_CANVAS) {
				// The scene renderer will still copy over the last frame, so we need to clear the render target.
				force_clear_render_target = true;
			}
		}

		in_viewport->window_output_max_value = 1.0;
#ifdef RD_ENABLED
		DisplaySystemEnums::WindowID parent_window = _get_containing_window(in_viewport);
		if (RenderingDevice::get_singleton() && parent_window != DisplaySystemEnums::INVALID_WINDOW_ID) {
			RenderingContextDriver *context_driver = RenderingDevice::get_singleton()->get_context_driver();
			if (context_driver->window_get_hdr_output_enabled(parent_window)) {
				in_viewport->window_output_max_value = context_driver->window_get_output_max_linear_value(parent_window);
			}
		}
#endif
	}

	bool can_draw_3d = RSG::scene->is_camera(in_viewport->camera) && !in_viewport->disable_spatial;

#ifndef XR_DISABLED
#if DEBUG_ENABLED
	if (in_viewport->use_xr && !RSG::scene->is_xr_camera(in_viewport->camera)) {
		PRINT_WARNING("Viewport marked with use_xr but current camera is not an XRCamera3D");
	}
#endif
#endif

	if ((scenario_draw_canvas_bg || can_draw_3d) && !in_viewport->render_buffers.is_valid()) {
		//wants to draw 3D but there is no render buffer, create
		in_viewport->render_buffers = RSG::scene->render_buffers_create();

		_configure_3d_render_buffers(in_viewport);
	}

	Color bgcolor = in_viewport->transparent_bg ? Color(0, 0, 0, 0) : RSG::texture_storage->get_default_clear_color();

	if (in_viewport->clear_mode != RenderingSystemEnums::VIEWPORT_CLEAR_NEVER) {
		RSG::texture_storage->render_target_request_clear(in_viewport->render_target, bgcolor);
		if (in_viewport->clear_mode == RenderingSystemEnums::VIEWPORT_CLEAR_ONLY_NEXT_FRAME) {
			in_viewport->clear_mode = RenderingSystemEnums::VIEWPORT_CLEAR_NEVER;
		}
	}

	if (!scenario_draw_canvas_bg && can_draw_3d) {
		if (force_clear_render_target) {
			RSG::texture_storage->render_target_do_clear_request(in_viewport->render_target);
		}
		_draw_3d(in_viewport);
	}

	if (can_draw_2d) {
		RBMap<Viewport::CanvasKey, Viewport::CanvasData *> canvas_map;

		Rect2 clip_rect(0, 0, in_viewport->size.x, in_viewport->size.y);
		RendererCanvasRender::Light *lights = nullptr;
		RendererCanvasRender::Light *lights_with_shadow = nullptr;

		RendererCanvasRender::Light *directional_lights = nullptr;
		RendererCanvasRender::Light *directional_lights_with_shadow = nullptr;

		if (in_viewport->sdf_active) {
			// Process SDF.

			Rect2 sdf_rect = RSG::texture_storage->render_target_get_sdf_rect(in_viewport->render_target);

			RendererCanvasRender::LightOccluderInstance *occluders = nullptr;

			// Make list of occluders.
			for (KeyValue<RID, Viewport::CanvasData> &E : in_viewport->canvas_map) {
				RendererCanvasCull::Canvas *canvas = static_cast<RendererCanvasCull::Canvas *>(E.value.canvas);
				Transform2D xf = _canvas_get_transform(in_viewport, canvas, &E.value, clip_rect.size);

				for (RendererCanvasRender::LightOccluderInstance *F : canvas->occluders) {
					if (!F->enabled) {
						continue;
					}

					if (!RSG::canvas->_interpolation_data.interpolation_enabled || !F->interpolated) {
						F->xform_cache = xf * F->xform_curr;
					} else {
						real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
						TransformInterpolator::interpolate_transform_2d(F->xform_prev, F->xform_curr, F->xform_cache, f);
						F->xform_cache = xf * F->xform_cache;
					}

					if (sdf_rect.intersects_transformed(F->xform_cache, F->aabb_cache)) {
						F->next = occluders;
						occluders = F;
					}
				}
			}

			RSG::canvas_render->render_sdf(in_viewport->render_target, occluders);
			RSG::texture_storage->render_target_mark_sdf_enabled(in_viewport->render_target, true);

			in_viewport->sdf_active = false; // If used, gets set active again.
		} else {
			RSG::texture_storage->render_target_mark_sdf_enabled(in_viewport->render_target, false);
		}

		Rect2 shadow_rect;

		int shadow_count = 0;
		int directional_light_count = 0;

		RENDER_TIMESTAMP("Cull 2D Lights");
		for (KeyValue<RID, Viewport::CanvasData> &E : in_viewport->canvas_map) {
			RendererCanvasCull::Canvas *canvas = static_cast<RendererCanvasCull::Canvas *>(E.value.canvas);

			Transform2D xf = _canvas_get_transform(in_viewport, canvas, &E.value, clip_rect.size);

			// Find lights in canvas.

			for (RendererCanvasRender::Light *F : canvas->lights) {
				RendererCanvasRender::Light *cl = F;
				if (cl->enabled && cl->texture.is_valid()) {
					//not super efficient..
					Size2 tsize = RSG::texture_storage->texture_size_with_proxy(cl->texture);
					tsize *= cl->scale;

					Vector2 offset = tsize / 2.0;
					Rect2 local_rect = Rect2(-offset + cl->texture_offset, tsize);

					if (!RSG::canvas->_interpolation_data.interpolation_enabled || !cl->interpolated) {
						cl->xform_cache = xf * cl->xform_curr;
					} else {
						real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
						TransformInterpolator::interpolate_transform_2d(cl->xform_prev, cl->xform_curr, cl->xform_cache, f);
						cl->xform_cache = xf * cl->xform_cache;
					}

					cl->rect_cache = cl->xform_cache.xform(local_rect);

					if (clip_rect.intersects(cl->rect_cache)) {
						cl->filter_next_ptr = lights;
						lights = cl;
						Transform2D scale;
						scale.scale(local_rect.size);
						scale.columns[2] = local_rect.position;
						cl->light_shader_xform = cl->xform_cache * scale;
						if (cl->use_shadow) {
							cl->shadows_next_ptr = lights_with_shadow;
							if (lights_with_shadow == nullptr) {
								shadow_rect = cl->rect_cache;
							} else {
								shadow_rect = shadow_rect.merge(cl->rect_cache);
							}
							lights_with_shadow = cl;
							cl->radius_cache = local_rect.size.length();
						}
					}
				}
			}

			for (RendererCanvasRender::Light *F : canvas->directional_lights) {
				RendererCanvasRender::Light *cl = F;
				if (cl->enabled) {
					cl->filter_next_ptr = directional_lights;
					directional_lights = cl;
					if (!RSG::canvas->_interpolation_data.interpolation_enabled || !cl->interpolated) {
						cl->xform_cache = xf * cl->xform_curr;
					} else {
						real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
						TransformInterpolator::interpolate_transform_2d(cl->xform_prev, cl->xform_curr, cl->xform_cache, f);
						cl->xform_cache = xf * cl->xform_cache;
					}
					cl->xform_cache.columns[2] = Vector2(); //translation is pointless
					if (cl->use_shadow) {
						cl->shadows_next_ptr = directional_lights_with_shadow;
						directional_lights_with_shadow = cl;
					}

					directional_light_count++;

					if (directional_light_count == RenderingSystemEnums::MAX_2D_DIRECTIONAL_LIGHTS) {
						break;
					}
				}
			}

			canvas_map[Viewport::CanvasKey(E.key, E.value.layer, E.value.sublayer)] = &E.value;
		}

		if (lights_with_shadow) {
			//update shadows if any

			RendererCanvasRender::LightOccluderInstance *occluders = nullptr;

			RENDER_TIMESTAMP("> Render PointLight2D Shadows");
			RENDER_TIMESTAMP("Cull LightOccluder2Ds");

			//make list of occluders
			for (KeyValue<RID, Viewport::CanvasData> &E : in_viewport->canvas_map) {
				RendererCanvasCull::Canvas *canvas = static_cast<RendererCanvasCull::Canvas *>(E.value.canvas);
				Transform2D xf = _canvas_get_transform(in_viewport, canvas, &E.value, clip_rect.size);

				for (RendererCanvasRender::LightOccluderInstance *F : canvas->occluders) {
					if (!F->enabled) {
						continue;
					}
					if (!RSG::canvas->_interpolation_data.interpolation_enabled || !F->interpolated) {
						F->xform_cache = xf * F->xform_curr;
					} else {
						real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
						TransformInterpolator::interpolate_transform_2d(F->xform_prev, F->xform_curr, F->xform_cache, f);
						F->xform_cache = xf * F->xform_cache;
					}
					if (shadow_rect.intersects_transformed(F->xform_cache, F->aabb_cache)) {
						F->next = occluders;
						occluders = F;
					}
				}
			}
			//update the light shadowmaps with them

			RendererCanvasRender::Light *light = lights_with_shadow;
			while (light) {
				RENDER_TIMESTAMP("Render PointLight2D Shadow");

				RSG::canvas_render->light_update_shadow(light->light_internal, shadow_count++, light->xform_cache.affine_inverse(), light->item_shadow_mask, light->radius_cache / 1000.0, light->radius_cache * 1.1, occluders, light->rect_cache);
				light = light->shadows_next_ptr;
			}

			RENDER_TIMESTAMP("< Render PointLight2D Shadows");
		}

		if (directional_lights_with_shadow) {
			//update shadows if any
			RendererCanvasRender::Light *light = directional_lights_with_shadow;
			while (light) {
				Vector2 light_dir = -light->xform_cache.columns[1].normalized(); // Y is light direction
				float cull_distance = light->directional_distance;

				Vector2 light_dir_sign;
				light_dir_sign.x = (Math::abs(light_dir.x) < CMP_EPSILON) ? 0.0 : ((light_dir.x > 0.0) ? 1.0 : -1.0);
				light_dir_sign.y = (Math::abs(light_dir.y) < CMP_EPSILON) ? 0.0 : ((light_dir.y > 0.0) ? 1.0 : -1.0);

				Vector2 points[6];
				int point_count = 0;

				for (int j = 0; j < 4; j++) {
					static const Vector2 signs[4] = { Vector2(1, 1), Vector2(1, 0), Vector2(0, 0), Vector2(0, 1) };
					Vector2 sign_cmp = signs[j] * 2.0 - Vector2(1.0, 1.0);
					Vector2 point = clip_rect.position + clip_rect.size * signs[j];

					if (sign_cmp == light_dir_sign) {
						//both point in same direction, plot offsetted
						points[point_count++] = point + light_dir * cull_distance;
					} else if (sign_cmp.x == light_dir_sign.x || sign_cmp.y == light_dir_sign.y) {
						int next_j = (j + 1) % 4;
						Vector2 next_sign_cmp = signs[next_j] * 2.0 - Vector2(1.0, 1.0);

						//one point in the same direction, plot segment

						if (next_sign_cmp.x == light_dir_sign.x || next_sign_cmp.y == light_dir_sign.y) {
							if (light_dir_sign.x != 0.0 || light_dir_sign.y != 0.0) {
								points[point_count++] = point;
							}
							points[point_count++] = point + light_dir * cull_distance;
						} else {
							points[point_count++] = point + light_dir * cull_distance;
							if (light_dir_sign.x != 0.0 || light_dir_sign.y != 0.0) {
								points[point_count++] = point;
							}
						}
					} else {
						//plot normally
						points[point_count++] = point;
					}
				}

				Vector2 xf_points[6];

				RendererCanvasRender::LightOccluderInstance *occluders = nullptr;

				RENDER_TIMESTAMP("> Render DirectionalLight2D Shadows");

				// Make list of occluders.
				for (KeyValue<RID, Viewport::CanvasData> &E : in_viewport->canvas_map) {
					RendererCanvasCull::Canvas *canvas = static_cast<RendererCanvasCull::Canvas *>(E.value.canvas);
					Transform2D xf = _canvas_get_transform(in_viewport, canvas, &E.value, clip_rect.size);

					for (RendererCanvasRender::LightOccluderInstance *F : canvas->occluders) {
						if (!F->enabled) {
							continue;
						}
						if (!RSG::canvas->_interpolation_data.interpolation_enabled || !F->interpolated) {
							F->xform_cache = xf * F->xform_curr;
						} else {
							real_t f = Engine::get_singleton()->get_physics_interpolation_fraction();
							TransformInterpolator::interpolate_transform_2d(F->xform_prev, F->xform_curr, F->xform_cache, f);
							F->xform_cache = xf * F->xform_cache;
						}
						Transform2D localizer = F->xform_cache.affine_inverse();

						for (int j = 0; j < point_count; j++) {
							xf_points[j] = localizer.xform(points[j]);
						}
						if (F->aabb_cache.intersects_filled_polygon(xf_points, point_count)) {
							F->next = occluders;
							occluders = F;
						}
					}
				}

				RSG::canvas_render->light_update_directional_shadow(light->light_internal, shadow_count++, light->xform_cache, light->item_shadow_mask, cull_distance, clip_rect, occluders);

				light = light->shadows_next_ptr;
			}

			RENDER_TIMESTAMP("< Render DirectionalLight2D Shadows");
		}

		if (scenario_draw_canvas_bg && canvas_map.begin() && canvas_map.begin()->key.get_layer() > scenario_canvas_max_layer) {
			// There may be an outstanding clear request if a clear was requested, but no 2D elements were drawn.
			// Clear now otherwise we copy over garbage from the render target.
			RSG::texture_storage->render_target_do_clear_request(in_viewport->render_target);
			if (!can_draw_3d) {
				RSG::scene->render_empty_scene(in_viewport->render_buffers, in_viewport->scenario, in_viewport->shadow_atlas, in_viewport->window_output_max_value);
			} else {
				_draw_3d(in_viewport);
			}
			scenario_draw_canvas_bg = false;
		}

		int canvas_idx = 0;
		for (const KeyValue<Viewport::CanvasKey, Viewport::CanvasData *> &E : canvas_map) {
			RendererCanvasCull::Canvas *canvas = static_cast<RendererCanvasCull::Canvas *>(E.value->canvas);

			Transform2D xform = _canvas_get_transform(in_viewport, canvas, E.value, clip_rect.size);

			RendererCanvasRender::Light *canvas_lights = nullptr;
			RendererCanvasRender::Light *canvas_directional_lights = nullptr;

			RendererCanvasRender::Light *ptr = lights;
			while (ptr) {
				if (E.value->layer >= ptr->layer_min && E.value->layer <= ptr->layer_max) {
					ptr->next_ptr = canvas_lights;
					canvas_lights = ptr;
				}
				ptr = ptr->filter_next_ptr;
			}

			ptr = directional_lights;
			while (ptr) {
				if (E.value->layer >= ptr->layer_min && E.value->layer <= ptr->layer_max) {
					ptr->next_ptr = canvas_directional_lights;
					canvas_directional_lights = ptr;
				}
				ptr = ptr->filter_next_ptr;
			}

			RENDER_TIMESTAMP("> Render Canvas " + itos(canvas_idx));

			RSG::canvas->render_canvas(in_viewport->render_target, canvas, xform, canvas_lights, canvas_directional_lights, clip_rect, in_viewport->texture_filter, in_viewport->texture_repeat, in_viewport->snap_2d_transforms_to_pixel, in_viewport->snap_2d_vertices_to_pixel, in_viewport->canvas_cull_mask, &in_viewport->render_info);

			RENDER_TIMESTAMP("< Render Canvas " + itos(canvas_idx));

			if (RSG::canvas->was_sdf_used()) {
				in_viewport->sdf_active = true;
			}

			if (scenario_draw_canvas_bg && E.key.get_layer() >= scenario_canvas_max_layer) {
				// There may be an outstanding clear request if a clear was requested, but no 2D elements were drawn.
				// Clear now otherwise we copy over garbage from the render target.
				RSG::texture_storage->render_target_do_clear_request(in_viewport->render_target);
				if (!can_draw_3d) {
					RSG::scene->render_empty_scene(in_viewport->render_buffers, in_viewport->scenario, in_viewport->shadow_atlas, in_viewport->window_output_max_value);
				} else {
					_draw_3d(in_viewport);
				}

				scenario_draw_canvas_bg = false;
			}

			canvas_idx++;
		}

		if (scenario_draw_canvas_bg) {
			// There may be an outstanding clear request if a clear was requested, but no 2D elements were drawn.
			// Clear now otherwise we copy over garbage from the render target.
			RSG::texture_storage->render_target_do_clear_request(in_viewport->render_target);
			if (!can_draw_3d) {
				RSG::scene->render_empty_scene(in_viewport->render_buffers, in_viewport->scenario, in_viewport->shadow_atlas, in_viewport->window_output_max_value);
			} else {
				_draw_3d(in_viewport);
			}
		}
	}

	if (RSG::texture_storage->render_target_is_clear_requested(in_viewport->render_target)) {
		//was never cleared in the end, force clear it
		RSG::texture_storage->render_target_do_clear_request(in_viewport->render_target);
	}

	if (RSG::texture_storage->render_target_get_msaa_needs_resolve(in_viewport->render_target)) {
		PRINT_WARNING_ONCE("2D MSAA is enabled while there is no 2D content. Disable 2D MSAA for better performance.");
		RSG::texture_storage->render_target_do_msaa_resolve(in_viewport->render_target);
	}

	if (in_viewport->measure_render_time || in_viewport->dynamic_budget_ms > 0.0) {
		String rt_id = "vp_end_" + itos(in_viewport->self.get_id());
		RSG::utilities->capture_timestamp(rt_id);
		timestamp_vp_map[rt_id] = in_viewport->self;
	}
}

DisplaySystemEnums::WindowID RendererViewport::_get_containing_window(Viewport *in_viewport) {
	if (in_viewport->viewport_to_screen != DisplaySystemEnums::INVALID_WINDOW_ID) {
		return in_viewport->viewport_to_screen;
	}

	if (in_viewport->parent.is_valid()) {
		Viewport *parent = viewport_owner.get_or_null(in_viewport->parent);
		if (parent) {
			return _get_containing_window(parent);
		}
	}

	return DisplaySystemEnums::INVALID_WINDOW_ID;
}

void RendererViewport::draw_viewports(bool in_swap_buffers) {
	OrblitProfileZoneGroupedFirst(_profile_zone, "prepare viewports");
	timestamp_vp_map.clear();

#ifndef XR_DISABLED
	// get our xr interface in case we need it
	Ref<XRInterface> xr_interface;
	XRSystem *xr_system = XRSystem::get_singleton();
	if (xr_system != nullptr) {
		// retrieve the interface responsible for rendering
		xr_interface = xr_system->get_primary_interface();
	}
#endif // XR_DISABLED

	if (Engine::get_singleton()->is_editor_hint()) {
		RSG::texture_storage->set_default_clear_color(GET_PROJECT_SETTING_CACHED(Color, "rendering/environment/defaults/default_clear_color"));
	}

	if (sorted_active_viewports_dirty) {
		OrblitProfileZoneGrouped(_profile_zone, "_sort_active_viewports");
		sorted_active_viewports = _sort_active_viewports();
		sorted_active_viewports_dirty = false;
	}

	HashMap<DisplaySystemEnums::WindowID, Vector<RenderingSystemTypes::BlitToScreen>> blit_to_screen_list;
	//draw viewports
	RENDER_TIMESTAMP("> Render Viewports");

	OrblitProfileZoneGrouped(_profile_zone, "render viewports");

	//determine what is visible
	draw_viewports_pass++;

	for (int i = sorted_active_viewports.size() - 1; i >= 0; i--) { //to compute parent dependency, must go in reverse draw order
		Viewport *vp = sorted_active_viewports[i];

		if (vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED) {
			continue;
		}

		if (!vp->render_target.is_valid()) {
			continue;
		}
		//CONTINUE_IF(!vp->render_target.is_valid());

		bool visible = vp->viewport_to_screen_rect != Rect2();

#ifndef XR_DISABLED
		if (vp->use_xr) {
			visible = xr_interface.is_valid();
		} else
#endif // XR_DISABLED
		{
			if (vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_ALWAYS || vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_ONCE) {
				visible = true;
			}

			if (vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_VISIBLE && RSG::texture_storage->render_target_was_used(vp->render_target)) {
				visible = true;
			}

			if (vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_WHEN_PARENT_VISIBLE) {
				Viewport *parent = viewport_owner.get_or_null(vp->parent);
				if (parent && parent->last_pass == draw_viewports_pass) {
					visible = true;
				}
			}
		}

		visible = visible && vp->size.x > 1 && vp->size.y > 1 && vp->view_count > 0;

		if (visible) {
			vp->last_pass = draw_viewports_pass;
		}
	}

	int vertices_drawn = 0;
	int objects_drawn = 0;
	int draw_calls_used = 0;

	for (int i = 0; i < sorted_active_viewports.size(); i++) {
		// TODO Somehow print the index
		OrblitProfileZone("render viewport");

		Viewport *vp = sorted_active_viewports[i];

		if (vp->last_pass != draw_viewports_pass) {
			continue; //should not draw
		}

		RENDER_TIMESTAMP("> Render Viewport " + itos(i));

		RSG::texture_storage->render_target_set_as_unused(vp->render_target);
#ifndef XR_DISABLED
		if (vp->use_xr && xr_interface.is_valid()) {
			// Inform XR interface we're about to render its viewport,
			// if this returns false we don't render.
			// This usually is a result of the player taking off their headset and OpenXR telling us to skip
			// rendering frames.
			if (xr_interface->pre_draw_viewport(vp->render_target)) {
				RSG::texture_storage->render_target_set_override(vp->render_target,
						xr_interface->get_color_texture(),
						xr_interface->get_depth_texture(),
						xr_interface->get_velocity_texture(),
						xr_interface->get_velocity_depth_texture());

				RSG::texture_storage->render_target_set_velocity_target_size(vp->render_target, xr_interface->get_velocity_target_size());

				if (xr_interface->get_velocity_texture().is_valid()) {
					_viewport_set_force_motion_vectors(vp, true);
				} else {
					_viewport_set_force_motion_vectors(vp, false);
				}

				Rect2i region = xr_interface->get_render_region();

				if (vp->size != vp->internal_size) {
					region.size.width = region.size.width / double(vp->size.width) * double(vp->internal_size.width);
					region.size.height = region.size.height / double(vp->size.height) * double(vp->internal_size.height);
					region.position.x = region.position.x / double(vp->size.width) * double(vp->internal_size.width);
					region.position.y = region.position.y / double(vp->size.height) * double(vp->internal_size.height);
				}

				// Sometimes the openxr swapchain has been recreated but the viewport has not been
				// reconfigured yet, though they should be by the next frame. The region itself can
				// lie outside the viewport when the platform draws with a rasterization rate map,
				// so compare the sizes instead.
				CONTINUE_IF_MSG(Size2i(xr_interface->get_render_target_size()) != vp->size,
						"XR viewport has not been resized to the render target yet, skipping this frame.");

				RSG::texture_storage->render_target_set_render_region(vp->render_target, region);

				// render...
				RSG::scene->set_debug_draw_mode(vp->debug_draw);

				// and draw viewport
				_draw_viewport(vp);

				// commit our eyes
				Vector<RenderingSystemTypes::BlitToScreen> blits = xr_interface->post_draw_viewport(vp->render_target, vp->viewport_to_screen_rect);
				if (vp->viewport_to_screen != DisplaySystemEnums::INVALID_WINDOW_ID) {
					if (RSG::rasterizer->is_opengl()) {
						if (blits.size() > 0) {
							RSG::rasterizer->blit_render_targets_to_screen(vp->viewport_to_screen, blits.ptr(), blits.size());
							RSG::rasterizer->gl_end_frame(in_swap_buffers);
						}
					} else if (blits.size() > 0) {
						if (!blit_to_screen_list.has(vp->viewport_to_screen)) {
							blit_to_screen_list[vp->viewport_to_screen] = Vector<RenderingSystemTypes::BlitToScreen>();
						}

						for (int b = 0; b < blits.size(); b++) {
							blit_to_screen_list[vp->viewport_to_screen].push_back(blits[b]);
						}
					}
				}
			}
		} else
#endif // XR_DISABLED
		{
			RSG::scene->set_debug_draw_mode(vp->debug_draw);

			// render standard mono camera
			_draw_viewport(vp);

			if (vp->viewport_to_screen != DisplaySystemEnums::INVALID_WINDOW_ID && (!vp->viewport_render_direct_to_screen || !RSG::rasterizer->is_low_end())) {
				//copy to screen if set as such
				RenderingSystemTypes::BlitToScreen blit;
				blit.render_target = vp->render_target;
				if (vp->viewport_to_screen_rect != Rect2()) {
					blit.dst_rect = vp->viewport_to_screen_rect;
				} else {
					blit.dst_rect.position = Vector2();
					blit.dst_rect.size = vp->size;
				}

				if (RSG::rasterizer->is_opengl()) {
					RSG::rasterizer->blit_render_targets_to_screen(vp->viewport_to_screen, &blit, 1);
					RSG::rasterizer->gl_end_frame(in_swap_buffers);
				} else {
					Vector<RenderingSystemTypes::BlitToScreen> *blits = blit_to_screen_list.getptr(vp->viewport_to_screen);
					if (blits == nullptr) {
						blits = &blit_to_screen_list.insert(vp->viewport_to_screen, Vector<RenderingSystemTypes::BlitToScreen>())->value;
					}
					blits->push_back(blit);
				}
			}
		}

		if (vp->update_mode == RenderingSystemEnums::VIEWPORT_UPDATE_ONCE) {
			vp->update_mode = RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED;
		}

		RENDER_TIMESTAMP("< Render Viewport " + itos(i));

		// 3D render info.
		objects_drawn += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME] + vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME];
		vertices_drawn += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME] + vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME];
		draw_calls_used += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_VISIBLE][RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME] + vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_SHADOW][RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME];
		// 2D render info.
		objects_drawn += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_CANVAS][RenderingSystemEnums::VIEWPORT_RENDER_INFO_OBJECTS_IN_FRAME];
		vertices_drawn += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_CANVAS][RenderingSystemEnums::VIEWPORT_RENDER_INFO_PRIMITIVES_IN_FRAME];
		draw_calls_used += vp->render_info.info[RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_CANVAS][RenderingSystemEnums::VIEWPORT_RENDER_INFO_DRAW_CALLS_IN_FRAME];
	}

	RSG::scene->set_debug_draw_mode(RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_DISABLED);

	total_objects_drawn = objects_drawn;
	total_vertices_drawn = vertices_drawn;
	total_draw_calls_used = draw_calls_used;

	RENDER_TIMESTAMP("< Render Viewports");

	OrblitProfileZoneGrouped(_profile_zone, "rasterizer->blit_render_targets_to_screen");
	if (in_swap_buffers && !blit_to_screen_list.is_empty()) {
		for (const KeyValue<int, Vector<RenderingSystemTypes::BlitToScreen>> &E : blit_to_screen_list) {
			RSG::rasterizer->blit_render_targets_to_screen(E.key, E.value.ptr(), E.value.size());
		}
	}
}

RID RendererViewport::viewport_allocate() {
	return viewport_owner.allocate_rid();
}

void RendererViewport::viewport_initialize(RID in_rid) {
	viewport_owner.initialize_rid(in_rid);
	Viewport *viewport = viewport_owner.get_or_null(in_rid);
	viewport->self = in_rid;
	viewport->render_target = RSG::texture_storage->render_target_create();
	viewport->shadow_atlas = RSG::light_storage->shadow_atlas_create();
	viewport->viewport_render_direct_to_screen = false;

	viewport->fsr_enabled = !RSG::rasterizer->is_low_end() && !viewport->disable_spatial;
}

#ifndef XR_DISABLED
void RendererViewport::viewport_set_use_xr(RID in_viewport, bool in_use_xr) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->use_xr == in_use_xr) {
		return;
	}

	viewport->use_xr = in_use_xr;

	// Re-configure the 3D render buffers when disabling XR. They'll get
	// re-configured when enabling XR in draw_viewports().
	if (!in_use_xr) {
		viewport->view_count = 1;
		_configure_3d_render_buffers(viewport);
	}
}
#endif // !XR_DISABLED

void RendererViewport::viewport_set_scaling_3d_mode(RID in_viewport, RenderingSystemEnums::ViewportScaling3DMode in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	const String rendering_method = OS::get_singleton()->get_current_rendering_method();
	if (rendering_method != "forward_plus") {
		if (in_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR) {
			PRINT_EDITOR_WARNING_ONCE("FSR1 3D scaling is only available when using the Forward+ renderer.");
			return;
		}
		if (in_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_FSR2) {
			PRINT_EDITOR_WARNING_ONCE("FSR2 3D scaling is only available when using the Forward+ renderer.");
			return;
		}
		if (in_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL) {
			PRINT_EDITOR_WARNING_ONCE("MetalFX Temporal 3D scaling is only available when using the Forward+ renderer.");
			return;
		}
	}
	if (rendering_method == "gl_compatibility" && in_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_SPATIAL) {
		PRINT_EDITOR_WARNING_ONCE("MetalFX Spatial 3D scaling is only available when using the Forward+ or Mobile renderer.");
		return;
	}

	if (viewport->scaling_3d_mode == in_mode) {
		return;
	}

	bool motion_vectors_before = _viewport_requires_motion_vectors(viewport);
	viewport->scaling_3d_mode = in_mode;

	bool motion_vectors_after = _viewport_requires_motion_vectors(viewport);
	if (motion_vectors_before != motion_vectors_after) {
		num_viewports_with_motion_vectors += motion_vectors_after ? 1 : -1;
	}

	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_fsr_sharpness(RID in_viewport, float in_sharpness) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->fsr_sharpness = in_sharpness;
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_texture_mipmap_bias(RID in_viewport, float in_mipmap_bias) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->texture_mipmap_bias = in_mipmap_bias;
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_anisotropic_filtering_level(RID in_viewport, RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->anisotropic_filtering_level = in_anisotropic_filtering_level;
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_scaling_3d_scale(RID in_viewport, float in_scaling_3d_scale) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	// Clamp to reasonable values that are actually useful.
	// Values above 2.0 don't serve a practical purpose since the viewport
	// isn't displayed with mipmaps.
	if (viewport->scaling_3d_scale == CLAMP(in_scaling_3d_scale, 0.1, 2.0)) {
		return;
	}

	viewport->scaling_3d_scale = CLAMP(in_scaling_3d_scale, 0.1, 2.0);
	viewport->dynamic_resolution.reset(viewport->scaling_3d_scale);
	_configure_3d_render_buffers(viewport);
}

// The shortest gap the display and the frame cap leave between frames.
static double frame_gap_floor_ms(double in_refresh_fps) {
	double fps = in_refresh_fps;
	const int cap = Engine::get_singleton()->get_max_fps();
	if (cap > 0 && (fps <= 0.0 || cap < fps)) {
		fps = cap;
	}
	return fps > 0.0 ? 1000.0 / fps : 0.0;
}

void RendererViewport::viewport_set_dynamic_resolution(RID in_viewport, int in_target_fps, float in_min_scale) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->dynamic_budget_ms = in_target_fps > 0 ? 1000.0 / in_target_fps : 0.0;
	viewport->dynamic_min_scale = CLAMP(in_min_scale, 0.1f, 2.0f);
	viewport->dynamic_refresh_fps = DisplaySystem::get_singleton()->screen_get_refresh_rate();
	viewport->dynamic_resolution.reset(viewport->scaling_3d_scale);
	_configure_3d_render_buffers(viewport);
}

static double viewport_gpu_ms(const RendererViewport::Viewport &in_viewport) {
	return double(in_viewport.time_gpu_end - in_viewport.time_gpu_begin) / 1000000.0;
}

// Feeds the GPU time of a frame, or the gap between frames on backends whose
// GPU timers give nothing.
void RendererViewport::_adjust_dynamic_resolution(Viewport *out_viewport, double in_viewports_ms) {
	if (out_viewport->dynamic_budget_ms <= 0.0) {
		return;
	}
	DynamicResolution::Limits limits;
	limits.budget_ms = out_viewport->dynamic_budget_ms;
	limits.max_scale = out_viewport->scaling_3d_scale;
	limits.min_scale = out_viewport->dynamic_min_scale;
#ifdef RD_ENABLED
	RenderingDevice *device = RenderingDevice::get_singleton();
	if (out_viewport->scaling_3d_mode == RenderingSystemEnums::VIEWPORT_SCALING_3D_MODE_METALFX_TEMPORAL && device && device->has_feature(RenderingDevice::SUPPORTS_METALFX_TEMPORAL)) {
		// Outside its range the upscaler gives way to another one.
		limits.min_scale = MAX(limits.min_scale, float(device->limit_get(RenderingDevice::LIMIT_METALFX_TEMPORAL_SCALER_MIN_SCALE) / 1000000.0));
	}
#endif // RD_ENABLED
	limits.min_scale = MIN(limits.min_scale, limits.max_scale);
	double ms = viewport_gpu_ms(*out_viewport);
	limits.gpu_time = ms > 0.0 && ms < 1000.0;
	if (limits.gpu_time) {
		// The other viewports spend part of the same frame.
		limits.budget_ms = MAX(limits.budget_ms - (in_viewports_ms - ms), limits.budget_ms * 0.25);
	} else {
		// A viewport that skipped frames has no gap to measure.
		if (out_viewport->previous_drawn_frame + 1 != out_viewport->drawn_frame) {
			return;
		}
		ms = double(out_viewport->time_cpu_begin - out_viewport->previous_begin_cpu) / 1000.0;
		limits.budget_ms = MAX(limits.budget_ms, frame_gap_floor_ms(out_viewport->dynamic_refresh_fps));
	}
	const float before = out_viewport->dynamic_resolution.get_scale();
	out_viewport->dynamic_resolution.add_frame(ms, limits);
	if (out_viewport->dynamic_resolution.get_scale() != before) {
		_configure_3d_render_buffers(out_viewport);
	}
}

void RendererViewport::adjust_dynamic_resolutions(uint64_t in_frame) {
	double viewports_ms = 0.0;
	for (const Viewport *viewport : active_viewports) {
		if (viewport->drawn_frame == in_frame) {
			viewports_ms += viewport_gpu_ms(*viewport);
		}
	}
	for (Viewport *viewport : active_viewports) {
		if (viewport->drawn_frame == in_frame) {
			_adjust_dynamic_resolution(viewport, viewports_ms);
		}
	}
}

void RendererViewport::viewport_set_size(RID in_viewport, int in_width_arg, int in_height_arg, int in_view_count) {
	RETURN_IF(in_width_arg < 0 || in_height_arg < 0 || in_view_count < 0);

	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	_viewport_set_size(viewport, in_width_arg, in_height_arg, in_view_count);
}

void RendererViewport::_viewport_set_size(Viewport *in_viewport, int in_width_arg, int in_height_arg, uint32_t in_view_count) {
	Size2i new_size(in_width_arg, in_height_arg);
	if (in_viewport->size != new_size || in_viewport->view_count != in_view_count) {
		in_viewport->size = new_size;
		in_viewport->view_count = in_view_count;

		RSG::texture_storage->render_target_set_size(in_viewport->render_target, in_width_arg, in_height_arg, in_view_count);
		_configure_3d_render_buffers(in_viewport);

		in_viewport->occlusion_buffer_dirty = true;
	}
}

bool RendererViewport::_viewport_requires_motion_vectors(Viewport *in_viewport) {
	return in_viewport->use_taa ||
			RenderingSystemEnums::scaling_3d_mode_type(in_viewport->scaling_3d_mode) == RenderingSystemEnums::VIEWPORT_SCALING_3D_TYPE_TEMPORAL ||
			in_viewport->debug_draw == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_MOTION_VECTORS || in_viewport->force_motion_vectors;
}

void RendererViewport::viewport_set_active(RID in_viewport, bool in_active) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (in_active) {
		RETURN_IF_MSG(active_viewports.has(viewport), "Can't make active a Viewport that is already active.");
		viewport->occlusion_buffer_dirty = true;
		active_viewports.push_back(viewport);
	} else {
		active_viewports.erase(viewport);
	}

	sorted_active_viewports_dirty = true;
}

void RendererViewport::viewport_set_parent_viewport(RID in_viewport, RID in_parent_viewport) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->parent = in_parent_viewport;
}

void RendererViewport::viewport_set_clear_mode(RID in_viewport, RenderingSystemEnums::ViewportClearMode in_clear_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->clear_mode = in_clear_mode;
}

void RendererViewport::viewport_attach_to_screen(RID in_viewport, const Rect2 &in_rect_arg, DisplaySystemEnums::WindowID in_screen) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (in_screen != DisplaySystemEnums::INVALID_WINDOW_ID) {
		// If using OpenGL we can optimize this operation by rendering directly to system_fbo
		// instead of rendering to fbo and copying to system_fbo after
		if (RSG::rasterizer->is_low_end() && viewport->viewport_render_direct_to_screen) {
			RSG::texture_storage->render_target_set_size(viewport->render_target, in_rect_arg.size.x, in_rect_arg.size.y, viewport->view_count);
			RSG::texture_storage->render_target_set_position(viewport->render_target, in_rect_arg.position.x, in_rect_arg.position.y);
		}

		viewport->viewport_to_screen_rect = in_rect_arg;
		viewport->viewport_to_screen = in_screen;
	} else {
		// if render_direct_to_screen was used, reset size and position
		if (RSG::rasterizer->is_low_end() && viewport->viewport_render_direct_to_screen) {
			RSG::texture_storage->render_target_set_position(viewport->render_target, 0, 0);
			RSG::texture_storage->render_target_set_size(viewport->render_target, viewport->size.x, viewport->size.y, viewport->view_count);
		}

		viewport->viewport_to_screen_rect = Rect2();
		viewport->viewport_to_screen = DisplaySystemEnums::INVALID_WINDOW_ID;
	}
}

void RendererViewport::viewport_set_render_direct_to_screen(RID in_viewport, bool in_enable) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (in_enable == viewport->viewport_render_direct_to_screen) {
		return;
	}

	// if disabled, reset render_target size and position
	if (!in_enable) {
		RSG::texture_storage->render_target_set_position(viewport->render_target, 0, 0);
		RSG::texture_storage->render_target_set_size(viewport->render_target, viewport->size.x, viewport->size.y, viewport->view_count);
	}

	RSG::texture_storage->render_target_set_direct_to_screen(viewport->render_target, in_enable);
	viewport->viewport_render_direct_to_screen = in_enable;

	// if attached to screen already, setup screen size and position, this needs to happen after setting flag to avoid an unnecessary buffer allocation
	if (RSG::rasterizer->is_low_end() && viewport->viewport_to_screen_rect != Rect2() && in_enable) {
		RSG::texture_storage->render_target_set_size(viewport->render_target, viewport->viewport_to_screen_rect.size.x, viewport->viewport_to_screen_rect.size.y, viewport->view_count);
		RSG::texture_storage->render_target_set_position(viewport->render_target, viewport->viewport_to_screen_rect.position.x, viewport->viewport_to_screen_rect.position.y);
	}
}

void RendererViewport::viewport_set_update_mode(RID in_viewport, RenderingSystemEnums::ViewportUpdateMode in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->update_mode = in_mode;
}

RenderingSystemEnums::ViewportUpdateMode RendererViewport::viewport_get_update_mode(RID in_viewport) const {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, RenderingSystemEnums::VIEWPORT_UPDATE_DISABLED);

	return viewport->update_mode;
}

RID RendererViewport::viewport_get_render_target(RID in_viewport) const {
	const Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, RID());

	return viewport->render_target;
}

RID RendererViewport::viewport_get_texture(RID in_viewport) const {
	const Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, RID());

	return RSG::texture_storage->render_target_get_texture(viewport->render_target);
}

RID RendererViewport::viewport_get_occluder_debug_texture(RID in_viewport) const {
	const Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, RID());

	if (viewport->use_occlusion_culling && viewport->debug_draw == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_OCCLUDERS) {
		return RendererSceneOcclusionCull::get_singleton()->buffer_get_debug_texture(in_viewport);
	}
	return RID();
}

void RendererViewport::viewport_set_prev_camera_data(RID in_viewport, const RendererSceneRender::CameraData *in_camera_data) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	uint64_t frame = RSG::rasterizer->get_frame_number();
	if (viewport->prev_camera_data_frame != frame) {
		viewport->prev_camera_data = *in_camera_data;
		viewport->prev_camera_data_frame = frame;
	}
}

const RendererSceneRender::CameraData *RendererViewport::viewport_get_prev_camera_data(RID in_viewport) {
	const Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, nullptr);
	return &viewport->prev_camera_data;
}

void RendererViewport::viewport_set_disable_planar(RID in_viewport, bool in_disable) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->disable_planar = in_disable;
}

void RendererViewport::viewport_set_environment_mode(RID in_viewport, RenderingSystemEnums::ViewportEnvironmentMode in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->disable_environment = in_mode;
}

bool RendererViewport::viewport_is_environment_disabled(Viewport *viewport) {
	RETURN_VALUE_IF_NULL(viewport, false);

	if (viewport->parent.is_valid() && viewport->disable_environment == RenderingSystemEnums::VIEWPORT_ENVIRONMENT_INHERIT) {
		Viewport *parent = viewport_owner.get_or_null(viewport->parent);
		return viewport_is_environment_disabled(parent);
	}
	return viewport->disable_environment == RenderingSystemEnums::VIEWPORT_ENVIRONMENT_DISABLED;
}

void RendererViewport::viewport_set_disable_spatial(RID in_viewport, bool in_disable) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->disable_spatial = in_disable;
}

void RendererViewport::viewport_attach_camera(RID in_viewport, RID in_camera) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->camera = in_camera;
}

void RendererViewport::viewport_set_scenario(RID in_viewport, RID in_scenario) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->scenario.is_valid()) {
		RSG::scene->scenario_remove_viewport_visibility_mask(viewport->scenario, in_viewport);
	}

	viewport->scenario = in_scenario;
	if (viewport->use_occlusion_culling) {
		RendererSceneOcclusionCull::get_singleton()->buffer_set_scenario(in_viewport, in_scenario);
	}
}

void RendererViewport::viewport_attach_canvas(RID in_viewport, RID in_canvas) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RETURN_IF(viewport->canvas_map.has(in_canvas));
	RendererCanvasCull::Canvas *canvas = RSG::canvas->canvas_owner.get_or_null(in_canvas);
	RETURN_IF_NULL(canvas);

	canvas->viewports.insert(in_viewport);
	viewport->canvas_map[in_canvas] = Viewport::CanvasData();
	viewport->canvas_map[in_canvas].layer = 0;
	viewport->canvas_map[in_canvas].sublayer = 0;
	viewport->canvas_map[in_canvas].canvas = canvas;
}

void RendererViewport::viewport_remove_canvas(RID in_viewport, RID in_canvas) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RendererCanvasCull::Canvas *canvas = RSG::canvas->canvas_owner.get_or_null(in_canvas);
	RETURN_IF_NULL(canvas);

	viewport->canvas_map.erase(in_canvas);
	canvas->viewports.erase(in_viewport);
}

void RendererViewport::viewport_set_canvas_transform(RID in_viewport, RID in_canvas, const Transform2D &in_offset_arg) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RETURN_IF(!viewport->canvas_map.has(in_canvas));
	viewport->canvas_map[in_canvas].transform = in_offset_arg;
}

void RendererViewport::viewport_set_transparent_background(RID in_viewport, bool in_enabled) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	if (viewport->transparent_bg == in_enabled) {
		return;
	}

	RSG::texture_storage->render_target_set_transparent(viewport->render_target, in_enabled);
	viewport->transparent_bg = in_enabled;
}

void RendererViewport::viewport_set_global_canvas_transform(RID in_viewport, const Transform2D &in_transform) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->global_transform = in_transform;
}

void RendererViewport::viewport_set_canvas_stacking(RID in_viewport, RID in_canvas, int in_layer, int in_sublayer) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RETURN_IF(!viewport->canvas_map.has(in_canvas));
	viewport->canvas_map[in_canvas].layer = in_layer;
	viewport->canvas_map[in_canvas].sublayer = in_sublayer;
}

void RendererViewport::viewport_set_positional_shadow_atlas_size(RID in_viewport, int in_size_arg, bool in_16_bits) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->shadow_atlas_size = in_size_arg;
	viewport->shadow_atlas_16_bits = in_16_bits;

	RSG::light_storage->shadow_atlas_set_size(viewport->shadow_atlas, viewport->shadow_atlas_size, viewport->shadow_atlas_16_bits);
}

void RendererViewport::viewport_set_positional_shadow_atlas_quadrant_subdivision(RID in_viewport, int in_quadrant, int in_subdiv) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RSG::light_storage->shadow_atlas_set_quadrant_subdivision(viewport->shadow_atlas, in_quadrant, in_subdiv);
}

void RendererViewport::viewport_set_msaa_2d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->msaa_2d == in_msaa) {
		return;
	}
	viewport->msaa_2d = in_msaa;
	RSG::texture_storage->render_target_set_msaa(viewport->render_target, in_msaa);
}

void RendererViewport::viewport_set_msaa_3d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->msaa_3d == in_msaa) {
		return;
	}
	viewport->msaa_3d = in_msaa;
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_use_hdr_2d(RID in_viewport, bool in_use_hdr_2d) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->use_hdr_2d == in_use_hdr_2d) {
		return;
	}
	viewport->use_hdr_2d = in_use_hdr_2d;
	RSG::texture_storage->render_target_set_use_hdr(viewport->render_target, in_use_hdr_2d);
	_configure_3d_render_buffers(viewport);
}

bool RendererViewport::viewport_is_using_hdr_2d(RID in_viewport) const {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, false);

	return viewport->use_hdr_2d;
}

void RendererViewport::viewport_set_screen_space_aa(RID in_viewport, RenderingSystemEnums::ViewportScreenSpaceAA in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility" && in_mode != RenderingSystemEnums::VIEWPORT_SCREEN_SPACE_AA_DISABLED) {
		PRINT_EDITOR_WARNING_ONCE("Screen-space AA is only available when using the Forward+ or Mobile renderer.");
		return;
	}

	if (viewport->screen_space_aa == in_mode) {
		return;
	}
	viewport->screen_space_aa = in_mode;
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_use_taa(RID in_viewport, bool in_use_taa) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	if (OS::get_singleton()->get_current_rendering_method() != "forward_plus") {
		PRINT_EDITOR_WARNING_ONCE("TAA is only available when using the Forward+ renderer.");
		return;
	}

	if (viewport->use_taa == in_use_taa) {
		return;
	}

	bool motion_vectors_before = _viewport_requires_motion_vectors(viewport);
	viewport->use_taa = in_use_taa;

	bool motion_vectors_after = _viewport_requires_motion_vectors(viewport);
	if (motion_vectors_before != motion_vectors_after) {
		num_viewports_with_motion_vectors += motion_vectors_after ? 1 : -1;
	}

	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_use_debanding(RID in_viewport, bool in_use_debanding) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->use_debanding == in_use_debanding) {
		return;
	}
	viewport->use_debanding = in_use_debanding;
	RSG::texture_storage->render_target_set_use_debanding(viewport->render_target, in_use_debanding);
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_force_motion_vectors(RID in_viewport, bool in_force_motion_vectors) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	_viewport_set_force_motion_vectors(viewport, in_force_motion_vectors);
}

void RendererViewport::_viewport_set_force_motion_vectors(RendererViewport::Viewport *in_viewport, bool in_force_motion_vectors) {
	if (in_viewport->force_motion_vectors == in_force_motion_vectors) {
		return;
	}

	bool motion_vectors_before = _viewport_requires_motion_vectors(in_viewport);
	in_viewport->force_motion_vectors = in_force_motion_vectors;

	bool motion_vectors_after = _viewport_requires_motion_vectors(in_viewport);
	if (motion_vectors_before != motion_vectors_after) {
		num_viewports_with_motion_vectors += motion_vectors_after ? 1 : -1;
	}

	_configure_3d_render_buffers(in_viewport);
}

void RendererViewport::viewport_set_use_occlusion_culling(RID in_viewport, bool in_use_occlusion_culling) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	if (viewport->use_occlusion_culling == in_use_occlusion_culling) {
		return;
	}
	viewport->use_occlusion_culling = in_use_occlusion_culling;

	if (viewport->use_occlusion_culling) {
		RendererSceneOcclusionCull::get_singleton()->add_buffer(in_viewport);
		RendererSceneOcclusionCull::get_singleton()->buffer_set_scenario(in_viewport, viewport->scenario);
	} else {
		RendererSceneOcclusionCull::get_singleton()->remove_buffer(in_viewport);
	}

	viewport->occlusion_buffer_dirty = true;
}

void RendererViewport::viewport_set_occlusion_rays_per_thread(int in_rays_per_thread) {
	if (occlusion_rays_per_thread == in_rays_per_thread) {
		return;
	}

	occlusion_rays_per_thread = in_rays_per_thread;

	for (int i = 0; i < active_viewports.size(); i++) {
		active_viewports[i]->occlusion_buffer_dirty = true;
	}
}

void RendererViewport::viewport_set_occlusion_culling_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality) {
	RendererSceneOcclusionCull::get_singleton()->set_build_quality(in_quality);
}

void RendererViewport::viewport_set_mesh_lod_threshold(RID in_viewport, float in_pixels) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->mesh_lod_threshold = in_pixels;
}

int RendererViewport::viewport_get_render_info(RID in_viewport, RenderingSystemEnums::ViewportRenderInfoType in_type_arg, RenderingSystemEnums::ViewportRenderInfo in_info) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, RenderingSystemEnums::VIEWPORT_RENDER_INFO_TYPE_MAX, -1);
	RETURN_VALUE_IF_BAD_INDEX(in_info, RenderingSystemEnums::VIEWPORT_RENDER_INFO_MAX, -1);

	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	if (!viewport) {
		return 0; //there should be a lock here..
	}

	return viewport->render_info.info[in_type_arg][in_info];
}

void RendererViewport::viewport_set_debug_draw(RID in_viewport, RenderingSystemEnums::ViewportDebugDraw in_draw) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	bool motion_vectors_before = _viewport_requires_motion_vectors(viewport);
	viewport->debug_draw = in_draw;

	bool motion_vectors_after = _viewport_requires_motion_vectors(viewport);
	if (motion_vectors_before != motion_vectors_after) {
		num_viewports_with_motion_vectors += motion_vectors_after ? 1 : -1;
	}
}

void RendererViewport::viewport_set_measure_render_time(RID in_viewport, bool in_enable) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->measure_render_time = in_enable;
}

float RendererViewport::viewport_get_measured_render_time_cpu(RID in_viewport) const {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, 0);

	return double(viewport->time_cpu_end - viewport->time_cpu_begin) / 1000.0;
}

float RendererViewport::viewport_get_measured_render_time_gpu(RID in_viewport) const {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_VALUE_IF_NULL(viewport, 0);

	return double((viewport->time_gpu_end - viewport->time_gpu_begin) / 1000) / 1000.0;
}

void RendererViewport::viewport_set_snap_2d_transforms_to_pixel(RID in_viewport, bool in_enabled) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	viewport->snap_2d_transforms_to_pixel = in_enabled;
}

void RendererViewport::viewport_set_snap_2d_vertices_to_pixel(RID in_viewport, bool in_enabled) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	viewport->snap_2d_vertices_to_pixel = in_enabled;
}

void RendererViewport::viewport_set_default_canvas_item_texture_filter(RID in_viewport, RenderingSystemEnums::CanvasItemTextureFilter in_filter) {
	RETURN_IF_MSG(in_filter == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT, "Viewport does not accept DEFAULT as texture filter (it's the topmost choice already).)");
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->texture_filter = in_filter;
}
void RendererViewport::viewport_set_default_canvas_item_texture_repeat(RID in_viewport, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) {
	RETURN_IF_MSG(in_repeat == RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT, "Viewport does not accept DEFAULT as texture repeat (it's the topmost choice already).)");
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	viewport->texture_repeat = in_repeat;
}

void RendererViewport::viewport_set_sdf_oversize_and_scale(RID in_viewport, RenderingSystemEnums::ViewportSDFOversize in_size_arg, RenderingSystemEnums::ViewportSDFScale in_scale) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RSG::texture_storage->render_target_set_sdf_size_and_scale(viewport->render_target, in_size_arg, in_scale);
}

RID RendererViewport::viewport_find_from_screen_attachment(DisplaySystemEnums::WindowID in_id_arg) const {
	RID *rids = nullptr;
	uint32_t rid_count = viewport_owner.get_rid_count();
	rids = (RID *)alloca(sizeof(RID) * rid_count);
	viewport_owner.fill_owned_buffer(rids);
	for (uint32_t i = 0; i < rid_count; i++) {
		Viewport *viewport = viewport_owner.get_or_null(rids[i]);
		if (viewport->viewport_to_screen == in_id_arg) {
			return rids[i];
		}
	}
	return RID();
}

void RendererViewport::viewport_set_vrs_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSMode in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RSG::texture_storage->render_target_set_vrs_mode(viewport->render_target, in_mode);
	_configure_3d_render_buffers(viewport);
}

void RendererViewport::viewport_set_vrs_update_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RSG::texture_storage->render_target_set_vrs_update_mode(viewport->render_target, in_mode);
}

void RendererViewport::viewport_set_vrs_texture(RID in_viewport, RID in_texture) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);

	RSG::texture_storage->render_target_set_vrs_texture(viewport->render_target, in_texture);
	_configure_3d_render_buffers(viewport);
}

bool RendererViewport::free(RID in_rid) {
	if (viewport_owner.owns(in_rid)) {
		Viewport *viewport = viewport_owner.get_or_null(in_rid);

		RSG::texture_storage->render_target_free(viewport->render_target);
		RSG::light_storage->shadow_atlas_free(viewport->shadow_atlas);
		if (viewport->render_buffers.is_valid()) {
			viewport->render_buffers.unref();
		}

		while (viewport->canvas_map.begin()) {
			viewport_remove_canvas(in_rid, viewport->canvas_map.begin()->key);
		}

		viewport_set_scenario(in_rid, RID());
		active_viewports.erase(viewport);
		sorted_active_viewports_dirty = true;

		if (viewport->use_occlusion_culling) {
			RendererSceneOcclusionCull::get_singleton()->remove_buffer(in_rid);
		}

		if (_viewport_requires_motion_vectors(viewport)) {
			num_viewports_with_motion_vectors--;
		}

		viewport_owner.free(in_rid);

		return true;
	}

	return false;
}

void RendererViewport::handle_timestamp(String in_timestamp, uint64_t in_cpu_time, uint64_t in_gpu_time) {
	RID *vp = timestamp_vp_map.getptr(in_timestamp);
	if (!vp) {
		return;
	}

	Viewport *viewport = viewport_owner.get_or_null(*vp);
	if (!viewport) {
		return;
	}

	if (in_timestamp.begins_with("vp_begin")) {
		viewport->previous_begin_cpu = viewport->time_cpu_begin;
		viewport->previous_drawn_frame = viewport->drawn_frame;
		viewport->drawn_frame = RSG::utilities->get_captured_timestamps_frame();
		viewport->time_cpu_begin = in_cpu_time;
		viewport->time_gpu_begin = in_gpu_time;
	}

	if (in_timestamp.begins_with("vp_end")) {
		viewport->time_cpu_end = in_cpu_time;
		viewport->time_gpu_end = in_gpu_time;
	}
}

void RendererViewport::viewport_set_canvas_cull_mask(RID in_viewport, uint32_t in_canvas_cull_mask) {
	Viewport *viewport = viewport_owner.get_or_null(in_viewport);
	RETURN_IF_NULL(viewport);
	viewport->canvas_cull_mask = in_canvas_cull_mask;
}

// Workaround for setting this on thread.
void RendererViewport::call_set_vsync_mode(DisplaySystemEnums::VSyncMode in_mode, DisplaySystemEnums::WindowID in_window_arg) {
	DisplaySystem::get_singleton()->window_set_vsync_mode(in_mode, in_window_arg);
}

int RendererViewport::get_total_objects_drawn() const {
	return total_objects_drawn;
}
int RendererViewport::get_total_primitives_drawn() const {
	return total_vertices_drawn;
}
int RendererViewport::get_total_draw_calls_used() const {
	return total_draw_calls_used;
}

int RendererViewport::get_num_viewports_with_motion_vectors() const {
	return num_viewports_with_motion_vectors;
}

RendererViewport::RendererViewport() {
	occlusion_rays_per_thread = GET_PROJECT_SETTING("rendering/occlusion_culling/occlusion_rays_per_thread");
}
