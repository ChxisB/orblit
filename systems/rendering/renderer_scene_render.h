/**************************************************************************/
/*  renderer_scene_render.h                                               */

#pragma once

#include "core/containers/paged_array.h"
#include "core/math/projection.h"
#include "systems/rendering/renderer_geometry_instance.h"
#include "systems/rendering/rendering_system_types.h"
#include "systems/rendering/storage/compositor_storage.h"
#include "systems/rendering/storage/environment_storage.h"
#include "systems/rendering/storage/render_scene_buffers.h"

class RendererSceneRender {
private:
	RendererEnvironmentStorage environment_storage;
	RendererCompositorStorage compositor_storage;

public:
	enum {
		MAX_DIRECTIONAL_LIGHTS = 8,
		MAX_DIRECTIONAL_LIGHT_CASCADES = 4,
		MAX_RENDER_VIEWS = 2
	};

	/* Geometry Instance */

	virtual RenderGeometryInstance *geometry_instance_create(RID in_base) = 0;
	virtual void geometry_instance_free(RenderGeometryInstance *in_geometry_instance) = 0;
	virtual uint32_t geometry_instance_get_pair_mask() = 0;

	/* Lights matched up to Geometry Instances */
	virtual uint32_t get_max_lights_total() = 0;
	virtual uint32_t get_max_lights_per_mesh() = 0;

	/* PIPELINES */

