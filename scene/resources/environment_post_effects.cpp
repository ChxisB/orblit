/**************************************************************************/
/*  environment_post_effects.cpp                                          */

// The screen effects of an Environment: reflections, occlusion, indirect and
// global illumination, glow and color grading.

#include "core/object/callable_mp.h"
#include "scene/resources/environment.h"
#include "scene/resources/gradient_texture.h"
#include "systems/rendering/rendering_system.h"

// How many of the smallest cells the first distance field cascade reaches.
static constexpr int ENVIRONMENT_SDFGI_CASCADE_CELLS = 64;

// Shares that add up to one, so only the balance between levels matters.
static Vector<float> _environment_glow_shares(const Vector<float> &in_levels) {
	float total = 0.0;
	for (int i = 0; i < in_levels.size(); i++) {
		total += in_levels[i];
	}
	Vector<float> shares;
	shares.resize(RenderingSystemEnums::MAX_GLOW_LEVELS);
	for (int i = 0; i < in_levels.size(); i++) {
		shares.write[i] = in_levels[i] / total;
	}
	return shares;
}

void Environment::set_ssr_enabled(bool in_enabled) {
	ssr.enabled = in_enabled;
	_update_ssr();
}

void Environment::set_ssr_max_steps(int in_steps) {
	ssr.max_steps = in_steps;
	_update_ssr();
}

void Environment::set_ssr_fade_in(float in_fade_in) {
	ssr.fade_in = MAX(in_fade_in, 0.0f);
	_update_ssr();
}

void Environment::set_ssr_fade_out(float in_fade_out) {
	ssr.fade_out = MAX(in_fade_out, 0.0f);
	_update_ssr();
}

void Environment::set_ssr_depth_tolerance(float in_depth_tolerance) {
	ssr.depth_tolerance = in_depth_tolerance;
	_update_ssr();
}

void Environment::_update_ssr() {
	RS::get_singleton()->environment_set_ssr(environment, ssr.enabled, ssr.max_steps,
			ssr.fade_in, ssr.fade_out, ssr.depth_tolerance);
}

void Environment::set_ssao_enabled(bool in_enabled) {
	ssao.enabled = in_enabled;
	_update_ssao();
}

void Environment::set_ssao_radius(float in_radius) {
	ssao.radius = in_radius;
	_update_ssao();
}

void Environment::set_ssao_intensity(float in_intensity) {
	ssao.intensity = in_intensity;
	_update_ssao();
}

void Environment::set_ssao_power(float in_power) {
	ssao.power = in_power;
	_update_ssao();
}

void Environment::set_ssao_detail(float in_detail) {
	ssao.detail = in_detail;
	_update_ssao();
}

void Environment::set_ssao_horizon(float in_horizon) {
	ssao.horizon = in_horizon;
	_update_ssao();
}

void Environment::set_ssao_sharpness(float in_sharpness) {
	ssao.sharpness = in_sharpness;
	_update_ssao();
}

void Environment::set_ssao_direct_light_affect(float in_direct_light_affect) {
	ssao.direct_light_affect = in_direct_light_affect;
	_update_ssao();
}

void Environment::set_ssao_ao_channel_affect(float in_ao_channel_affect) {
	ssao.ao_channel_affect = in_ao_channel_affect;
	_update_ssao();
}

void Environment::_update_ssao() {
	RS::get_singleton()->environment_set_ssao(environment, ssao.enabled, ssao.radius, ssao.intensity,
			ssao.power, ssao.detail, ssao.horizon, ssao.sharpness,
			ssao.direct_light_affect, ssao.ao_channel_affect);
}

void Environment::set_ssil_enabled(bool in_enabled) {
	ssil.enabled = in_enabled;
	_update_ssil();
}

void Environment::set_ssil_radius(float in_radius) {
	ssil.radius = in_radius;
	_update_ssil();
}

void Environment::set_ssil_intensity(float in_intensity) {
	ssil.intensity = in_intensity;
	_update_ssil();
}

