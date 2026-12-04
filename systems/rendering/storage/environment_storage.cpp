/**************************************************************************/
/*  environment_storage.cpp                                               */

#include "environment_storage.h"

#ifdef DEBUG_ENABLED
#include "core/os/os.h"
#endif

// Storage

RendererEnvironmentStorage *RendererEnvironmentStorage::singleton = nullptr;

RendererEnvironmentStorage::RendererEnvironmentStorage() {
	singleton = this;
}

RendererEnvironmentStorage::~RendererEnvironmentStorage() {
	singleton = nullptr;
}

// Environment

RID RendererEnvironmentStorage::environment_allocate() {
	return environment_owner.allocate_rid();
}

void RendererEnvironmentStorage::environment_initialize(RID in_rid) {
	environment_owner.initialize_rid(in_rid, Environment());
}

void RendererEnvironmentStorage::environment_free(RID in_rid) {
	environment_owner.free(in_rid);
}

// Background

void RendererEnvironmentStorage::environment_set_background(RID in_env, RenderingSystemEnums::EnvironmentBG in_bg) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->background = in_bg;
}

void RendererEnvironmentStorage::environment_set_sky(RID in_env, RID in_sky) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->sky = in_sky;
}

void RendererEnvironmentStorage::environment_set_sky_custom_fov(RID in_env, float in_scale) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->sky_custom_fov = in_scale;
}

void RendererEnvironmentStorage::environment_set_sky_orientation(RID in_env, const Basis &in_orientation) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->sky_orientation = in_orientation;
}

void RendererEnvironmentStorage::environment_set_bg_color(RID in_env, const Color &in_color) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->bg_color = in_color;
}

void RendererEnvironmentStorage::environment_set_bg_energy(RID in_env, float in_multiplier, float in_intensity) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->bg_energy_multiplier = in_multiplier;
	env->bg_intensity = in_intensity;
}

void RendererEnvironmentStorage::environment_set_canvas_max_layer(RID in_env, int in_max_layer) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->canvas_max_layer = in_max_layer;
}

void RendererEnvironmentStorage::environment_set_ambient_light(RID in_env, const Color &in_color, RenderingSystemEnums::EnvironmentAmbientSource in_ambient, float in_energy, float in_sky_contribution, RenderingSystemEnums::EnvironmentReflectionSource in_reflection_source) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->ambient_light = in_color;
	env->ambient_source = in_ambient;
	env->ambient_light_energy = in_energy;
	env->ambient_sky_contribution = in_sky_contribution;
	env->reflection_source = in_reflection_source;
}

RenderingSystemEnums::EnvironmentBG RendererEnvironmentStorage::environment_get_background(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_BG_CLEAR_COLOR);
	return env->background;
}

RID RendererEnvironmentStorage::environment_get_sky(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RID());
	return env->sky;
}

float RendererEnvironmentStorage::environment_get_sky_custom_fov(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->sky_custom_fov;
}

Basis RendererEnvironmentStorage::environment_get_sky_orientation(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Basis());
	return env->sky_orientation;
}

Color RendererEnvironmentStorage::environment_get_bg_color(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Color());
	return env->bg_color;
}

float RendererEnvironmentStorage::environment_get_bg_energy_multiplier(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->bg_energy_multiplier;
}

float RendererEnvironmentStorage::environment_get_bg_intensity(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->bg_intensity;
}

int RendererEnvironmentStorage::environment_get_canvas_max_layer(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0);
	return env->canvas_max_layer;
}

RenderingSystemEnums::EnvironmentAmbientSource RendererEnvironmentStorage::environment_get_ambient_source(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG);
	return env->ambient_source;
}

Color RendererEnvironmentStorage::environment_get_ambient_light(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Color());
	return env->ambient_light;
}

float RendererEnvironmentStorage::environment_get_ambient_light_energy(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->ambient_light_energy;
}

float RendererEnvironmentStorage::environment_get_ambient_sky_contribution(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->ambient_sky_contribution;
}

RenderingSystemEnums::EnvironmentReflectionSource RendererEnvironmentStorage::environment_get_reflection_source(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG);
	return env->reflection_source;
}

void RendererEnvironmentStorage::environment_set_camera_feed_id(RID in_env, int in_camera_feed_id) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->camera_feed_id = in_camera_feed_id;
}

