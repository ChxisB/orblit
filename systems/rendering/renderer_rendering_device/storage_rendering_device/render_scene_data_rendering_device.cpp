/**************************************************************************/
/*  render_scene_data_rendering_device.cpp                                              */

#include "render_scene_data_rendering_device.h"

#include "systems/rendering/renderer_rendering_device/renderer_scene_render_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/light_storage.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/texture_storage.h"
#include "systems/rendering/rendering_system_globals.h"

Transform3D RenderSceneDataRD::get_cam_transform() const {
	return cam_transform;
}

Projection RenderSceneDataRD::get_cam_projection() const {
	Projection correction;
	correction.set_depth_correction(flip_y);
	correction.add_jitter_offset(taa_jitter);

	return correction * cam_projection;
}

uint32_t RenderSceneDataRD::get_view_count() const {
	return view_count;
}

Vector3 RenderSceneDataRD::get_view_eye_offset(uint32_t in_view) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_view, view_count, Vector3());

	return view_eye_offset[in_view];
}

Projection RenderSceneDataRD::get_view_projection(uint32_t in_view) const {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_view, view_count, Projection());

	Projection correction;
	correction.set_depth_correction(flip_y);
	correction.add_jitter_offset(taa_jitter);

	return correction * view_projection[in_view];
}

RID RenderSceneDataRD::create_uniform_buffer() {
	return RenderingDevice::get_singleton()->uniform_buffer_create(sizeof(UBODATA));
}