void Environment::set_ssil_sharpness(float in_sharpness) {
	ssil.sharpness = in_sharpness;
	_update_ssil();
}

void Environment::set_ssil_normal_rejection(float in_normal_rejection) {
	ssil.normal_rejection = in_normal_rejection;
	_update_ssil();
}

void Environment::_update_ssil() {
	RS::get_singleton()->environment_set_ssil(environment, ssil.enabled, ssil.radius, ssil.intensity,
			ssil.sharpness, ssil.normal_rejection);
}

void Environment::set_sdfgi_enabled(bool in_enabled) {
	sdfgi.enabled = in_enabled;
	_update_sdfgi();
}

void Environment::set_sdfgi_cascades(int in_cascades) {
	RETURN_IF_MSG(in_cascades < 1 || in_cascades > 8, "Invalid number of SDFGI cascades (must be between 1 and 8).");
	sdfgi.cascades = in_cascades;
	_update_sdfgi();
}

void Environment::set_sdfgi_min_cell_size(float in_size_arg) {
	sdfgi.min_cell_size = in_size_arg;
	_update_sdfgi();
}

// Every further cascade has cells twice as large, so it reaches twice as far.
void Environment::set_sdfgi_max_distance(float in_distance) {
	set_sdfgi_min_cell_size(in_distance / float(ENVIRONMENT_SDFGI_CASCADE_CELLS << sdfgi.cascades));
}

float Environment::get_sdfgi_max_distance() const {
	return sdfgi.min_cell_size * float(ENVIRONMENT_SDFGI_CASCADE_CELLS << sdfgi.cascades);
}

void Environment::set_sdfgi_cascade0_distance(float in_distance) {
	set_sdfgi_min_cell_size(in_distance / float(ENVIRONMENT_SDFGI_CASCADE_CELLS));
}

float Environment::get_sdfgi_cascade0_distance() const {
	return sdfgi.min_cell_size * float(ENVIRONMENT_SDFGI_CASCADE_CELLS);
}

void Environment::set_sdfgi_y_scale(SDFGIYScale in_y_scale) {
	sdfgi.y_scale = in_y_scale;
	_update_sdfgi();
}

void Environment::set_sdfgi_use_occlusion(bool in_enabled) {
	sdfgi.use_occlusion = in_enabled;
	_update_sdfgi();
}

void Environment::set_sdfgi_bounce_feedback(float in_amount) {
	sdfgi.bounce_feedback = in_amount;
	_update_sdfgi();
}

void Environment::set_sdfgi_read_sky_light(bool in_enabled) {
	sdfgi.read_sky_light = in_enabled;
	_update_sdfgi();
}

void Environment::set_sdfgi_energy(float in_energy) {
	sdfgi.energy = in_energy;
	_update_sdfgi();
}

void Environment::set_sdfgi_normal_bias(float in_bias) {
	sdfgi.normal_bias = in_bias;
	_update_sdfgi();
}

void Environment::set_sdfgi_probe_bias(float in_bias) {
	sdfgi.probe_bias = in_bias;
	_update_sdfgi();
}

void Environment::_update_sdfgi() {
	RS::get_singleton()->environment_set_sdfgi(environment, sdfgi.enabled, sdfgi.cascades, sdfgi.min_cell_size,
			RenderingSystemEnums::EnvironmentSDFGIYScale(sdfgi.y_scale), sdfgi.use_occlusion,
			sdfgi.bounce_feedback, sdfgi.read_sky_light, sdfgi.energy,
			sdfgi.normal_bias, sdfgi.probe_bias);
}

void Environment::set_glow_enabled(bool in_enabled) {
	glow.enabled = in_enabled;
	_update_glow();
}

void Environment::set_glow_level(int in_level, float in_intensity) {
	RETURN_IF_BAD_INDEX(in_level, RenderingSystemEnums::MAX_GLOW_LEVELS);
	glow.levels.write[in_level] = in_intensity;
	_update_glow();
}