int RendererEnvironmentStorage::environment_get_camera_feed_id(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, -1);
	return env->camera_feed_id;
}

// Tonemap

void RendererEnvironmentStorage::environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->exposure = in_exposure;
	env->tone_mapper = in_tone_mapper;
	env->white = in_white;
}

RenderingSystemEnums::EnvironmentToneMapper RendererEnvironmentStorage::environment_get_tone_mapper(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR);
	return env->tone_mapper;
}

float RendererEnvironmentStorage::environment_get_exposure(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->exposure;
}

float RendererEnvironmentStorage::environment_get_white(RID in_env, bool in_limit_agx_white, float in_output_max_value) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);

	// Glow with screen blend mode does not work when white < 1.0, so make sure
	// it is at least 1.0 for all tonemappers:
	if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR) {
		return in_output_max_value;
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_FILMIC || env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_ACES) {
		// Filmic and ACES only support SDR; their white is stable regardless
		// of output_max_value.
		return MAX(1.0, env->white);
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_AGX) {
		// AgX works best with a high white. 2.0 is the minimum required for
		// good behavior with Mobile rendering method.
		if (in_limit_agx_white) {
			return 2.0;
		} else {
			float agx_white = MAX(2.0, env->white);
			// Instead of constraining by matching the output_max_value, constrain
			// by multiplying to ensure the desired non-uniform scaling behavior
			// is maintained in the shoulder.
			return agx_white * in_output_max_value;
		}
	} else { // Reinhard
		// The Reinhard tonemapper is not designed to have a white parameter
		// that is less than the output max value. This is especially important
		// in the variable Extended Dynamic Range (EDR) paradigm where the
		// output max value may change to be greater or less than the white
		// parameter, depending on the available dynamic range.
		return MAX(in_output_max_value, env->white);
	}
}

void RendererEnvironmentStorage::environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->tonemap_agx_contrast = in_agx_contrast;
}

float RendererEnvironmentStorage::environment_get_tonemap_agx_contrast(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->tonemap_agx_contrast;
}

RendererEnvironmentStorage::TonemapParameters RendererEnvironmentStorage::environment_get_tonemap_parameters(RID in_env, bool in_limit_agx_white, float in_output_max_value) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, TonemapParameters());

	float white = environment_get_white(in_env, in_limit_agx_white, in_output_max_value);
	TonemapParameters tonemap_parameters = TonemapParameters();

	if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_LINEAR) {
		// Linear has no tonemapping parameters
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_REINHARD) {
		tonemap_parameters.white_squared = (white * white) / in_output_max_value;
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_FILMIC) {
		// These constants must match those in the shader code.
		// exposure_bias: Input scale (color *= bias, white *= bias) to make the brightness consistent with other tonemappers
		// also useful to scale the input to the range that the tonemapper is designed for (some require very high input values).
		// Has no effect on the curve's general shape or visual properties.
		const float exposure_bias = 2.0f;
		const float A = 0.22f * exposure_bias * exposure_bias; // bias baked into constants for performance
		const float B = 0.30f * exposure_bias;
		const float C = 0.10f;
		const float D = 0.20f;
		const float E = 0.01f;
		const float F = 0.30f;

		tonemap_parameters.white_tonemapped = ((white * (A * white + C * B) + D * E) / (white * (A * white + B) + D * F)) - E / F;
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_ACES) {
		// These constants must match those in the shader code.
		const float exposure_bias = 1.8f;
		const float A = 0.0245786f;
		const float B = 0.000090537f;
		const float C = 0.983729f;
		const float D = 0.432951f;
		const float E = 0.238081f;

		white *= exposure_bias;
		float white_tonemapped = (white * (white + A) - B) / (white * (C * white + D) + E);
		tonemap_parameters.white_tonemapped = white_tonemapped;
	} else if (env->tone_mapper == RenderingSystemEnums::ENV_TONE_MAPPER_AGX) {
		// Calculate allenwp tonemapping curve parameters on the CPU to improve shader performance.
		// Source and details: https://allenwp.com/blog/2025/05/29/allenwp-tonemapping-curve/

		// These constants must match the those in the shader code.
		// 18% "middle gray" is perceptually 50% of the brightness of reference white.
		const float awp_crossover_point = 0.18;
		// When output_max_value and/or awp_crossover_point are no longer constant, awp_shoulder_max can
		// be calculated on the CPU and passed in as tonemap_parameters.tonemap_e.
		const float awp_shoulder_max = in_output_max_value - awp_crossover_point;

		float awp_high_clip = white;

		// awp_toe_a is a solution generated by Mathematica that ensures intersection at awp_crossover_point.
		float awp_toe_a = ((1.0 / awp_crossover_point) - 1.0) * pow(awp_crossover_point, env->tonemap_agx_contrast);
		// Slope formula is simply the derivative of the toe function with an input of awp_crossover_point.
		float awp_slope_denom = pow(awp_crossover_point, env->tonemap_agx_contrast) + awp_toe_a;
		float awp_slope = (env->tonemap_agx_contrast * pow(awp_crossover_point, env->tonemap_agx_contrast - 1.0) * awp_toe_a) / (awp_slope_denom * awp_slope_denom);

		float awp_w = awp_high_clip - awp_crossover_point;
		awp_w = awp_w * awp_w;
		awp_w = awp_w / awp_shoulder_max;
		awp_w = awp_w * awp_slope;

		tonemap_parameters.awp_contrast = env->tonemap_agx_contrast;
		tonemap_parameters.awp_toe_a = awp_toe_a;
		tonemap_parameters.awp_slope = awp_slope;
		tonemap_parameters.awp_w = awp_w;
	}

	return tonemap_parameters;
}

