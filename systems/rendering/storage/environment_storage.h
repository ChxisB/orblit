/**************************************************************************/
/*  environment_storage.h                                                 */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/rendering_system_enums.h"

class RendererEnvironmentStorage {
public:
	union TonemapParameters {
		// Shader vec4:
		float tonemapper_params[4];

		// Reinhard:
		struct {
			float white_squared;
		};

		// Filmic and ACES:
		struct {
			float white_tonemapped;
		};

		// AgX:
		struct {
			float awp_contrast;
			float awp_toe_a;
			float awp_slope;
			float awp_w;
		};
	};

private:
	static RendererEnvironmentStorage *singleton;

	// Environment
	struct Environment {
		// Note, we capture and store all environment parameters received from Orblit here.
		// Not all renderers support all effects and should just ignore the bits they don't support.

		// Background
		RenderingSystemEnums::EnvironmentBG background = RenderingSystemEnums::ENV_BG_CLEAR_COLOR;
		RID sky;
		float sky_custom_fov = 0.0;
		Basis sky_orientation;
		Color bg_color;
		float bg_energy_multiplier = 1.0;
		float bg_intensity = 1.0; // Measured in nits or candela/m^2. Default to 1.0 so this doesn't impact rendering when Physical Light Units disabled.
		int canvas_max_layer = 0;
		RenderingSystemEnums::EnvironmentAmbientSource ambient_source = RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG;
		Color ambient_light;
		float ambient_light_energy = 1.0;
		float ambient_sky_contribution = 1.0;
		RenderingSystemEnums::EnvironmentReflectionSource reflection_source = RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG;
		int camera_feed_id = 0;

		// Tonemap
		RenderingSystemEnums::EnvironmentToneMapper tone_mapper;
		float exposure = 1.0;
		float white = 1.0;
		float tonemap_agx_contrast = 1.25; // Default to approximately Blender's AgX contrast
		float max_value = 1.0;

		// Fog
		bool fog_enabled = false;
		RenderingSystemEnums::EnvironmentFogMode fog_mode = RenderingSystemEnums::EnvironmentFogMode::ENV_FOG_MODE_EXPONENTIAL;
		Color fog_light_color = Color(0.518, 0.553, 0.608);
		float fog_light_energy = 1.0;
		float fog_sun_scatter = 0.0;
		float fog_density = 0.01;
		float fog_sky_affect = 1.0;
		float fog_height = 0.0;
		float fog_height_density = 0.0; //can be negative to invert effect
		float fog_aerial_perspective = 0.0;

		// Depth Fog
		float fog_depth_curve = 1.0;
		float fog_depth_begin = 10.0;
		float fog_depth_end = 100.0;

		// Volumetric Fog
		bool volumetric_fog_enabled = false;
		float volumetric_fog_density = 0.01;
		Color volumetric_fog_scattering = Color(1, 1, 1);
		Color volumetric_fog_emission = Color(0, 0, 0);
		float volumetric_fog_emission_energy = 0.0;
		float volumetric_fog_anisotropy = 0.2;
		float volumetric_fog_length = 64.0;
		float volumetric_fog_detail_spread = 2.0;
		float volumetric_fog_gi_inject = 1.0;
		float volumetric_fog_ambient_inject = 0.0;
		float volumetric_fog_sky_affect = 1.0;
		bool volumetric_fog_temporal_reprojection = true;
		float volumetric_fog_temporal_reprojection_amount = 0.9;

		// Glow
		bool glow_enabled = false;
		Vector<float> glow_levels;
		float glow_intensity = 0.3;
		float glow_strength = 1.0;
		float glow_bloom = 0.0;
		float glow_mix = 0.01;
		RenderingSystemEnums::EnvironmentGlowBlendMode glow_blend_mode = RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SCREEN;
		float glow_hdr_bleed_threshold = 1.0;
		float glow_hdr_luminance_cap = 12.0;
		float glow_hdr_bleed_scale = 2.0;
		float glow_map_strength = 0.0f; // 1.0f in GLES3 ??
		RID glow_map;