float Environment::get_glow_level(int in_level) const {
	RETURN_VALUE_IF_BAD_INDEX(in_level, RenderingSystemEnums::MAX_GLOW_LEVELS, 0.0);
	return glow.levels[in_level];
}

void Environment::set_glow_normalized(bool in_normalized) {
	glow.normalize_levels = in_normalized;
	_update_glow();
}

void Environment::set_glow_intensity(float in_intensity) {
	glow.intensity = in_intensity;
	_update_glow();
}

void Environment::set_glow_strength(float in_strength) {
	glow.strength = in_strength;
	_update_glow();
}

void Environment::set_glow_mix(float in_mix) {
	glow.mix = in_mix;
	_update_glow();
}

void Environment::set_glow_bloom(float in_threshold) {
	glow.bloom = in_threshold;
	_update_glow();
}

void Environment::set_glow_blend_mode(GlowBlendMode in_mode) {
	glow.blend_mode = in_mode;
	_update_glow();
	notify_property_list_changed();
}

void Environment::set_glow_hdr_bleed_threshold(float in_threshold) {
	glow.hdr_bleed_threshold = in_threshold;
	_update_glow();
}

void Environment::set_glow_hdr_bleed_scale(float in_scale) {
	glow.hdr_bleed_scale = in_scale;
	_update_glow();
}

void Environment::set_glow_hdr_luminance_cap(float in_amount) {
	glow.hdr_luminance_cap = in_amount;
	_update_glow();
}

void Environment::set_glow_map_strength(float in_strength) {
	glow.map_strength = in_strength;
	_update_glow();
}

void Environment::set_glow_map(Ref<Texture> in_glow_map) {
	glow.map = in_glow_map;
	_update_glow();
}

void Environment::_update_glow() {
	const bool has_map = glow.map.is_valid();
	RS::get_singleton()->environment_set_glow(environment, glow.enabled,
			glow.normalize_levels ? _environment_glow_shares(glow.levels) : glow.levels,
			glow.intensity, glow.strength, glow.mix, glow.bloom,
			RenderingSystemEnums::EnvironmentGlowBlendMode(glow.blend_mode),
			glow.hdr_bleed_threshold, glow.hdr_bleed_scale, glow.hdr_luminance_cap,
			has_map ? glow.map_strength : 0.0f, has_map ? glow.map->get_rid() : RID());
}

void Environment::set_adjustment_enabled(bool in_enabled) {
	adjustment.enabled = in_enabled;
	_update_adjustment();
}

void Environment::set_adjustment_brightness(float in_brightness) {
	adjustment.brightness = in_brightness;
	_update_adjustment();
}

void Environment::set_adjustment_contrast(float in_contrast) {
	adjustment.contrast = in_contrast;
	_update_adjustment();
}

void Environment::set_adjustment_saturation(float in_saturation) {
	adjustment.saturation = in_saturation;
	_update_adjustment();
}

void Environment::set_adjustment_color_correction(Ref<Texture> in_color_correction) {
	adjustment.color_correction = in_color_correction;
	// Editing a gradient changes the texture in place, so follow it.
	const Ref<GradientTexture1D> gradient = in_color_correction;
	if (gradient.is_valid()) {
		gradient->connect_changed(member_callable(this, &Environment::_update_adjustment));
	}
	// A 2D texture is read as one ramp, a 3D texture as a color cube.
	adjustment.use_1d_color_correction = Ref<Texture2D>(adjustment.color_correction).is_valid();
	_update_adjustment();
}

void Environment::_update_adjustment() {
	const Ref<Texture> &table = adjustment.color_correction;
	RS::get_singleton()->environment_set_adjustment(environment, adjustment.enabled,
			adjustment.brightness, adjustment.contrast, adjustment.saturation,
			adjustment.use_1d_color_correction, table.is_valid() ? table->get_rid() : RID());
}