// Fog

void RendererEnvironmentStorage::environment_set_fog(RID in_env, bool in_enable, const Color &in_light_color, float in_light_energy, float in_sun_scatter, float in_density, float in_height_arg, float in_height_density, float in_fog_aerial_perspective, float in_sky_affect, RenderingSystemEnums::EnvironmentFogMode in_mode) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->fog_enabled = in_enable;
	env->fog_mode = in_mode;
	env->fog_light_color = in_light_color;
	env->fog_light_energy = in_light_energy;
	env->fog_sun_scatter = in_sun_scatter;
	env->fog_density = in_density;
	env->fog_height = in_height_arg;
	env->fog_height_density = in_height_density;
	env->fog_aerial_perspective = in_fog_aerial_perspective;
	env->fog_sky_affect = in_sky_affect;
}

bool RendererEnvironmentStorage::environment_get_fog_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->fog_enabled;
}

RenderingSystemEnums::EnvironmentFogMode RendererEnvironmentStorage::environment_get_fog_mode(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_FOG_MODE_EXPONENTIAL);
	return env->fog_mode;
}

Color RendererEnvironmentStorage::environment_get_fog_light_color(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Color(0.5, 0.6, 0.7));
	return env->fog_light_color;
}

float RendererEnvironmentStorage::environment_get_fog_light_energy(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->fog_light_energy;
}

float RendererEnvironmentStorage::environment_get_fog_sun_scatter(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_sun_scatter;
}

float RendererEnvironmentStorage::environment_get_fog_density(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.001);
	return env->fog_density;
}

float RendererEnvironmentStorage::environment_get_fog_height(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_height;
}

float RendererEnvironmentStorage::environment_get_fog_height_density(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_height_density;
}

float RendererEnvironmentStorage::environment_get_fog_aerial_perspective(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_aerial_perspective;
}

float RendererEnvironmentStorage::environment_get_fog_sky_affect(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_sky_affect;
}

// Depth Fog

void RendererEnvironmentStorage::environment_set_fog_depth(RID in_env, float in_curve, float in_begin, float in_end_arg) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	env->fog_depth_curve = in_curve;
	env->fog_depth_begin = in_begin;
	env->fog_depth_end = in_end_arg;
}

float RendererEnvironmentStorage::environment_get_fog_depth_curve(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_depth_curve;
}

float RendererEnvironmentStorage::environment_get_fog_depth_begin(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_depth_begin;
}

float RendererEnvironmentStorage::environment_get_fog_depth_end(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->fog_depth_end;
}

// Volumetric Fog

void RendererEnvironmentStorage::environment_set_volumetric_fog(RID in_env, bool in_enable, float in_density, const Color &in_albedo, const Color &in_emission, float in_emission_energy, float in_anisotropy, float in_length_arg, float in_detail_spread, float in_gi_inject, bool in_temporal_reprojection, float in_temporal_reprojection_amount, float in_ambient_inject, float in_sky_affect) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() != "forward_plus" && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("Volumetric fog is only available when using the Forward+ renderer.");
	}