void RenderSceneDataRD::update_ubo(RID in_uniform_buffer, RenderingSystemEnums::ViewportDebugDraw in_debug_mode, RID in_env, RID in_reflection_probe_instance, RID in_camera_attributes, bool in_pancake_shadows, const Size2i &in_screen_size, const Size2 &in_viewport_size, const Color &in_default_bg_color, float in_luminance_multiplier, bool in_opaque_render_buffers, bool in_apply_alpha_multiplier) {
	RendererSceneRenderRD *render_scene_render = RendererSceneRenderRD::get_singleton();

	UBODATA ubo_data;
	memset(&ubo_data, 0, sizeof(UBODATA));

	// just for easy access..
	UBO &ubo = ubo_data.ubo;
	UBO &prev_ubo = ubo_data.prev_ubo;

	Projection correction;
	correction.set_depth_correction(flip_y);
	correction.add_jitter_offset(taa_jitter);
	Projection projection = correction * cam_projection;

	//store camera into ubo
	RendererRD::MaterialStorage::store_camera(projection, ubo.projection_matrix);
	RendererRD::MaterialStorage::store_camera(projection.inverse(), ubo.inv_projection_matrix);
	RendererRD::MaterialStorage::store_transform_transposed_3x4(cam_transform, ubo.inv_view_matrix);
	RendererRD::MaterialStorage::store_transform_transposed_3x4(cam_transform.affine_inverse(), ubo.view_matrix);

#ifdef REAL_T_IS_DOUBLE
	RendererRD::MaterialStorage::split_double(-cam_transform.origin.x, &ubo.inv_view_matrix[3], &ubo.inv_view_precision[0]);
	RendererRD::MaterialStorage::split_double(-cam_transform.origin.y, &ubo.inv_view_matrix[7], &ubo.inv_view_precision[1]);
	RendererRD::MaterialStorage::split_double(-cam_transform.origin.z, &ubo.inv_view_matrix[11], &ubo.inv_view_precision[2]);
#endif

	for (uint32_t v = 0; v < view_count; v++) {
		projection = correction * view_projection[v];
		RendererRD::MaterialStorage::store_camera(projection, ubo.projection_matrix_view[v]);
		RendererRD::MaterialStorage::store_camera(projection.inverse(), ubo.inv_projection_matrix_view[v]);

		ubo.eye_offset[v][0] = view_eye_offset[v].x;
		ubo.eye_offset[v][1] = view_eye_offset[v].y;
		ubo.eye_offset[v][2] = view_eye_offset[v].z;
		ubo.eye_offset[v][3] = 0.0;
	}

	RendererRD::MaterialStorage::store_transform(main_cam_transform, ubo.main_cam_inv_view_matrix);

	ubo.taa_jitter[0] = taa_jitter.x;
	ubo.taa_jitter[1] = taa_jitter.y;
	ubo.taa_frame_count = taa_frame_count;

	ubo.z_far = z_far;
	ubo.z_near = z_near;

	ubo.flags = 0;

	ubo.flags |= in_pancake_shadows ? SCENE_DATA_FLAGS_USE_PANCAKE_SHADOWS : 0;

	RendererRD::MaterialStorage::store_soft_shadow_kernel(render_scene_render->directional_penumbra_shadow_kernel_get(), ubo.directional_penumbra_shadow_kernel);
	RendererRD::MaterialStorage::store_soft_shadow_kernel(render_scene_render->directional_soft_shadow_kernel_get(), ubo.directional_soft_shadow_kernel);
	RendererRD::MaterialStorage::store_soft_shadow_kernel(render_scene_render->penumbra_shadow_kernel_get(), ubo.penumbra_shadow_kernel);
	RendererRD::MaterialStorage::store_soft_shadow_kernel(render_scene_render->soft_shadow_kernel_get(), ubo.soft_shadow_kernel);
	ubo.camera_visible_layers = camera_visible_layers;
	ubo.pass_alpha_multiplier = in_opaque_render_buffers && in_apply_alpha_multiplier ? 0.0f : 1.0f;

	ubo.viewport_size[0] = in_viewport_size.x;
	ubo.viewport_size[1] = in_viewport_size.y;

	Size2 screen_pixel_size = Vector2(1.0, 1.0) / Size2(in_screen_size);
	ubo.screen_pixel_size[0] = screen_pixel_size.x;
	ubo.screen_pixel_size[1] = screen_pixel_size.y;

	ubo.shadow_atlas_pixel_size[0] = shadow_atlas_pixel_size.x;
	ubo.shadow_atlas_pixel_size[1] = shadow_atlas_pixel_size.y;

	ubo.directional_shadow_pixel_size[0] = directional_shadow_pixel_size.x;
	ubo.directional_shadow_pixel_size[1] = directional_shadow_pixel_size.y;

	ubo.radiance_pixel_size = radiance_pixel_size;
	ubo.radiance_border_size = radiance_border_size;

	ubo.reflection_atlas_border_size[0] = reflection_atlas_border_size.x;
	ubo.reflection_atlas_border_size[1] = reflection_atlas_border_size.y;

	ubo.time = time;

	ubo.directional_light_count = directional_light_count;
	ubo.dual_paraboloid_side = dual_paraboloid_side;
	ubo.opaque_prepass_threshold = opaque_prepass_threshold;
	ubo.flags |= material_uv2_mode ? SCENE_DATA_FLAGS_USE_UV2_MATERIAL : 0;
	ubo.flags |= shadow_pass ? SCENE_DATA_FLAGS_IN_SHADOW_PASS : 0;

	if (in_debug_mode == RenderingSystemEnums::VIEWPORT_DEBUG_DRAW_UNSHADED) {
		ubo.flags |= SCENE_DATA_FLAGS_USE_AMBIENT_LIGHT;
		ubo.ambient_light_color_energy[0] = 1;
		ubo.ambient_light_color_energy[1] = 1;
		ubo.ambient_light_color_energy[2] = 1;
		ubo.ambient_light_color_energy[3] = 1.0;
	} else if (in_env.is_valid()) {
		RenderingSystemEnums::EnvironmentBG env_bg = render_scene_render->environment_get_background(in_env);
		RenderingSystemEnums::EnvironmentAmbientSource ambient_src = render_scene_render->environment_get_ambient_source(in_env);

		float bg_energy_multiplier = render_scene_render->environment_get_bg_energy_multiplier(in_env);

		ubo.ambient_light_color_energy[3] = bg_energy_multiplier;

		ubo.ambient_color_sky_mix = render_scene_render->environment_get_ambient_sky_contribution(in_env);

		//ambient
		if (ambient_src == RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG && (env_bg == RenderingSystemEnums::ENV_BG_CLEAR_COLOR || env_bg == RenderingSystemEnums::ENV_BG_COLOR)) {
			Color color = env_bg == RenderingSystemEnums::ENV_BG_CLEAR_COLOR ? in_default_bg_color : render_scene_render->environment_get_bg_color(in_env);
			color = color.srgb_to_linear();

			ubo.ambient_light_color_energy[0] = color.r * bg_energy_multiplier;
			ubo.ambient_light_color_energy[1] = color.g * bg_energy_multiplier;
			ubo.ambient_light_color_energy[2] = color.b * bg_energy_multiplier;
			ubo.flags |= SCENE_DATA_FLAGS_USE_AMBIENT_LIGHT;
		} else {
			float energy = render_scene_render->environment_get_ambient_light_energy(in_env);
			Color color = render_scene_render->environment_get_ambient_light(in_env);
			color = color.srgb_to_linear();
			ubo.ambient_light_color_energy[0] = color.r * energy;
			ubo.ambient_light_color_energy[1] = color.g * energy;
			ubo.ambient_light_color_energy[2] = color.b * energy;

			bool use_ambient_cubemap = (ambient_src == RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG && env_bg == RenderingSystemEnums::ENV_BG_SKY) || ambient_src == RenderingSystemEnums::ENV_AMBIENT_SOURCE_SKY;
			bool use_ambient_light = use_ambient_cubemap || ambient_src == RenderingSystemEnums::ENV_AMBIENT_SOURCE_COLOR;
			ubo.flags |= use_ambient_cubemap ? SCENE_DATA_FLAGS_USE_AMBIENT_CUBEMAP : 0;
			ubo.flags |= use_ambient_light ? SCENE_DATA_FLAGS_USE_AMBIENT_LIGHT : 0;
		}

		//specular
		RenderingSystemEnums::EnvironmentReflectionSource ref_src = render_scene_render->environment_get_reflection_source(in_env);
		if ((ref_src == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && env_bg == RenderingSystemEnums::ENV_BG_SKY) || ref_src == RenderingSystemEnums::ENV_REFLECTION_SOURCE_SKY) {
			ubo.flags |= SCENE_DATA_FLAGS_USE_REFLECTION_CUBEMAP;
		} else if (
				(ref_src == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && env_bg == RenderingSystemEnums::ENV_BG_COLOR) ||
				(ref_src == RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG && env_bg == RenderingSystemEnums::ENV_BG_CLEAR_COLOR)) {
			ubo.flags |= SCENE_DATA_FLAGS_USE_REFLECTION_COLOR;

			Color color = env_bg == RenderingSystemEnums::ENV_BG_CLEAR_COLOR ? in_default_bg_color : render_scene_render->environment_get_bg_color(in_env);
			color = color.srgb_to_linear() * bg_energy_multiplier;

			ubo.reflection_color[0] = color.r;
			ubo.reflection_color[1] = color.g;
			ubo.reflection_color[2] = color.b;
		}

		if ((ubo.flags & SCENE_DATA_FLAGS_USE_AMBIENT_CUBEMAP) || (ubo.flags & SCENE_DATA_FLAGS_USE_REFLECTION_CUBEMAP)) {
			Basis sky_transform = render_scene_render->environment_get_sky_orientation(in_env);
			sky_transform = sky_transform.inverse() * cam_transform.basis;
			RendererRD::MaterialStorage::store_transform_3x3(sky_transform, ubo.radiance_inverse_xform);
		}

		ubo.flags |= render_scene_render->environment_get_fog_enabled(in_env) ? SCENE_DATA_FLAGS_USE_FOG : 0;
		ubo.fog_density = render_scene_render->environment_get_fog_density(in_env);
		ubo.fog_height = render_scene_render->environment_get_fog_height(in_env);
		ubo.fog_height_density = render_scene_render->environment_get_fog_height_density(in_env);
		ubo.fog_aerial_perspective = render_scene_render->environment_get_fog_aerial_perspective(in_env);

		ubo.fog_depth_curve = render_scene_render->environment_get_fog_depth_curve(in_env);
		ubo.fog_depth_end = render_scene_render->environment_get_fog_depth_end(in_env) > 0.0 ? render_scene_render->environment_get_fog_depth_end(in_env) : ubo.z_far;
		ubo.fog_depth_begin = MIN(render_scene_render->environment_get_fog_depth_begin(in_env), ubo.fog_depth_end - 0.001);

		Color fog_color = render_scene_render->environment_get_fog_light_color(in_env).srgb_to_linear();
		float fog_energy = render_scene_render->environment_get_fog_light_energy(in_env);

		ubo.fog_light_color[0] = fog_color.r * fog_energy;
		ubo.fog_light_color[1] = fog_color.g * fog_energy;
		ubo.fog_light_color[2] = fog_color.b * fog_energy;

		ubo.fog_sun_scatter = render_scene_render->environment_get_fog_sun_scatter(in_env);
	} else {
		if (!(in_reflection_probe_instance.is_valid() && RendererRD::LightStorage::get_singleton()->reflection_probe_is_interior(in_reflection_probe_instance))) {
			ubo.flags |= SCENE_DATA_FLAGS_USE_AMBIENT_LIGHT;
			Color clear_color = in_default_bg_color;
			clear_color = clear_color.srgb_to_linear();
			ubo.ambient_light_color_energy[0] = clear_color.r;
			ubo.ambient_light_color_energy[1] = clear_color.g;
			ubo.ambient_light_color_energy[2] = clear_color.b;
			ubo.ambient_light_color_energy[3] = 1.0;
		}
	}

	if (in_camera_attributes.is_valid()) {
		ubo.emissive_exposure_normalization = RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_camera_attributes);
		ubo.IBL_exposure_normalization = 1.0;
		if (in_env.is_valid()) {
			RID sky_rid = render_scene_render->environment_get_sky(in_env);
			if (sky_rid.is_valid()) {
				float current_exposure = RSG::camera_attributes->camera_attributes_get_exposure_normalization_factor(in_camera_attributes) * render_scene_render->environment_get_bg_intensity(in_env) / in_luminance_multiplier;
				ubo.IBL_exposure_normalization = current_exposure / MAX(0.001, render_scene_render->get_sky()->sky_get_baked_exposure(sky_rid));
			}
		}
	} else if (emissive_exposure_normalization > 0.0) {
		// This branch is triggered when using render_material().
		// Emissive is set outside the function.
		ubo.emissive_exposure_normalization = emissive_exposure_normalization;
		// IBL isn't used don't set it.
	} else {
		ubo.emissive_exposure_normalization = 1.0;
		ubo.IBL_exposure_normalization = 1.0;
	}

	bool roughness_limiter_enabled = in_opaque_render_buffers && render_scene_render->screen_space_roughness_limiter_is_active();
	ubo.flags |= roughness_limiter_enabled ? SCENE_DATA_FLAGS_USE_ROUGHNESS_LIMITER : 0;
	ubo.roughness_limiter_amount = render_scene_render->screen_space_roughness_limiter_get_amount();
	ubo.roughness_limiter_limit = render_scene_render->screen_space_roughness_limiter_get_limit();

	if (calculate_motion_vectors) {
		// Q : Should we make a complete copy or should we define a separate UBO with just the components we need?
		memcpy(&prev_ubo, &ubo, sizeof(UBO));

		Projection prev_correction;
		prev_correction.set_depth_correction(true);
		prev_correction.add_jitter_offset(prev_taa_jitter);
		Projection prev_projection = prev_correction * prev_cam_projection;

		//store camera into ubo
		RendererRD::MaterialStorage::store_camera(prev_projection, prev_ubo.projection_matrix);
		RendererRD::MaterialStorage::store_camera(prev_projection.inverse(), prev_ubo.inv_projection_matrix);
		RendererRD::MaterialStorage::store_transform_transposed_3x4(prev_cam_transform, prev_ubo.inv_view_matrix);
		RendererRD::MaterialStorage::store_transform_transposed_3x4(prev_cam_transform.affine_inverse(), prev_ubo.view_matrix);

#ifdef REAL_T_IS_DOUBLE
		RendererRD::MaterialStorage::split_double(-prev_cam_transform.origin.x, &prev_ubo.inv_view_matrix[3], &prev_ubo.inv_view_precision[0]);
		RendererRD::MaterialStorage::split_double(-prev_cam_transform.origin.y, &prev_ubo.inv_view_matrix[7], &prev_ubo.inv_view_precision[1]);
		RendererRD::MaterialStorage::split_double(-prev_cam_transform.origin.z, &prev_ubo.inv_view_matrix[11], &prev_ubo.inv_view_precision[2]);
#endif

		for (uint32_t v = 0; v < view_count; v++) {
			prev_projection = prev_correction * view_projection[v];
			RendererRD::MaterialStorage::store_camera(prev_projection, prev_ubo.projection_matrix_view[v]);
			RendererRD::MaterialStorage::store_camera(prev_projection.inverse(), prev_ubo.inv_projection_matrix_view[v]);
		}
		prev_ubo.taa_jitter[0] = prev_taa_jitter.x;
		prev_ubo.taa_jitter[1] = prev_taa_jitter.y;
		prev_ubo.time -= time_step;
	}

	uniform_buffer = in_uniform_buffer;
	RenderingDevice::get_singleton()->buffer_update(uniform_buffer, 0, sizeof(UBODATA), &ubo);
}

RID RenderSceneDataRD::get_uniform_buffer() const {
	return uniform_buffer;
}
