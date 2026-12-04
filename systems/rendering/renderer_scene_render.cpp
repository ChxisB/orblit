/**************************************************************************/
/*  renderer_scene_render.cpp                                             */

#include "renderer_scene_render.h"

#include "core/variant/typed_array.h"

/////////////////////////////////////////////////////////////////////////////
// CameraData

void RendererSceneRender::CameraData::set_camera(const Transform3D in_transform, const Projection in_projection, bool in_is_orthogonal, bool in_vaspect, const Vector2 &in_taa_jitter, float in_taa_frame_count, uint32_t in_visible_layers) {
	view_count = 1;
	is_orthogonal = in_is_orthogonal;
	vaspect = in_vaspect;

	main_transform = in_transform;
	main_projection = in_projection;

	visible_layers = in_visible_layers;
	view_offset[0] = Transform3D();
	view_projection[0] = in_projection;
	taa_jitter = in_taa_jitter;
	taa_frame_count = in_taa_frame_count;
}

void RendererSceneRender::CameraData::set_multiview_camera(const Transform3D &in_transform, const LocalVector<Transform3D> &in_offsets, const LocalVector<Projection> &in_projections, bool in_is_orthogonal, bool in_vaspect, uint32_t in_visible_layers) {
	RETURN_IF_MSG(in_projections.size() != 2, "Incorrect view count for stereoscopic view");
	RETURN_IF(in_projections.size() != in_offsets.size());

	visible_layers = in_visible_layers;
	view_count = in_projections.size();
	is_orthogonal = in_is_orthogonal;
	vaspect = in_vaspect;

	main_transform = in_transform;
	main_projection = Projection::create_combined_projection(in_projections[0], in_offsets[0], in_projections[1], in_offsets[1]);

	for (uint32_t v = 0; v < view_count; v++) {
		view_offset[v] = in_offsets[v];
		view_projection[v] = in_projections[v] * Projection(view_offset[v].inverse());
	}
}

/* Compositor effect API */

RID RendererSceneRender::compositor_effect_allocate() {
	return compositor_storage.compositor_effect_allocate();
}

void RendererSceneRender::compositor_effect_initialize(RID in_rid) {
	compositor_storage.compositor_effect_initialize(in_rid);
}

void RendererSceneRender::compositor_effect_free(RID in_rid) {
	compositor_storage.compositor_effect_free(in_rid);
}

bool RendererSceneRender::is_compositor_effect(RID in_effect) const {
	return compositor_storage.is_compositor_effect(in_effect);
}

void RendererSceneRender::compositor_effect_set_enabled(RID in_effect, bool in_enabled) {
	compositor_storage.compositor_effect_set_enabled(in_effect, in_enabled);
}

void RendererSceneRender::compositor_effect_set_callback(RID in_effect, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback) {
	compositor_storage.compositor_effect_set_callback(in_effect, in_callback_type, in_callback);
}

void RendererSceneRender::compositor_effect_set_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg) {
	compositor_storage.compositor_effect_set_flag(in_effect, p_flag, in_set_arg);
}

/* Compositor API */

RID RendererSceneRender::compositor_allocate() {
	return compositor_storage.compositor_allocate();
}

void RendererSceneRender::compositor_initialize(RID in_rid) {
	compositor_storage.compositor_initialize(in_rid);
}

void RendererSceneRender::compositor_free(RID in_rid) {
	compositor_storage.compositor_free(in_rid);
}

bool RendererSceneRender::is_compositor(RID in_rid) const {
	return compositor_storage.is_compositor(in_rid);
}

void RendererSceneRender::compositor_set_compositor_effects(RID in_compositor, const TypedArray<RID> &in_effects) {
	Vector<RID> rids;
	for (int i = 0; i < in_effects.size(); i++) {
		RID rid = in_effects[i];
		rids.push_back(rid);
	}

	compositor_storage.compositor_set_compositor_effects(in_compositor, rids);
}

/* Environment API */

RID RendererSceneRender::environment_allocate() {
	return environment_storage.environment_allocate();
}