#endif
	env->volumetric_fog_enabled = in_enable;
	env->volumetric_fog_density = in_density;
	env->volumetric_fog_scattering = in_albedo;
	env->volumetric_fog_emission = in_emission;
	env->volumetric_fog_emission_energy = in_emission_energy;
	env->volumetric_fog_anisotropy = in_anisotropy;
	env->volumetric_fog_length = in_length_arg;
	env->volumetric_fog_detail_spread = in_detail_spread;
	env->volumetric_fog_gi_inject = in_gi_inject;
	env->volumetric_fog_temporal_reprojection = in_temporal_reprojection;
	env->volumetric_fog_temporal_reprojection_amount = in_temporal_reprojection_amount;
	env->volumetric_fog_ambient_inject = in_ambient_inject;
	env->volumetric_fog_sky_affect = in_sky_affect;
}

bool RendererEnvironmentStorage::environment_get_volumetric_fog_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->volumetric_fog_enabled;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_density(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.01);
	return env->volumetric_fog_density;
}

Color RendererEnvironmentStorage::environment_get_volumetric_fog_scattering(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Color(1, 1, 1));
	return env->volumetric_fog_scattering;
}

Color RendererEnvironmentStorage::environment_get_volumetric_fog_emission(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Color(0, 0, 0));
	return env->volumetric_fog_emission;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_emission_energy(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->volumetric_fog_emission_energy;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_anisotropy(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.2);
	return env->volumetric_fog_anisotropy;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_length(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 64.0);
	return env->volumetric_fog_length;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_detail_spread(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 2.0);
	return env->volumetric_fog_detail_spread;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_gi_inject(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->volumetric_fog_gi_inject;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_sky_affect(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->volumetric_fog_sky_affect;
}

bool RendererEnvironmentStorage::environment_get_volumetric_fog_temporal_reprojection(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, true);
	return env->volumetric_fog_temporal_reprojection;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_temporal_reprojection_amount(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.9);
	return env->volumetric_fog_temporal_reprojection_amount;
}

float RendererEnvironmentStorage::environment_get_volumetric_fog_ambient_inject(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->volumetric_fog_ambient_inject;
}

// GLOW

void RendererEnvironmentStorage::environment_set_glow(RID in_env, bool in_enable, Vector<float> in_levels, float in_intensity, float in_strength, float in_mix, float in_bloom_threshold, RenderingSystemEnums::EnvironmentGlowBlendMode in_blend_mode, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, float in_hdr_luminance_cap, float in_glow_map_strength, RID in_glow_map) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
	RETURN_IF_MSG(in_levels.size() != 7, "Size of array of glow levels must be 7");
	env->glow_enabled = in_enable;
	env->glow_levels = in_levels;
	env->glow_intensity = in_intensity;
	env->glow_strength = in_strength;
	env->glow_mix = in_mix;
	env->glow_bloom = in_bloom_threshold;
	env->glow_blend_mode = in_blend_mode;
	env->glow_hdr_bleed_threshold = in_hdr_bleed_threshold;
	env->glow_hdr_bleed_scale = in_hdr_bleed_scale;
	env->glow_hdr_luminance_cap = in_hdr_luminance_cap;
	env->glow_map_strength = in_glow_map_strength;
	env->glow_map = in_glow_map;
}

bool RendererEnvironmentStorage::environment_get_glow_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->glow_enabled;
}

Vector<float> RendererEnvironmentStorage::environment_get_glow_levels(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, Vector<float>());
	return env->glow_levels;
}

float RendererEnvironmentStorage::environment_get_glow_intensity(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.3);
	return env->glow_intensity;
}

float RendererEnvironmentStorage::environment_get_glow_strength(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->glow_strength;
}

float RendererEnvironmentStorage::environment_get_glow_bloom(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->glow_bloom;
}

float RendererEnvironmentStorage::environment_get_glow_mix(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.01);
	return env->glow_mix;
}

RenderingSystemEnums::EnvironmentGlowBlendMode RendererEnvironmentStorage::environment_get_glow_blend_mode(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_GLOW_BLEND_MODE_SCREEN);
	return env->glow_blend_mode;
}

float RendererEnvironmentStorage::environment_get_glow_hdr_bleed_threshold(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->glow_hdr_bleed_threshold;
}