	virtual void mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) = 0;
	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) = 0;

	/* SDFGI UPDATE */

	virtual void sdfgi_update(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_environment, const Vector3 &in_world_position) = 0;
	virtual int sdfgi_get_pending_region_count(const Ref<RenderSceneBuffers> &in_render_buffers) const = 0;
	virtual AABB sdfgi_get_pending_region_bounds(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const = 0;
	virtual uint32_t sdfgi_get_pending_region_cascade(const Ref<RenderSceneBuffers> &in_render_buffers, int in_region_arg) const = 0;

	/* SKY API */

	virtual RID sky_allocate() = 0;
	virtual void sky_initialize(RID in_rid) = 0;

	virtual void sky_set_radiance_size(RID in_sky, int in_radiance_size) = 0;
	virtual void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_samples_arg) = 0;
	virtual void sky_set_material(RID in_sky, RID in_material) = 0;
	virtual Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	/* COMPOSITOR EFFECT API */

	RID compositor_effect_allocate();
	void compositor_effect_initialize(RID in_rid);
	void compositor_effect_free(RID in_rid);

	bool is_compositor_effect(RID in_compositor) const;
	void compositor_effect_set_enabled(RID in_compositor, bool in_enabled);
	void compositor_effect_set_callback(RID in_compositor, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback);
	void compositor_effect_set_flag(RID in_compositor, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg);

	/* COMPOSITOR API */

	RID compositor_allocate();
	void compositor_initialize(RID in_rid);
	void compositor_free(RID in_rid);

	bool is_compositor(RID in_compositor) const;

	void compositor_set_compositor_effects(RID in_compositor, const TypedArray<RID> &in_effects);

	/* ENVIRONMENT API */

	RID environment_allocate();
	void environment_initialize(RID in_rid);
	void environment_free(RID in_rid);

	bool is_environment(RID in_env) const;

	// Background
	void environment_set_background(RID in_env, RenderingSystemEnums::EnvironmentBG in_bg);
	void environment_set_sky(RID in_env, RID in_sky);
	void environment_set_sky_custom_fov(RID in_env, float in_scale);
	void environment_set_sky_orientation(RID in_env, const Basis &in_orientation);
	void environment_set_bg_color(RID in_env, const Color &in_color);
	void environment_set_bg_energy(RID in_env, float in_multiplier, float in_exposure_value);
	void environment_set_canvas_max_layer(RID in_env, int in_max_layer);
	void environment_set_ambient_light(RID in_env, const Color &in_color, RenderingSystemEnums::EnvironmentAmbientSource in_ambient = RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG, float in_energy = 1.0, float in_sky_contribution = 0.0, RenderingSystemEnums::EnvironmentReflectionSource in_reflection_source = RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG);
	void environment_set_camera_feed_id(RID in_env, int in_camera_feed_id);

	RenderingSystemEnums::EnvironmentBG environment_get_background(RID in_env) const;
	RID environment_get_sky(RID in_env) const;
	float environment_get_sky_custom_fov(RID in_env) const;
	Basis environment_get_sky_orientation(RID in_env) const;
	Color environment_get_bg_color(RID in_env) const;
	float environment_get_bg_energy_multiplier(RID in_env) const;
	float environment_get_bg_intensity(RID in_env) const;
	int environment_get_canvas_max_layer(RID in_env) const;
	RenderingSystemEnums::EnvironmentAmbientSource environment_get_ambient_source(RID in_env) const;
	Color environment_get_ambient_light(RID in_env) const;
	float environment_get_ambient_light_energy(RID in_env) const;
	float environment_get_ambient_sky_contribution(RID in_env) const;
	RenderingSystemEnums::EnvironmentReflectionSource environment_get_reflection_source(RID in_env) const;
	int environment_get_camera_feed_id(RID in_env) const;

	// Tonemap
	void environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white);
	RenderingSystemEnums::EnvironmentToneMapper environment_get_tone_mapper(RID in_env) const;
	float environment_get_exposure(RID in_env) const;
	float environment_get_white(RID in_env, bool in_limit_agx_white, float in_output_max_value) const;
	void environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast);
	float environment_get_tonemap_agx_contrast(RID in_env) const;
	RendererEnvironmentStorage::TonemapParameters environment_get_tonemap_parameters(RID in_env, bool in_limit_agx_white, float in_output_max_value) const;

	// Fog
	void environment_set_fog(RID in_env, bool in_enable, const Color &in_light_color, float in_light_energy, float in_sun_scatter, float in_density, float in_height_arg, float in_height_density, float in_aerial_perspective, float in_sky_affect, RenderingSystemEnums::EnvironmentFogMode in_mode);
	bool environment_get_fog_enabled(RID in_env) const;
	RenderingSystemEnums::EnvironmentFogMode environment_get_fog_mode(RID in_env) const;
	Color environment_get_fog_light_color(RID in_env) const;
	float environment_get_fog_light_energy(RID in_env) const;
	float environment_get_fog_sun_scatter(RID in_env) const;
	float environment_get_fog_density(RID in_env) const;
	float environment_get_fog_sky_affect(RID in_env) const;
	float environment_get_fog_height(RID in_env) const;
	float environment_get_fog_height_density(RID in_env) const;
	float environment_get_fog_aerial_perspective(RID in_env) const;

	// Depth Fog
	void environment_set_fog_depth(RID in_env, float in_curve, float in_begin, float in_end_arg);
	float environment_get_fog_depth_curve(RID in_env) const;
	float environment_get_fog_depth_begin(RID in_env) const;
	float environment_get_fog_depth_end(RID in_env) const;

	// Volumetric Fog
	void environment_set_volumetric_fog(RID in_env, bool in_enable, float in_density, const Color &in_albedo, const Color &in_emission, float in_emission_energy, float in_anisotropy, float in_length_arg, float in_detail_spread, float in_gi_inject, bool in_temporal_reprojection, float in_temporal_reprojection_amount, float in_ambient_inject, float in_sky_affect);
	bool environment_get_volumetric_fog_enabled(RID in_env) const;
	float environment_get_volumetric_fog_density(RID in_env) const;
	Color environment_get_volumetric_fog_scattering(RID in_env) const;
	Color environment_get_volumetric_fog_emission(RID in_env) const;
	float environment_get_volumetric_fog_emission_energy(RID in_env) const;
	float environment_get_volumetric_fog_anisotropy(RID in_env) const;
	float environment_get_volumetric_fog_length(RID in_env) const;
	float environment_get_volumetric_fog_detail_spread(RID in_env) const;
	float environment_get_volumetric_fog_gi_inject(RID in_env) const;
	float environment_get_volumetric_fog_sky_affect(RID in_env) const;
	bool environment_get_volumetric_fog_temporal_reprojection(RID in_env) const;
	float environment_get_volumetric_fog_temporal_reprojection_amount(RID in_env) const;
	float environment_get_volumetric_fog_ambient_inject(RID in_env) const;

	virtual void environment_set_volumetric_fog_volume_size(int in_size_arg, int in_depth) = 0;
	virtual void environment_set_volumetric_fog_filter_active(bool in_enable) = 0;

	// GLOW
	void environment_set_glow(RID in_env, bool in_enable, Vector<float> in_levels, float in_intensity, float in_strength, float in_mix, float in_bloom_threshold, RenderingSystemEnums::EnvironmentGlowBlendMode in_blend_mode, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, float in_hdr_luminance_cap, float in_glow_map_strength, RID in_glow_map);
	bool environment_get_glow_enabled(RID in_env) const;
	Vector<float> environment_get_glow_levels(RID in_env) const;
	float environment_get_glow_intensity(RID in_env) const;
	float environment_get_glow_strength(RID in_env) const;
	float environment_get_glow_bloom(RID in_env) const;
	float environment_get_glow_mix(RID in_env) const;
	RenderingSystemEnums::EnvironmentGlowBlendMode environment_get_glow_blend_mode(RID in_env) const;
	float environment_get_glow_hdr_bleed_threshold(RID in_env) const;
	float environment_get_glow_hdr_luminance_cap(RID in_env) const;
	float environment_get_glow_hdr_bleed_scale(RID in_env) const;
	float environment_get_glow_map_strength(RID in_env) const;
	RID environment_get_glow_map(RID in_env) const;

	virtual void environment_glow_set_use_bicubic_upscale(bool in_enable) = 0;

	// SSR
	void environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_int, float in_fade_out, float in_depth_tolerance);
	bool environment_get_ssr_enabled(RID in_env) const;
	int environment_get_ssr_max_steps(RID in_env) const;
	float environment_get_ssr_fade_in(RID in_env) const;
	float environment_get_ssr_fade_out(RID in_env) const;
	float environment_get_ssr_depth_tolerance(RID in_env) const;

	virtual void environment_set_ssr_half_size(bool in_half_size) = 0;

	// SSAO
	void environment_set_ssao(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_power, float in_detail, float in_horizon, float in_sharpness, float in_light_affect, float in_ao_channel_affect);
	bool environment_get_ssao_enabled(RID in_env) const;
	float environment_get_ssao_radius(RID in_env) const;
	float environment_get_ssao_intensity(RID in_env) const;
	float environment_get_ssao_power(RID in_env) const;
	float environment_get_ssao_detail(RID in_env) const;
	float environment_get_ssao_horizon(RID in_env) const;
	float environment_get_ssao_sharpness(RID in_env) const;
	float environment_get_ssao_direct_light_affect(RID in_env) const;
	float environment_get_ssao_ao_channel_affect(RID in_env) const;

	virtual void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	// SSIL
	void environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection);
	bool environment_get_ssil_enabled(RID in_env) const;
	float environment_get_ssil_radius(RID in_env) const;
	float environment_get_ssil_intensity(RID in_env) const;
	float environment_get_ssil_sharpness(RID in_env) const;
	float environment_get_ssil_normal_rejection(RID in_env) const;

	virtual void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	// SDFGI
	void environment_set_sdfgi(RID in_env, bool in_enable, int in_cascades, float in_min_cell_size, RenderingSystemEnums::EnvironmentSDFGIYScale in_y_scale, bool in_use_occlusion, float in_bounce_feedback, bool in_read_sky, float in_energy, float in_normal_bias, float in_probe_bias);
	bool environment_get_sdfgi_enabled(RID in_env) const;
	int environment_get_sdfgi_cascades(RID in_env) const;
	float environment_get_sdfgi_min_cell_size(RID in_env) const;
	bool environment_get_sdfgi_use_occlusion(RID in_env) const;
	float environment_get_sdfgi_bounce_feedback(RID in_env) const;
	bool environment_get_sdfgi_read_sky_light(RID in_env) const;
	float environment_get_sdfgi_energy(RID in_env) const;
	float environment_get_sdfgi_normal_bias(RID in_env) const;
	float environment_get_sdfgi_probe_bias(RID in_env) const;
	RenderingSystemEnums::EnvironmentSDFGIYScale environment_get_sdfgi_y_scale(RID in_env) const;

	virtual void environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount in_ray_count) = 0;
	virtual void environment_set_sdfgi_frames_to_converge(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge in_frames) = 0;
	virtual void environment_set_sdfgi_frames_to_update_light(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight in_update) = 0;

	// Adjustment
	void environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction);
	bool environment_get_adjustments_enabled(RID in_env) const;
	float environment_get_adjustments_brightness(RID in_env) const;
	float environment_get_adjustments_contrast(RID in_env) const;
	float environment_get_adjustments_saturation(RID in_env) const;
	bool environment_get_use_1d_color_correction(RID in_env) const;
	RID environment_get_color_correction(RID in_env) const;

	virtual Ref<Image> environment_bake_panorama(RID in_env, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	virtual void positional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;
	virtual void directional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;

	virtual RID fog_volume_instance_create(RID in_fog_volume) = 0;
	virtual void fog_volume_instance_set_transform(RID in_fog_volume_instance, const Transform3D &in_transform) = 0;
	virtual void fog_volume_instance_set_active(RID in_fog_volume_instance, bool in_active) = 0;
	virtual RID fog_volume_instance_get_volume(RID in_fog_volume_instance) const = 0;
	virtual Vector3 fog_volume_instance_get_position(RID in_fog_volume_instance) const = 0;

	virtual RID voxel_gi_instance_create(RID in_voxel_gi) = 0;
	virtual void voxel_gi_instance_set_transform_to_data(RID in_probe, const Transform3D &in_xform) = 0;
	virtual bool voxel_gi_needs_update(RID in_probe) const = 0;
	virtual void voxel_gi_update(RID in_probe, bool in_update_light_instances, const Vector<RID> &in_light_instances, const PagedArray<RenderGeometryInstance *> &in_dynamic_objects) = 0;

	virtual void voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality) = 0;

	struct RenderShadowData {
		RID light;
		int pass = 0;
		PagedArray<RenderGeometryInstance *> instances;
	};

	struct RenderSDFGIData {
		int region = 0;
		PagedArray<RenderGeometryInstance *> instances;
	};

	struct RenderSDFGIUpdateData {
		bool update_static = false;
		uint32_t static_cascade_count;
		uint32_t *static_cascade_indices = nullptr;
		PagedArray<RID> *static_positional_lights;

		const Vector<RID> *directional_lights;
		const RID *positional_light_instances;
		uint32_t positional_light_count;
	};

	struct CameraData {
		// flags
		uint32_t view_count;
		bool is_orthogonal;
		uint32_t visible_layers;
		bool vaspect;

		// Main/center projection
		Transform3D main_transform;
		Projection main_projection;

		Transform3D view_offset[RendererSceneRender::MAX_RENDER_VIEWS];
		Projection view_projection[RendererSceneRender::MAX_RENDER_VIEWS];
		Vector2 taa_jitter;
		float taa_frame_count = 0.0f;

		void set_camera(const Transform3D in_transform, const Projection in_projection, bool in_is_orthogonal, bool in_vaspect, const Vector2 &in_taa_jitter = Vector2(), float in_taa_frame_count = 0.0f, uint32_t in_visible_layers = 0xFFFFFFFF);
		void set_multiview_camera(const Transform3D &in_transform, const LocalVector<Transform3D> &in_offsets, const LocalVector<Projection> &in_projection, bool in_is_orthogonal, bool in_vaspect, uint32_t in_visible_layers = 0xFFFFFFFF);
	};

	virtual void render_scene(const Ref<RenderSceneBuffers> &in_render_buffers, const CameraData *in_camera_data, const CameraData *in_prev_camera_data, const PagedArray<RenderGeometryInstance *> &in_instances, const PagedArray<RID> &in_lights, const PagedArray<RID> &in_reflection_probes, const PagedArray<RID> &in_voxel_gi_instances, const PagedArray<RID> &in_decals, const PagedArray<RID> &in_lightmaps, const PagedArray<RID> &in_fog_volumes, RID in_environment, RID in_camera_attributes, RID in_compositor, RID in_shadow_atlas, RID in_occluder_debug_tex, RID in_reflection_atlas, RID in_reflection_probe, int in_reflection_probe_pass, float in_screen_mesh_lod_threshold, const RenderShadowData *in_render_shadows, int in_render_shadow_count, const RenderSDFGIData *in_render_sdfgi_regions, int in_render_sdfgi_region_count, float in_window_output_max_value, const RenderSDFGIUpdateData *in_sdfgi_update_data = nullptr, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) = 0;

	virtual void render_material(const Transform3D &in_cam_transform, const Projection &in_cam_projection, bool in_cam_orthogonal, const PagedArray<RenderGeometryInstance *> &in_instances, RID in_framebuffer, const Rect2i &in_region_arg) = 0;
	virtual void render_particle_collider_heightfield(RID in_collider, const Transform3D &in_transform, const PagedArray<RenderGeometryInstance *> &in_instances) = 0;

	virtual void set_scene_pass(uint64_t in_pass) = 0;
	virtual void set_time(double in_time, double in_step_arg) = 0;
	virtual void set_debug_draw_mode(RenderingSystemEnums::ViewportDebugDraw in_debug_draw) = 0;

	virtual Ref<RenderSceneBuffers> render_buffers_create() = 0;
	virtual void gi_set_use_half_resolution(bool in_enable) = 0;

	virtual void screen_space_roughness_limiter_set_active(bool in_enable, float in_amount, float in_limit) = 0;
	virtual bool screen_space_roughness_limiter_is_active() const = 0;

	virtual void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) = 0;
	virtual void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) = 0;

	virtual TypedArray<Image> bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) = 0;

	virtual PackedByteArray bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) = 0;

	virtual bool free(RID in_rid) = 0;

	virtual void sdfgi_set_debug_probe_select(const Vector3 &in_position, const Vector3 &in_dir_arg) = 0;

	virtual void decals_set_filter(RenderingSystemEnums::DecalFilter in_filter) = 0;
	virtual void light_projectors_set_filter(RenderingSystemEnums::LightProjectorFilter in_filter) = 0;
	virtual void lightmaps_set_bicubic_filter(bool in_enable) = 0;
	virtual void material_set_use_debanding(bool in_enable) = 0;

	virtual void update() = 0;
	virtual ~RendererSceneRender() {}
};