		// SSR
		bool ssr_enabled = false;
		int ssr_max_steps = 64;
		float ssr_fade_in = 0.15;
		float ssr_fade_out = 2.0;
		float ssr_depth_tolerance = 0.5;

		// SSAO
		bool ssao_enabled = false;
		float ssao_radius = 1.0;
		float ssao_intensity = 2.0;
		float ssao_power = 1.5;
		float ssao_detail = 0.5;
		float ssao_horizon = 0.06;
		float ssao_sharpness = 0.98;
		float ssao_direct_light_affect = 0.0;
		float ssao_ao_channel_affect = 0.0;

		// SSIL
		bool ssil_enabled = false;
		float ssil_radius = 5.0;
		float ssil_intensity = 1.0;
		float ssil_sharpness = 0.98;
		float ssil_normal_rejection = 1.0;

		// SDFGI
		bool sdfgi_enabled = false;
		int sdfgi_cascades = 4;
		float sdfgi_min_cell_size = 0.2;
		bool sdfgi_use_occlusion = false;
		float sdfgi_bounce_feedback = 0.5;
		bool sdfgi_read_sky_light = true;
		float sdfgi_energy = 1.0;
		float sdfgi_normal_bias = 1.1;
		float sdfgi_probe_bias = 1.1;
		RenderingSystemEnums::EnvironmentSDFGIYScale sdfgi_y_scale = RenderingSystemEnums::ENV_SDFGI_Y_SCALE_75_PERCENT;

		// Adjustments
		bool adjustments_enabled = false;
		float adjustments_brightness = 1.0f;
		float adjustments_contrast = 1.0f;
		float adjustments_saturation = 1.0f;
		bool use_1d_color_correction = false;
		RID color_correction;
	};

	mutable RID_Owner<Environment, true> environment_owner;

public:
	static RendererEnvironmentStorage *get_singleton() { return singleton; }

	RendererEnvironmentStorage();
	virtual ~RendererEnvironmentStorage();

	// Environment
	RID environment_allocate();
	void environment_initialize(RID in_rid);
	void environment_free(RID in_rid);

	bool is_environment(RID in_environment) const {
		return environment_owner.owns(in_environment);
	}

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
	int environment_get_camera_feed_id(RID in_env) const;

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

	// Tonemap
	void environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white);
	RenderingSystemEnums::EnvironmentToneMapper environment_get_tone_mapper(RID in_env) const;
	float environment_get_exposure(RID in_env) const;
	float environment_get_white(RID in_env, bool in_limit_agx_white, float in_output_max_value) const;
	void environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast);
	float environment_get_tonemap_agx_contrast(RID in_env) const;
	TonemapParameters environment_get_tonemap_parameters(RID in_env, bool in_limit_agx_white, float in_output_max_value) const;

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

	// SSR
	void environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_int, float in_fade_out, float in_depth_tolerance);
	bool environment_get_ssr_enabled(RID in_env) const;
	int environment_get_ssr_max_steps(RID in_env) const;
	float environment_get_ssr_fade_in(RID in_env) const;
	float environment_get_ssr_fade_out(RID in_env) const;
	float environment_get_ssr_depth_tolerance(RID in_env) const;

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

	// SSIL
	void environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection);
	bool environment_get_ssil_enabled(RID in_env) const;
	float environment_get_ssil_radius(RID in_env) const;
	float environment_get_ssil_intensity(RID in_env) const;
	float environment_get_ssil_sharpness(RID in_env) const;
	float environment_get_ssil_normal_rejection(RID in_env) const;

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

	// Adjustment
	void environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction);
	bool environment_get_adjustments_enabled(RID in_env) const;
	float environment_get_adjustments_brightness(RID in_env) const;
	float environment_get_adjustments_contrast(RID in_env) const;
	float environment_get_adjustments_saturation(RID in_env) const;
	bool environment_get_use_1d_color_correction(RID in_env) const;
	RID environment_get_color_correction(RID in_env) const;
};