float RendererEnvironmentStorage::environment_get_glow_hdr_luminance_cap(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 12.0);
	return env->glow_hdr_luminance_cap;
}

float RendererEnvironmentStorage::environment_get_glow_hdr_bleed_scale(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 2.0);
	return env->glow_hdr_bleed_scale;
}

float RendererEnvironmentStorage::environment_get_glow_map_strength(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->glow_map_strength;
}

RID RendererEnvironmentStorage::environment_get_glow_map(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RID());
	return env->glow_map;
}

// SSR

void RendererEnvironmentStorage::environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_int, float in_fade_out, float in_depth_tolerance) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() != "forward_plus" && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("Screen-space reflections (SSR) are only available when using the Forward+ renderer.");
	}
#endif
	env->ssr_enabled = in_enable;
	env->ssr_max_steps = in_max_steps;
	env->ssr_fade_in = in_fade_int;
	env->ssr_fade_out = in_fade_out;
	env->ssr_depth_tolerance = in_depth_tolerance;
}

bool RendererEnvironmentStorage::environment_get_ssr_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->ssr_enabled;
}

int RendererEnvironmentStorage::environment_get_ssr_max_steps(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 64);
	return env->ssr_max_steps;
}

float RendererEnvironmentStorage::environment_get_ssr_fade_in(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.15);
	return env->ssr_fade_in;
}

float RendererEnvironmentStorage::environment_get_ssr_fade_out(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 2.0);
	return env->ssr_fade_out;
}

float RendererEnvironmentStorage::environment_get_ssr_depth_tolerance(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.5);
	return env->ssr_depth_tolerance;
}

// SSAO

void RendererEnvironmentStorage::environment_set_ssao(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_power, float in_detail, float in_horizon, float in_sharpness, float in_light_affect, float in_ao_channel_affect) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() == "mobile" && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("Screen-space ambient occlusion (SSAO) is only available when using the Forward+ or Compatibility renderers.");
	}
#endif
	env->ssao_enabled = in_enable;
	env->ssao_radius = in_radius;
	env->ssao_intensity = in_intensity;
	env->ssao_power = in_power;
	env->ssao_detail = in_detail;
	env->ssao_horizon = in_horizon;
	env->ssao_sharpness = in_sharpness;
	env->ssao_direct_light_affect = in_light_affect;
	env->ssao_ao_channel_affect = in_ao_channel_affect;
}

bool RendererEnvironmentStorage::environment_get_ssao_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->ssao_enabled;
}

float RendererEnvironmentStorage::environment_get_ssao_radius(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->ssao_radius;
}

float RendererEnvironmentStorage::environment_get_ssao_intensity(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 2.0);
	return env->ssao_intensity;
}

float RendererEnvironmentStorage::environment_get_ssao_power(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.5);
	return env->ssao_power;
}

float RendererEnvironmentStorage::environment_get_ssao_detail(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.5);
	return env->ssao_detail;
}

float RendererEnvironmentStorage::environment_get_ssao_horizon(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.06);
	return env->ssao_horizon;
}

float RendererEnvironmentStorage::environment_get_ssao_sharpness(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.98);
	return env->ssao_sharpness;
}

float RendererEnvironmentStorage::environment_get_ssao_direct_light_affect(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->ssao_direct_light_affect;
}

float RendererEnvironmentStorage::environment_get_ssao_ao_channel_affect(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.0);
	return env->ssao_ao_channel_affect;
}

// SSIL

void RendererEnvironmentStorage::environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() != "forward_plus" && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("Screen-space indirect lighting (SSIL) is only available when using the Forward+ renderer.");
	}
#endif
	env->ssil_enabled = in_enable;
	env->ssil_radius = in_radius;
	env->ssil_intensity = in_intensity;
	env->ssil_sharpness = in_sharpness;
	env->ssil_normal_rejection = in_normal_rejection;
}

bool RendererEnvironmentStorage::environment_get_ssil_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->ssil_enabled;
}

float RendererEnvironmentStorage::environment_get_ssil_radius(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 5.0);
	return env->ssil_radius;
}

float RendererEnvironmentStorage::environment_get_ssil_intensity(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->ssil_intensity;
}

float RendererEnvironmentStorage::environment_get_ssil_sharpness(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.98);
	return env->ssil_sharpness;
}