void RendererSceneRender::environment_initialize(RID in_rid) {
	environment_storage.environment_initialize(in_rid);
}

void RendererSceneRender::environment_free(RID in_rid) {
	environment_storage.environment_free(in_rid);
}

bool RendererSceneRender::is_environment(RID in_rid) const {
	return environment_storage.is_environment(in_rid);
}

// background

void RendererSceneRender::environment_set_background(RID in_env, RenderingSystemEnums::EnvironmentBG in_bg) {
	environment_storage.environment_set_background(in_env, in_bg);
}

void RendererSceneRender::environment_set_sky(RID in_env, RID in_sky) {
	environment_storage.environment_set_sky(in_env, in_sky);
}

void RendererSceneRender::environment_set_sky_custom_fov(RID in_env, float in_scale) {
	environment_storage.environment_set_sky_custom_fov(in_env, in_scale);
}

void RendererSceneRender::environment_set_sky_orientation(RID in_env, const Basis &in_orientation) {
	environment_storage.environment_set_sky_orientation(in_env, in_orientation);
}

void RendererSceneRender::environment_set_bg_color(RID in_env, const Color &in_color) {
	environment_storage.environment_set_bg_color(in_env, in_color);
}

void RendererSceneRender::environment_set_bg_energy(RID in_env, float in_multiplier, float in_exposure_value) {
	environment_storage.environment_set_bg_energy(in_env, in_multiplier, in_exposure_value);
}

void RendererSceneRender::environment_set_canvas_max_layer(RID in_env, int in_max_layer) {
	environment_storage.environment_set_canvas_max_layer(in_env, in_max_layer);
}

void RendererSceneRender::environment_set_ambient_light(RID in_env, const Color &in_color, RenderingSystemEnums::EnvironmentAmbientSource in_ambient, float in_energy, float in_sky_contribution, RenderingSystemEnums::EnvironmentReflectionSource in_reflection_source) {
	environment_storage.environment_set_ambient_light(in_env, in_color, in_ambient, in_energy, in_sky_contribution, in_reflection_source);
}

RenderingSystemEnums::EnvironmentBG RendererSceneRender::environment_get_background(RID in_env) const {
	return environment_storage.environment_get_background(in_env);
}

RID RendererSceneRender::environment_get_sky(RID in_env) const {
	return environment_storage.environment_get_sky(in_env);
}

float RendererSceneRender::environment_get_sky_custom_fov(RID in_env) const {
	return environment_storage.environment_get_sky_custom_fov(in_env);
}

Basis RendererSceneRender::environment_get_sky_orientation(RID in_env) const {
	return environment_storage.environment_get_sky_orientation(in_env);
}

Color RendererSceneRender::environment_get_bg_color(RID in_env) const {
	return environment_storage.environment_get_bg_color(in_env);
}

float RendererSceneRender::environment_get_bg_energy_multiplier(RID in_env) const {
	return environment_storage.environment_get_bg_energy_multiplier(in_env);
}

float RendererSceneRender::environment_get_bg_intensity(RID in_env) const {
	return environment_storage.environment_get_bg_intensity(in_env);
}

int RendererSceneRender::environment_get_canvas_max_layer(RID in_env) const {
	return environment_storage.environment_get_canvas_max_layer(in_env);
}

RenderingSystemEnums::EnvironmentAmbientSource RendererSceneRender::environment_get_ambient_source(RID in_env) const {
	return environment_storage.environment_get_ambient_source(in_env);
}

Color RendererSceneRender::environment_get_ambient_light(RID in_env) const {
	return environment_storage.environment_get_ambient_light(in_env);
}

float RendererSceneRender::environment_get_ambient_light_energy(RID in_env) const {
	return environment_storage.environment_get_ambient_light_energy(in_env);
}

float RendererSceneRender::environment_get_ambient_sky_contribution(RID in_env) const {
	return environment_storage.environment_get_ambient_sky_contribution(in_env);
}

RenderingSystemEnums::EnvironmentReflectionSource RendererSceneRender::environment_get_reflection_source(RID in_env) const {
	return environment_storage.environment_get_reflection_source(in_env);
}

