/**************************************************************************/
/*  environment_fog.cpp                                                   */

// The fog of an Environment: the flat kind, its depth ramp and the volume.

#include "scene/resources/environment.h"
#include "systems/rendering/rendering_system.h"

void Environment::set_fog_enabled(bool in_enabled) {
	fog.enabled = in_enabled;
	_update_fog();
}

void Environment::set_fog_mode(FogMode in_mode) {
	// The two modes read density on different scales. Only a switch to
	// exponential picks its value. Every other call, including setting the same
	// mode again, picks the depth value, and saved scenes load through this.
	const bool to_exponential = fog.mode != in_mode && in_mode == FOG_MODE_EXPONENTIAL;
	set_fog_density(to_exponential ? 0.01 : 1.0);
	fog.mode = in_mode;
	_update_fog();
	notify_property_list_changed();
}

void Environment::set_fog_light_color(const Color &in_light_color) {
	fog.light_color = in_light_color;
	_update_fog();
}

void Environment::set_fog_light_energy(float in_amount) {
	fog.light_energy = in_amount;
	_update_fog();
}

void Environment::set_fog_sun_scatter(float in_amount) {
	fog.sun_scatter = in_amount;
	_update_fog();
}

void Environment::set_fog_density(float in_amount) {
	fog.density = in_amount;
	_update_fog();
}

void Environment::set_fog_height(float in_amount) {
	fog.height = in_amount;
	_update_fog();
}

void Environment::set_fog_height_density(float in_amount) {
	fog.height_density = in_amount;
	_update_fog();
}

void Environment::set_fog_aerial_perspective(float in_aerial_perspective) {
	fog.aerial_perspective = in_aerial_perspective;
	_update_fog();
}

void Environment::set_fog_sky_affect(float in_sky_affect) {
	fog.sky_affect = in_sky_affect;
	_update_fog();
}

void Environment::_update_fog() {
	RS::get_singleton()->environment_set_fog(environment, fog.enabled, fog.light_color, fog.light_energy,
			fog.sun_scatter, fog.density, fog.height, fog.height_density,
			fog.aerial_perspective, fog.sky_affect, RenderingSystemEnums::EnvironmentFogMode(fog.mode));
}

void Environment::set_fog_depth_curve(float in_curve) {
	fog.depth_curve = in_curve;
	_update_fog_depth();
}

// The two ends push each other, so the ramp never runs backwards.
void Environment::set_fog_depth_begin(float in_begin) {
	fog.depth_begin = in_begin;
	if (fog.depth_begin > fog.depth_end) {
		set_fog_depth_end(fog.depth_begin);
	}
	_update_fog_depth();
}

void Environment::set_fog_depth_end(float in_end_arg) {
	fog.depth_end = in_end_arg;
	if (fog.depth_end < fog.depth_begin) {
		set_fog_depth_begin(fog.depth_end);
	}
	_update_fog_depth();
}

void Environment::_update_fog_depth() {
	RS::get_singleton()->environment_set_fog_depth(environment, fog.depth_curve, fog.depth_begin, fog.depth_end);
}

void Environment::set_volumetric_fog_enabled(bool in_enable) {
	volumetric_fog.enabled = in_enable;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_density(float in_density) {
	volumetric_fog.density = in_density;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_albedo(Color in_color) {
	volumetric_fog.albedo = in_color;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_emission(Color in_color) {
	volumetric_fog.emission = in_color;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_emission_energy(float in_begin) {
	volumetric_fog.emission_energy = in_begin;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_anisotropy(float in_anisotropy) {
	volumetric_fog.anisotropy = in_anisotropy;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_length(float in_length_arg) {
	volumetric_fog.length = in_length_arg;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_detail_spread(float in_detail_spread) {
	volumetric_fog.detail_spread = CLAMP(in_detail_spread, 0.5, 6.0);
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_gi_inject(float in_gi_inject) {
	volumetric_fog.gi_inject = in_gi_inject;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_ambient_inject(float in_ambient_inject) {
	volumetric_fog.ambient_inject = in_ambient_inject;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_sky_affect(float in_sky_affect) {
	volumetric_fog.sky_affect = in_sky_affect;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_temporal_reprojection_enabled(bool in_enable) {
	volumetric_fog.reproject = in_enable;
	_update_volumetric_fog();
}

void Environment::set_volumetric_fog_temporal_reprojection_amount(float in_amount) {
	volumetric_fog.reproject_amount = in_amount;
	_update_volumetric_fog();
}

void Environment::_update_volumetric_fog() {
	RS::get_singleton()->environment_set_volumetric_fog(environment, volumetric_fog.enabled,
			volumetric_fog.density, volumetric_fog.albedo, volumetric_fog.emission,
			volumetric_fog.emission_energy, volumetric_fog.anisotropy, volumetric_fog.length,
			volumetric_fog.detail_spread, volumetric_fog.gi_inject, volumetric_fog.reproject,
			volumetric_fog.reproject_amount, volumetric_fog.ambient_inject, volumetric_fog.sky_affect);
}