float RendererEnvironmentStorage::environment_get_ssil_normal_rejection(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->ssil_normal_rejection;
}

// SDFGI

void RendererEnvironmentStorage::environment_set_sdfgi(RID in_env, bool in_enable, int in_cascades, float in_min_cell_size, RenderingSystemEnums::EnvironmentSDFGIYScale in_y_scale, bool in_use_occlusion, float in_bounce_feedback, bool in_read_sky, float in_energy, float in_normal_bias, float in_probe_bias) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);
#ifdef DEBUG_ENABLED
	if (OS::get_singleton()->get_current_rendering_method() != "forward_plus" && in_enable) {
		PRINT_EDITOR_WARNING_ONCE("SDFGI is only available when using the Forward+ renderer.");
	}
#endif
	env->sdfgi_enabled = in_enable;
	env->sdfgi_cascades = in_cascades;
	env->sdfgi_min_cell_size = in_min_cell_size;
	env->sdfgi_use_occlusion = in_use_occlusion;
	env->sdfgi_bounce_feedback = in_bounce_feedback;
	env->sdfgi_read_sky_light = in_read_sky;
	env->sdfgi_energy = in_energy;
	env->sdfgi_normal_bias = in_normal_bias;
	env->sdfgi_probe_bias = in_probe_bias;
	env->sdfgi_y_scale = in_y_scale;
}

bool RendererEnvironmentStorage::environment_get_sdfgi_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->sdfgi_enabled;
}

int RendererEnvironmentStorage::environment_get_sdfgi_cascades(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 4);
	return env->sdfgi_cascades;
}

float RendererEnvironmentStorage::environment_get_sdfgi_min_cell_size(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.2);
	return env->sdfgi_min_cell_size;
}

bool RendererEnvironmentStorage::environment_get_sdfgi_use_occlusion(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->sdfgi_use_occlusion;
}

float RendererEnvironmentStorage::environment_get_sdfgi_bounce_feedback(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 0.5);
	return env->sdfgi_bounce_feedback;
}

bool RendererEnvironmentStorage::environment_get_sdfgi_read_sky_light(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, true);
	return env->sdfgi_read_sky_light;
}

float RendererEnvironmentStorage::environment_get_sdfgi_energy(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->sdfgi_energy;
}

float RendererEnvironmentStorage::environment_get_sdfgi_normal_bias(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.1);
	return env->sdfgi_normal_bias;
}

float RendererEnvironmentStorage::environment_get_sdfgi_probe_bias(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.1);
	return env->sdfgi_probe_bias;
}

RenderingSystemEnums::EnvironmentSDFGIYScale RendererEnvironmentStorage::environment_get_sdfgi_y_scale(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RenderingSystemEnums::ENV_SDFGI_Y_SCALE_75_PERCENT);
	return env->sdfgi_y_scale;
}

// Adjustments

void RendererEnvironmentStorage::environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction) {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_IF_NULL(env);

	env->adjustments_enabled = in_enable;
	// Scale brightness via the nonlinear sRGB transfer function to provide a
	// somewhat perceptually uniform brightness adjustment.
	env->adjustments_brightness = in_brightness < 0.04045f ? in_brightness * (1.0f / 12.92f) : Math::pow(float((in_brightness + 0.055f) * (1.0f / (1.055f))), 2.4f);
	env->adjustments_contrast = in_contrast;
	env->adjustments_saturation = in_saturation;
	env->use_1d_color_correction = in_use_1d_color_correction;
	env->color_correction = in_color_correction;
}

bool RendererEnvironmentStorage::environment_get_adjustments_enabled(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->adjustments_enabled;
}

float RendererEnvironmentStorage::environment_get_adjustments_brightness(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->adjustments_brightness;
}

float RendererEnvironmentStorage::environment_get_adjustments_contrast(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->adjustments_contrast;
}

float RendererEnvironmentStorage::environment_get_adjustments_saturation(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, 1.0);
	return env->adjustments_saturation;
}

bool RendererEnvironmentStorage::environment_get_use_1d_color_correction(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, false);
	return env->use_1d_color_correction;
}

RID RendererEnvironmentStorage::environment_get_color_correction(RID in_env) const {
	Environment *env = environment_owner.get_or_null(in_env);
	RETURN_VALUE_IF_NULL(env, RID());
	return env->color_correction;
}