void RendererSceneRender::environment_set_camera_feed_id(RID in_env, int in_camera_feed_id) {
	environment_storage.environment_set_camera_feed_id(in_env, in_camera_feed_id);
}

int RendererSceneRender::environment_get_camera_feed_id(RID in_env) const {
	return environment_storage.environment_get_camera_feed_id(in_env);
}

// Tonemap

void RendererSceneRender::environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white) {
	environment_storage.environment_set_tonemap(in_env, in_tone_mapper, in_exposure, in_white);
}

RenderingSystemEnums::EnvironmentToneMapper RendererSceneRender::environment_get_tone_mapper(RID in_env) const {
	return environment_storage.environment_get_tone_mapper(in_env);
}

float RendererSceneRender::environment_get_exposure(RID in_env) const {
	return environment_storage.environment_get_exposure(in_env);
}

float RendererSceneRender::environment_get_white(RID in_env, bool in_limit_agx_white, float in_output_max_value) const {
	return environment_storage.environment_get_white(in_env, in_limit_agx_white, in_output_max_value);
}

void RendererSceneRender::environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast) {
	environment_storage.environment_set_tonemap_agx_contrast(in_env, in_agx_contrast);
}

float RendererSceneRender::environment_get_tonemap_agx_contrast(RID in_env) const {
	return environment_storage.environment_get_tonemap_agx_contrast(in_env);
}

RendererEnvironmentStorage::TonemapParameters RendererSceneRender::environment_get_tonemap_parameters(RID in_env, bool in_limit_agx_white, float in_output_max_value) const {
	return environment_storage.environment_get_tonemap_parameters(in_env, in_limit_agx_white, in_output_max_value);
}

// Fog

void RendererSceneRender::environment_set_fog(RID in_env, bool in_enable, const Color &in_light_color, float in_light_energy, float in_sun_scatter, float in_density, float in_height_arg, float in_height_density, float in_aerial_perspective, float in_sky_affect, RenderingSystemEnums::EnvironmentFogMode in_mode) {
	environment_storage.environment_set_fog(in_env, in_enable, in_light_color, in_light_energy, in_sun_scatter, in_density, in_height_arg, in_height_density, in_aerial_perspective, in_sky_affect, in_mode);
}

bool RendererSceneRender::environment_get_fog_enabled(RID in_env) const {
	return environment_storage.environment_get_fog_enabled(in_env);
}

RenderingSystemEnums::EnvironmentFogMode RendererSceneRender::environment_get_fog_mode(RID in_env) const {
	return environment_storage.environment_get_fog_mode(in_env);
}

Color RendererSceneRender::environment_get_fog_light_color(RID in_env) const {
	return environment_storage.environment_get_fog_light_color(in_env);
}

float RendererSceneRender::environment_get_fog_light_energy(RID in_env) const {
	return environment_storage.environment_get_fog_light_energy(in_env);
}

float RendererSceneRender::environment_get_fog_sun_scatter(RID in_env) const {
	return environment_storage.environment_get_fog_sun_scatter(in_env);
}

float RendererSceneRender::environment_get_fog_density(RID in_env) const {
	return environment_storage.environment_get_fog_density(in_env);
}

float RendererSceneRender::environment_get_fog_sky_affect(RID in_env) const {
	return environment_storage.environment_get_fog_sky_affect(in_env);
}

float RendererSceneRender::environment_get_fog_height(RID in_env) const {
	return environment_storage.environment_get_fog_height(in_env);
}

float RendererSceneRender::environment_get_fog_height_density(RID in_env) const {
	return environment_storage.environment_get_fog_height_density(in_env);
}

float RendererSceneRender::environment_get_fog_aerial_perspective(RID in_env) const {
	return environment_storage.environment_get_fog_aerial_perspective(in_env);
}

// Depth Fog

void RendererSceneRender::environment_set_fog_depth(RID in_env, float in_curve, float in_begin, float in_end_arg) {
	environment_storage.environment_set_fog_depth(in_env, in_curve, in_begin, in_end_arg);
}

