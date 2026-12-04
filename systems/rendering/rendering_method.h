/**************************************************************************/
/*  rendering_method.h                                                    */

#pragma once

#include "core/variant/typed_array.h"
#include "core/variant/variant.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"

#ifdef XR_DISABLED
// RendererSceneCull::render_camera is empty when XR is disabled, but
// it and RenderingMethod::render_camera have a parameter for XRInterface.
#define XRInterface RefCounted
#else
class XRInterface;
#endif // XR_DISABLED

class Image;
class RenderSceneBuffers;

class RenderingMethod {
public:
	virtual RID camera_allocate() = 0;
	virtual void camera_initialize(RID in_rid) = 0;

	virtual void camera_set_perspective(RID in_camera, float in_fovy_degrees, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_orthogonal(RID in_camera, float in_size_arg, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_frustum(RID in_camera, float in_size_arg, Vector2 in_offset_arg, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_xr_projections(RID in_camera, TypedArray<Projection> in_projections, TypedArray<Transform3D> in_offsets = TypedArray<Transform3D>()) = 0;
	virtual void camera_set_transform(RID in_camera, const Transform3D &in_transform) = 0;
	virtual void camera_set_cull_mask(RID in_camera, uint32_t in_layers) = 0;
	virtual void camera_set_environment(RID in_camera, RID in_env) = 0;
	virtual void camera_set_camera_attributes(RID in_camera, RID in_attributes) = 0;
	virtual void camera_set_compositor(RID in_camera, RID in_compositor) = 0;
	virtual void camera_set_use_vertical_aspect(RID in_camera, bool in_enable) = 0;
	virtual bool is_camera(RID in_camera) const = 0;
#ifndef XR_DISABLED
	virtual bool is_xr_camera(RID in_camera) const = 0;
#endif

	virtual RID occluder_allocate() = 0;
	virtual void occluder_initialize(RID in_occluder) = 0;
	virtual void occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) = 0;

	virtual RID scenario_allocate() = 0;
	virtual void scenario_initialize(RID in_rid) = 0;

	virtual void scenario_set_environment(RID in_scenario, RID in_environment) = 0;
	virtual void scenario_set_camera_attributes(RID in_scenario, RID in_attributes) = 0;
	virtual void scenario_set_fallback_environment(RID in_scenario, RID in_environment) = 0;
	virtual void scenario_set_compositor(RID in_scenario, RID in_compositor) = 0;
	virtual void scenario_set_reflection_atlas_size(RID in_scenario, int in_reflection_size, int in_reflection_count) = 0;
	virtual bool is_scenario(RID in_scenario) const = 0;
	virtual RID scenario_get_environment(RID in_scenario) = 0;
	virtual void scenario_add_viewport_visibility_mask(RID in_scenario, RID in_viewport) = 0;
	virtual void scenario_remove_viewport_visibility_mask(RID in_scenario, RID in_viewport) = 0;

	virtual RID instance_allocate() = 0;
	virtual void instance_initialize(RID in_rid) = 0;

	virtual void instance_set_base(RID in_instance, RID in_base) = 0;
	virtual void instance_set_scenario(RID in_instance, RID in_scenario) = 0;
	virtual void instance_set_layer_mask(RID in_instance, uint32_t in_mask_arg) = 0;
	virtual void instance_set_pivot_data(RID in_instance, float in_sorting_offset, bool in_use_aabb_center) = 0;
	virtual void instance_set_transform(RID in_instance, const Transform3D &in_transform) = 0;
	virtual void instance_attach_object_instance_id(RID in_instance, ObjectID in_id_arg) = 0;
	virtual void instance_set_blend_shape_weight(RID in_instance, int in_shape, float in_weight) = 0;
	virtual void instance_set_surface_override_material(RID in_instance, int in_surface, RID in_material) = 0;
	virtual void instance_set_visible(RID in_instance, bool in_visible) = 0;
	virtual void instance_geometry_set_transparency(RID in_instance, float in_transparency) = 0;

	virtual void instance_teleport(RID in_instance) = 0;

	virtual void instance_set_custom_aabb(RID in_instance, AABB in_aabb_arg) = 0;

	virtual void instance_attach_skeleton(RID in_instance, RID in_skeleton) = 0;

	virtual void instance_set_extra_visibility_margin(RID in_instance, real_t in_margin) = 0;
	virtual void instance_set_visibility_parent(RID in_instance, RID in_parent_instance) = 0;

	virtual void instance_set_ignore_culling(RID in_instance, bool in_enabled) = 0;

	// don't use these in a game!
	virtual Vector<ObjectID> instances_cull_aabb(const AABB &in_aabb_arg, RID in_scenario = RID()) const = 0;
	virtual Vector<ObjectID> instances_cull_ray(const Vector3 &in_from, const Vector3 &in_to, RID in_scenario = RID()) const = 0;
	virtual Vector<ObjectID> instances_cull_convex(const Vector<Plane> &in_convex, RID in_scenario = RID()) const = 0;

	virtual void instance_geometry_set_flag(RID in_instance, RenderingSystemEnums::InstanceFlags in_flags_arg, bool in_enabled) = 0;
	virtual void instance_geometry_set_cast_shadows_setting(RID in_instance, RenderingSystemEnums::ShadowCastingSetting in_shadow_casting_setting) = 0;
	virtual void instance_geometry_set_material_override(RID in_instance, RID in_material) = 0;
	virtual void instance_geometry_set_material_overlay(RID in_instance, RID in_material) = 0;

	virtual void instance_geometry_set_visibility_range(RID in_instance, float in_min, float in_max, float in_min_margin, float in_max_margin, RenderingSystemEnums::VisibilityRangeFadeMode in_fade_mode) = 0;
	virtual void instance_geometry_set_lightmap(RID in_instance, RID in_lightmap, const Rect2 &in_lightmap_uv_scale, int in_slice_index) = 0;
	virtual void instance_geometry_set_lod_bias(RID in_instance, float in_lod_bias) = 0;
	virtual void instance_geometry_set_shader_parameter(RID in_instance, const StringName &in_parameter, const Variant &in_value) = 0;
	virtual void instance_geometry_get_shader_parameter_list(RID in_instance, List<PropertyInfo> *in_parameters) const = 0;
	virtual Variant instance_geometry_get_shader_parameter(RID in_instance, const StringName &in_parameter) const = 0;
	virtual Variant instance_geometry_get_shader_parameter_default_value(RID in_instance, const StringName &in_parameter) const = 0;

	/* PIPELINES */

	virtual void mesh_generate_pipelines(RID in_mesh, bool in_background_compilation) = 0;
	virtual uint32_t get_pipeline_compilations(RenderingSystemEnums::PipelineSource in_source) = 0;

	/* SKY API */

	virtual RID sky_allocate() = 0;
	virtual void sky_initialize(RID in_rid) = 0;

	virtual void sky_set_radiance_size(RID in_sky, int in_radiance_size) = 0;
	virtual void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_samples_arg) = 0;
	virtual void sky_set_material(RID in_sky, RID in_material) = 0;
	virtual Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	/* COMPOSITOR EFFECT API */

	virtual RID compositor_effect_allocate() = 0;
	virtual void compositor_effect_initialize(RID in_rid) = 0;

	virtual bool is_compositor_effect(RID in_compositor) const = 0;

	virtual void compositor_effect_set_enabled(RID in_compositor, bool in_enabled) = 0;

	virtual void compositor_effect_set_callback(RID in_compositor, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback) = 0;
	virtual void compositor_effect_set_flag(RID in_compositor, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg) = 0;

	/* COMPOSITOR API */

	virtual RID compositor_allocate() = 0;
	virtual void compositor_initialize(RID in_rid) = 0;

	virtual bool is_compositor(RID in_compositor) const = 0;

	virtual void compositor_set_compositor_effects(RID in_env, const TypedArray<RID> &in_effects) = 0;

	/* ENVIRONMENT API */

	virtual RID environment_allocate() = 0;
	virtual void environment_initialize(RID in_rid) = 0;

	// Background
	virtual void environment_set_background(RID in_env, RenderingSystemEnums::EnvironmentBG in_bg) = 0;
	virtual void environment_set_sky(RID in_env, RID in_sky) = 0;
	virtual void environment_set_sky_custom_fov(RID in_env, float in_scale) = 0;
	virtual void environment_set_sky_orientation(RID in_env, const Basis &in_orientation) = 0;
	virtual void environment_set_bg_color(RID in_env, const Color &in_color) = 0;
	virtual void environment_set_bg_energy(RID in_env, float in_multiplier, float in_exposure_value) = 0;
	virtual void environment_set_canvas_max_layer(RID in_env, int in_max_layer) = 0;
	virtual void environment_set_ambient_light(RID in_env, const Color &in_color, RenderingSystemEnums::EnvironmentAmbientSource in_ambient = RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG, float in_energy = 1.0, float in_sky_contribution = 0.0, RenderingSystemEnums::EnvironmentReflectionSource in_reflection_source = RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG) = 0;
	virtual void environment_set_camera_feed_id(RID in_env, int in_camera_feed_id) = 0;

	virtual RenderingSystemEnums::EnvironmentBG environment_get_background(RID in_Env) const = 0;
	virtual RID environment_get_sky(RID in_env) const = 0;
	virtual float environment_get_sky_custom_fov(RID in_env) const = 0;
	virtual Basis environment_get_sky_orientation(RID in_env) const = 0;
	virtual Color environment_get_bg_color(RID in_env) const = 0;
	virtual float environment_get_bg_energy_multiplier(RID in_env) const = 0;
	virtual float environment_get_bg_intensity(RID in_env) const = 0;
	virtual int environment_get_canvas_max_layer(RID in_env) const = 0;
	virtual RenderingSystemEnums::EnvironmentAmbientSource environment_get_ambient_source(RID in_env) const = 0;
	virtual Color environment_get_ambient_light(RID in_env) const = 0;
	virtual float environment_get_ambient_light_energy(RID in_env) const = 0;
	virtual float environment_get_ambient_sky_contribution(RID in_env) const = 0;
	virtual RenderingSystemEnums::EnvironmentReflectionSource environment_get_reflection_source(RID in_env) const = 0;

	// Tonemap
	virtual void environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white) = 0;
	virtual void environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast) = 0;

	virtual RenderingSystemEnums::EnvironmentToneMapper environment_get_tone_mapper(RID in_env) const = 0;
	virtual float environment_get_exposure(RID in_env) const = 0;
	virtual float environment_get_white(RID in_env, bool in_limit_agx_white, float in_output_max_value) const = 0;

	// Fog
	virtual void environment_set_fog(RID in_env, bool in_enable, const Color &in_light_color, float in_light_energy, float in_sun_scatter, float in_density, float in_height_arg, float in_height_density, float in_aerial_perspective, float in_sky_affect, RenderingSystemEnums::EnvironmentFogMode in_mode = RenderingSystemEnums::EnvironmentFogMode::ENV_FOG_MODE_EXPONENTIAL) = 0;

	virtual bool environment_get_fog_enabled(RID in_env) const = 0;
	virtual RenderingSystemEnums::EnvironmentFogMode environment_get_fog_mode(RID in_env) const = 0;
	virtual Color environment_get_fog_light_color(RID in_env) const = 0;
	virtual float environment_get_fog_light_energy(RID in_env) const = 0;
	virtual float environment_get_fog_sun_scatter(RID in_env) const = 0;
	virtual float environment_get_fog_density(RID in_env) const = 0;
	virtual float environment_get_fog_height(RID in_env) const = 0;
	virtual float environment_get_fog_height_density(RID in_env) const = 0;
	virtual float environment_get_fog_aerial_perspective(RID in_env) const = 0;
	virtual float environment_get_fog_sky_affect(RID in_env) const = 0;

	// Depth Fog
	virtual void environment_set_fog_depth(RID in_env, float in_curve, float in_begin, float in_end_arg) = 0;

	virtual float environment_get_fog_depth_curve(RID in_env) const = 0;
	virtual float environment_get_fog_depth_begin(RID in_env) const = 0;
	virtual float environment_get_fog_depth_end(RID in_env) const = 0;

	// Volumetric Fog
	virtual void environment_set_volumetric_fog(RID in_env, bool in_enable, float in_density, const Color &in_albedo, const Color &in_emission, float in_emission_energy, float in_anisotropy, float in_length_arg, float in_detail_spread, float in_gi_inject, bool in_temporal_reprojection, float in_temporal_reprojection_amount, float in_ambient_inject, float in_sky_affect) = 0;

	virtual bool environment_get_volumetric_fog_enabled(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_density(RID in_env) const = 0;
	virtual Color environment_get_volumetric_fog_scattering(RID in_env) const = 0;
	virtual Color environment_get_volumetric_fog_emission(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_emission_energy(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_anisotropy(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_length(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_detail_spread(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_gi_inject(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_sky_affect(RID in_env) const = 0;
	virtual bool environment_get_volumetric_fog_temporal_reprojection(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_temporal_reprojection_amount(RID in_env) const = 0;
	virtual float environment_get_volumetric_fog_ambient_inject(RID in_env) const = 0;

	virtual void environment_set_volumetric_fog_volume_size(int in_size_arg, int in_depth) = 0;
	virtual void environment_set_volumetric_fog_filter_active(bool in_enable) = 0;

	// Glow

	virtual void environment_set_glow(RID in_env, bool in_enable, Vector<float> in_levels, float in_intensity, float in_strength, float in_mix, float in_bloom_threshold, RenderingSystemEnums::EnvironmentGlowBlendMode in_blend_mode, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, float in_hdr_luminance_cap, float in_glow_map_strength, RID in_glow_map) = 0;

	virtual bool environment_get_glow_enabled(RID in_env) const = 0;
	virtual Vector<float> environment_get_glow_levels(RID in_env) const = 0;
	virtual float environment_get_glow_intensity(RID in_env) const = 0;
	virtual float environment_get_glow_strength(RID in_env) const = 0;
	virtual float environment_get_glow_bloom(RID in_env) const = 0;
	virtual float environment_get_glow_mix(RID in_env) const = 0;
	virtual RenderingSystemEnums::EnvironmentGlowBlendMode environment_get_glow_blend_mode(RID in_env) const = 0;
	virtual float environment_get_glow_hdr_bleed_threshold(RID in_env) const = 0;
	virtual float environment_get_glow_hdr_luminance_cap(RID in_env) const = 0;
	virtual float environment_get_glow_hdr_bleed_scale(RID in_env) const = 0;
	virtual float environment_get_glow_map_strength(RID in_env) const = 0;
	virtual RID environment_get_glow_map(RID in_env) const = 0;

	virtual void environment_glow_set_use_bicubic_upscale(bool in_enable) = 0;

	// SSR

	virtual void environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_int, float in_fade_out, float in_depth_tolerance) = 0;

	virtual bool environment_get_ssr_enabled(RID in_env) const = 0;
	virtual int environment_get_ssr_max_steps(RID in_env) const = 0;
	virtual float environment_get_ssr_fade_in(RID in_env) const = 0;
	virtual float environment_get_ssr_fade_out(RID in_env) const = 0;
	virtual float environment_get_ssr_depth_tolerance(RID in_env) const = 0;

	virtual void environment_set_ssr_half_size(bool in_half_size) = 0;

	// SSAO
	virtual void environment_set_ssao(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_power, float in_detail, float in_horizon, float in_sharpness, float in_light_affect, float in_ao_channel_affect) = 0;

	virtual bool environment_get_ssao_enabled(RID in_env) const = 0;
	virtual float environment_get_ssao_radius(RID in_env) const = 0;
	virtual float environment_get_ssao_intensity(RID in_env) const = 0;
	virtual float environment_get_ssao_power(RID in_env) const = 0;
	virtual float environment_get_ssao_detail(RID in_env) const = 0;
	virtual float environment_get_ssao_horizon(RID in_env) const = 0;
	virtual float environment_get_ssao_sharpness(RID in_env) const = 0;
	virtual float environment_get_ssao_direct_light_affect(RID in_env) const = 0;
	virtual float environment_get_ssao_ao_channel_affect(RID in_env) const = 0;

	virtual void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	// SSIL

	virtual void environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection) = 0;

	virtual bool environment_get_ssil_enabled(RID in_env) const = 0;
	virtual float environment_get_ssil_radius(RID in_env) const = 0;
	virtual float environment_get_ssil_intensity(RID in_env) const = 0;
	virtual float environment_get_ssil_sharpness(RID in_env) const = 0;
	virtual float environment_get_ssil_normal_rejection(RID in_env) const = 0;

	virtual void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	// SDFGI
	virtual void environment_set_sdfgi(RID in_env, bool in_enable, int in_cascades, float in_min_cell_size, RenderingSystemEnums::EnvironmentSDFGIYScale in_y_scale, bool in_use_occlusion, float in_bounce_feedback, bool in_read_sky, float in_energy, float in_normal_bias, float in_probe_bias) = 0;

	virtual bool environment_get_sdfgi_enabled(RID in_env) const = 0;
	virtual int environment_get_sdfgi_cascades(RID in_env) const = 0;
	virtual float environment_get_sdfgi_min_cell_size(RID in_env) const = 0;
	virtual bool environment_get_sdfgi_use_occlusion(RID in_env) const = 0;
	virtual float environment_get_sdfgi_bounce_feedback(RID in_env) const = 0;
	virtual bool environment_get_sdfgi_read_sky_light(RID in_env) const = 0;
	virtual float environment_get_sdfgi_energy(RID in_env) const = 0;
	virtual float environment_get_sdfgi_normal_bias(RID in_env) const = 0;
	virtual float environment_get_sdfgi_probe_bias(RID in_env) const = 0;
	virtual RenderingSystemEnums::EnvironmentSDFGIYScale environment_get_sdfgi_y_scale(RID in_env) const = 0;

	virtual void environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount in_ray_count) = 0;
	virtual void environment_set_sdfgi_frames_to_converge(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge in_frames) = 0;
	virtual void environment_set_sdfgi_frames_to_update_light(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight in_update) = 0;

	virtual void environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction) = 0;

	virtual bool environment_get_adjustments_enabled(RID in_env) const = 0;
	virtual float environment_get_adjustments_brightness(RID in_env) const = 0;
	virtual float environment_get_adjustments_contrast(RID in_env) const = 0;
	virtual float environment_get_adjustments_saturation(RID in_env) const = 0;
	virtual bool environment_get_use_1d_color_correction(RID in_env) const = 0;
	virtual RID environment_get_color_correction(RID in_env) const = 0;

	virtual Ref<Image> environment_bake_panorama(RID in_env, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	virtual bool is_environment(RID in_environment) const = 0;

	virtual void screen_space_roughness_limiter_set_active(bool in_enable, float in_amount, float in_limit) = 0;
	virtual void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) = 0;
	virtual void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) = 0;

	virtual void positional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;
	virtual void directional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;

	/* Render Buffers */

	virtual Ref<RenderSceneBuffers> render_buffers_create() = 0;

	virtual void gi_set_use_half_resolution(bool in_enable) = 0;

	virtual void set_debug_draw_mode(RenderingSystemEnums::ViewportDebugDraw in_debug_draw) = 0;

	virtual TypedArray<Image> bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) = 0;
	virtual PackedByteArray bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) = 0;

	virtual void voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality) = 0;

	virtual void sdfgi_set_debug_probe_select(const Vector3 &in_position, const Vector3 &in_dir_arg) = 0;

	virtual void render_empty_scene(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_scenario, RID in_shadow_atlas, float in_window_output_max_value) = 0;

	virtual void render_camera(const Ref<RenderSceneBuffers> &in_render_buffers, RID in_camera, RID in_scenario, RID in_viewport, Size2 in_viewport_size, uint32_t in_jitter_phase_count, float in_mesh_lod_threshold, RID in_shadow_atlas, float in_window_output_max_value, RenderingSystemTypes::RenderInfo *out_render_info = nullptr) = 0;

	virtual void update() = 0;
	virtual void render_probes() = 0;
	virtual void update_visibility_notifiers() = 0;

	virtual void decals_set_filter(RenderingSystemEnums::DecalFilter in_filter) = 0;
	virtual void light_projectors_set_filter(RenderingSystemEnums::LightProjectorFilter in_filter) = 0;
	virtual void lightmaps_set_bicubic_filter(bool in_enable) = 0;
	virtual void material_set_use_debanding(bool in_enable) = 0;

	virtual bool free(RID in_rid) = 0;

	/* Physics interpolation */

	virtual void update_interpolation_tick(bool in_process = true) = 0;
	virtual void set_physics_interpolation_enabled(bool in_enabled) = 0;

	/* Event queueing */

	virtual void tick() = 0;
	virtual void pre_draw(bool in_will_draw) = 0;

	virtual ~RenderingMethod() {}
};