float RendererSceneRender::environment_get_fog_depth_curve(RID in_env) const {
	return environment_storage.environment_get_fog_depth_curve(in_env);
}

float RendererSceneRender::environment_get_fog_depth_begin(RID in_env) const {
	return environment_storage.environment_get_fog_depth_begin(in_env);
}

float RendererSceneRender::environment_get_fog_depth_end(RID in_env) const {
	return environment_storage.environment_get_fog_depth_end(in_env);
}

// Volumetric Fog

void RendererSceneRender::environment_set_volumetric_fog(RID in_env, bool in_enable, float in_density, const Color &in_albedo, const Color &in_emission, float in_emission_energy, float in_anisotropy, float in_length_arg, float in_detail_spread, float in_gi_inject, bool in_temporal_reprojection, float in_temporal_reprojection_amount, float in_ambient_inject, float in_sky_affect) {
	environment_storage.environment_set_volumetric_fog(in_env, in_enable, in_density, in_albedo, in_emission, in_emission_energy, in_anisotropy, in_length_arg, in_detail_spread, in_gi_inject, in_temporal_reprojection, in_temporal_reprojection_amount, in_ambient_inject, in_sky_affect);
}

bool RendererSceneRender::environment_get_volumetric_fog_enabled(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_enabled(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_density(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_density(in_env);
}

Color RendererSceneRender::environment_get_volumetric_fog_scattering(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_scattering(in_env);
}

Color RendererSceneRender::environment_get_volumetric_fog_emission(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_emission(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_emission_energy(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_emission_energy(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_anisotropy(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_anisotropy(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_length(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_length(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_detail_spread(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_detail_spread(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_gi_inject(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_gi_inject(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_sky_affect(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_sky_affect(in_env);
}

bool RendererSceneRender::environment_get_volumetric_fog_temporal_reprojection(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_temporal_reprojection(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_temporal_reprojection_amount(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_temporal_reprojection_amount(in_env);
}

float RendererSceneRender::environment_get_volumetric_fog_ambient_inject(RID in_env) const {
	return environment_storage.environment_get_volumetric_fog_ambient_inject(in_env);
}

// GLOW

void RendererSceneRender::environment_set_glow(RID in_env, bool in_enable, Vector<float> in_levels, float in_intensity, float in_strength, float in_mix, float in_bloom_threshold, RenderingSystemEnums::EnvironmentGlowBlendMode in_blend_mode, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, float in_hdr_luminance_cap, float in_glow_map_strength, RID in_glow_map) {
	environment_storage.environment_set_glow(in_env, in_enable, in_levels, in_intensity, in_strength, in_mix, in_bloom_threshold, in_blend_mode, in_hdr_bleed_threshold, in_hdr_bleed_scale, in_hdr_luminance_cap, in_glow_map_strength, in_glow_map);
}

bool RendererSceneRender::environment_get_glow_enabled(RID in_env) const {
	return environment_storage.environment_get_glow_enabled(in_env);
}

Vector<float> RendererSceneRender::environment_get_glow_levels(RID in_env) const {
	return environment_storage.environment_get_glow_levels(in_env);
}

float RendererSceneRender::environment_get_glow_intensity(RID in_env) const {
	return environment_storage.environment_get_glow_intensity(in_env);
}

float RendererSceneRender::environment_get_glow_strength(RID in_env) const {
	return environment_storage.environment_get_glow_strength(in_env);
}

float RendererSceneRender::environment_get_glow_bloom(RID in_env) const {
	return environment_storage.environment_get_glow_bloom(in_env);
}

float RendererSceneRender::environment_get_glow_mix(RID in_env) const {
	return environment_storage.environment_get_glow_mix(in_env);
}

RenderingSystemEnums::EnvironmentGlowBlendMode RendererSceneRender::environment_get_glow_blend_mode(RID in_env) const {
	return environment_storage.environment_get_glow_blend_mode(in_env);
}

float RendererSceneRender::environment_get_glow_hdr_bleed_threshold(RID in_env) const {
	return environment_storage.environment_get_glow_hdr_bleed_threshold(in_env);
}

float RendererSceneRender::environment_get_glow_hdr_luminance_cap(RID in_env) const {
	return environment_storage.environment_get_glow_hdr_luminance_cap(in_env);
}

float RendererSceneRender::environment_get_glow_hdr_bleed_scale(RID in_env) const {
	return environment_storage.environment_get_glow_hdr_bleed_scale(in_env);
}

float RendererSceneRender::environment_get_glow_map_strength(RID in_env) const {
	return environment_storage.environment_get_glow_map_strength(in_env);
}

RID RendererSceneRender::environment_get_glow_map(RID in_env) const {
	return environment_storage.environment_get_glow_map(in_env);
}

// SSR

void RendererSceneRender::environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_int, float in_fade_out, float in_depth_tolerance) {
	environment_storage.environment_set_ssr(in_env, in_enable, in_max_steps, in_fade_int, in_fade_out, in_depth_tolerance);
}

bool RendererSceneRender::environment_get_ssr_enabled(RID in_env) const {
	return environment_storage.environment_get_ssr_enabled(in_env);
}

int RendererSceneRender::environment_get_ssr_max_steps(RID in_env) const {
	return environment_storage.environment_get_ssr_max_steps(in_env);
}

float RendererSceneRender::environment_get_ssr_fade_in(RID in_env) const {
	return environment_storage.environment_get_ssr_fade_in(in_env);
}

float RendererSceneRender::environment_get_ssr_fade_out(RID in_env) const {
	return environment_storage.environment_get_ssr_fade_out(in_env);
}

float RendererSceneRender::environment_get_ssr_depth_tolerance(RID in_env) const {
	return environment_storage.environment_get_ssr_depth_tolerance(in_env);
}

// SSAO

void RendererSceneRender::environment_set_ssao(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_power, float in_detail, float in_horizon, float in_sharpness, float in_light_affect, float in_ao_channel_affect) {
	environment_storage.environment_set_ssao(in_env, in_enable, in_radius, in_intensity, in_power, in_detail, in_horizon, in_sharpness, in_light_affect, in_ao_channel_affect);
}

bool RendererSceneRender::environment_get_ssao_enabled(RID in_env) const {
	return environment_storage.environment_get_ssao_enabled(in_env);
}

float RendererSceneRender::environment_get_ssao_radius(RID in_env) const {
	return environment_storage.environment_get_ssao_radius(in_env);
}

float RendererSceneRender::environment_get_ssao_intensity(RID in_env) const {
	return environment_storage.environment_get_ssao_intensity(in_env);
}

float RendererSceneRender::environment_get_ssao_power(RID in_env) const {
	return environment_storage.environment_get_ssao_power(in_env);
}

float RendererSceneRender::environment_get_ssao_detail(RID in_env) const {
	return environment_storage.environment_get_ssao_detail(in_env);
}

float RendererSceneRender::environment_get_ssao_horizon(RID in_env) const {
	return environment_storage.environment_get_ssao_horizon(in_env);
}

float RendererSceneRender::environment_get_ssao_sharpness(RID in_env) const {
	return environment_storage.environment_get_ssao_sharpness(in_env);
}

float RendererSceneRender::environment_get_ssao_direct_light_affect(RID in_env) const {
	return environment_storage.environment_get_ssao_direct_light_affect(in_env);
}

float RendererSceneRender::environment_get_ssao_ao_channel_affect(RID in_env) const {
	return environment_storage.environment_get_ssao_ao_channel_affect(in_env);
}

// SSIL

void RendererSceneRender::environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection) {
	environment_storage.environment_set_ssil(in_env, in_enable, in_radius, in_intensity, in_sharpness, in_normal_rejection);
}

bool RendererSceneRender::environment_get_ssil_enabled(RID in_env) const {
	return environment_storage.environment_get_ssil_enabled(in_env);
}

float RendererSceneRender::environment_get_ssil_radius(RID in_env) const {
	return environment_storage.environment_get_ssil_radius(in_env);
}

float RendererSceneRender::environment_get_ssil_intensity(RID in_env) const {
	return environment_storage.environment_get_ssil_intensity(in_env);
}

float RendererSceneRender::environment_get_ssil_sharpness(RID in_env) const {
	return environment_storage.environment_get_ssil_sharpness(in_env);
}

float RendererSceneRender::environment_get_ssil_normal_rejection(RID in_env) const {
	return environment_storage.environment_get_ssil_normal_rejection(in_env);
}

// SDFGI

void RendererSceneRender::environment_set_sdfgi(RID in_env, bool in_enable, int in_cascades, float in_min_cell_size, RenderingSystemEnums::EnvironmentSDFGIYScale in_y_scale, bool in_use_occlusion, float in_bounce_feedback, bool in_read_sky, float in_energy, float in_normal_bias, float in_probe_bias) {
	environment_storage.environment_set_sdfgi(in_env, in_enable, in_cascades, in_min_cell_size, in_y_scale, in_use_occlusion, in_bounce_feedback, in_read_sky, in_energy, in_normal_bias, in_probe_bias);
}

bool RendererSceneRender::environment_get_sdfgi_enabled(RID in_env) const {
	return environment_storage.environment_get_sdfgi_enabled(in_env);
}

int RendererSceneRender::environment_get_sdfgi_cascades(RID in_env) const {
	return environment_storage.environment_get_sdfgi_cascades(in_env);
}

float RendererSceneRender::environment_get_sdfgi_min_cell_size(RID in_env) const {
	return environment_storage.environment_get_sdfgi_min_cell_size(in_env);
}

bool RendererSceneRender::environment_get_sdfgi_use_occlusion(RID in_env) const {
	return environment_storage.environment_get_sdfgi_use_occlusion(in_env);
}

float RendererSceneRender::environment_get_sdfgi_bounce_feedback(RID in_env) const {
	return environment_storage.environment_get_sdfgi_bounce_feedback(in_env);
}

bool RendererSceneRender::environment_get_sdfgi_read_sky_light(RID in_env) const {
	return environment_storage.environment_get_sdfgi_read_sky_light(in_env);
}

float RendererSceneRender::environment_get_sdfgi_energy(RID in_env) const {
	return environment_storage.environment_get_sdfgi_energy(in_env);
}

float RendererSceneRender::environment_get_sdfgi_normal_bias(RID in_env) const {
	return environment_storage.environment_get_sdfgi_normal_bias(in_env);
}

float RendererSceneRender::environment_get_sdfgi_probe_bias(RID in_env) const {
	return environment_storage.environment_get_sdfgi_probe_bias(in_env);
}

RenderingSystemEnums::EnvironmentSDFGIYScale RendererSceneRender::environment_get_sdfgi_y_scale(RID in_env) const {
	return environment_storage.environment_get_sdfgi_y_scale(in_env);
}

// Adjustments

void RendererSceneRender::environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction) {
	environment_storage.environment_set_adjustment(in_env, in_enable, in_brightness, in_contrast, in_saturation, in_use_1d_color_correction, in_color_correction);
}

bool RendererSceneRender::environment_get_adjustments_enabled(RID in_env) const {
	return environment_storage.environment_get_adjustments_enabled(in_env);
}

float RendererSceneRender::environment_get_adjustments_brightness(RID in_env) const {
	return environment_storage.environment_get_adjustments_brightness(in_env);
}

float RendererSceneRender::environment_get_adjustments_contrast(RID in_env) const {
	return environment_storage.environment_get_adjustments_contrast(in_env);
}

float RendererSceneRender::environment_get_adjustments_saturation(RID in_env) const {
	return environment_storage.environment_get_adjustments_saturation(in_env);
}

bool RendererSceneRender::environment_get_use_1d_color_correction(RID in_env) const {
	return environment_storage.environment_get_use_1d_color_correction(in_env);
}

RID RendererSceneRender::environment_get_color_correction(RID in_env) const {
	return environment_storage.environment_get_color_correction(in_env);
}
