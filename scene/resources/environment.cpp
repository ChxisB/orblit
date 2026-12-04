/**************************************************************************/
/*  environment.cpp                                                       */

#include "environment.h"

#include "core/config/project_settings.h"
#include "scene/resources/sky.h"
#include "systems/rendering/rendering_system.h"

Environment::Environment() {
	environment = RS::get_singleton()->environment_create();
	set_camera_feed_id(background.camera_feed_id);

	// The server starts from its own defaults, so send it these ones.
	_update_ambient_light();
	_update_tonemap();
	_update_ssr();
	_update_ssao();
	_update_ssil();
	_update_sdfgi();
	_update_glow();
	_update_fog();
	_update_adjustment();
	_update_volumetric_fog();
	_update_bg_energy();
	notify_property_list_changed();
}

Environment::~Environment() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(environment);
}

void Environment::set_background(BGMode in_bg) {
	background.mode = in_bg;
	RS::get_singleton()->environment_set_background(environment, RenderingSystemEnums::EnvironmentBG(in_bg));
	notify_property_list_changed();
	// Aerial perspective tints fog with the sky, so it needs one.
	if (background.mode != BG_SKY) {
		set_fog_aerial_perspective(0.0);
	}
}

void Environment::set_sky(const Ref<Sky> &in_sky) {
	background.sky = in_sky;
	const RID sky_rid = background.sky.is_valid() ? background.sky->get_rid() : RID();
	RS::get_singleton()->environment_set_sky(environment, sky_rid);
}

Ref<Sky> Environment::get_sky() const {
	return background.sky;
}

void Environment::set_sky_custom_fov(float in_scale) {
	background.sky_custom_fov = in_scale;
	RS::get_singleton()->environment_set_sky_custom_fov(environment, in_scale);
}

void Environment::set_sky_rotation(const Vector3 &in_rotation) {
	background.sky_rotation = in_rotation;
	RS::get_singleton()->environment_set_sky_orientation(environment, Basis::from_euler(in_rotation));
}

void Environment::set_bg_color(const Color &in_color) {
	background.color = in_color;
	RS::get_singleton()->environment_set_bg_color(environment, in_color);
}

void Environment::set_bg_energy_multiplier(float in_multiplier) {
	background.energy_multiplier = in_multiplier;
	_update_bg_energy();
}

void Environment::set_bg_intensity(float in_exposure_value) {
	background.intensity = in_exposure_value;
	_update_bg_energy();
}

void Environment::_update_bg_energy() {
	// Intensity is in nits, which only means something with physical units.
	const bool physical_units = GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units");
	const float intensity = physical_units ? background.intensity : 1.0f;
	RS::get_singleton()->environment_set_bg_energy(environment, background.energy_multiplier, intensity);
}

void Environment::set_canvas_max_layer(int in_max_layer) {
	background.canvas_max_layer = in_max_layer;
	RS::get_singleton()->environment_set_canvas_max_layer(environment, in_max_layer);
}

void Environment::set_camera_feed_id(int in_id_arg) {
	background.camera_feed_id = in_id_arg;
	RS::get_singleton()->environment_set_camera_feed_id(environment, in_id_arg);
}

void Environment::set_ambient_light_color(const Color &in_color) {
	ambient.color = in_color;
	_update_ambient_light();
}

void Environment::set_ambient_source(AmbientSource in_source) {
	ambient.source = in_source;
	_update_ambient_light();
	notify_property_list_changed();
}

void Environment::set_ambient_light_energy(float in_energy) {
	ambient.energy = in_energy;
	_update_ambient_light();
}

void Environment::set_ambient_light_sky_contribution(float in_ratio) {
	// A share outside 0 to 1 can turn the blended color negative.
	ambient.sky_contribution = CLAMP(in_ratio, 0.0, 1.0);
	_update_ambient_light();
}

void Environment::set_reflection_source(ReflectionSource in_source) {
	ambient.reflection_source = in_source;
	_update_ambient_light();
	notify_property_list_changed();
}

void Environment::_update_ambient_light() {
	RS::get_singleton()->environment_set_ambient_light(environment, ambient.color,
			RenderingSystemEnums::EnvironmentAmbientSource(ambient.source), ambient.energy, ambient.sky_contribution,
			RenderingSystemEnums::EnvironmentReflectionSource(ambient.reflection_source));
}

void Environment::set_tonemapper(ToneMapper in_tone_mapper) {
	tonemap.mapper = in_tone_mapper;
	_update_tonemap();
	notify_property_list_changed();
}

void Environment::set_tonemap_exposure(float in_exposure) {
	tonemap.exposure = in_exposure;
	_update_tonemap();
}

void Environment::set_tonemap_white(float in_white) {
	tonemap.white = in_white;
	_update_tonemap();
}

void Environment::set_tonemap_agx_white(float in_white) {
	tonemap.agx_white = in_white;
	_update_tonemap();
}

void Environment::set_tonemap_agx_contrast(float in_agx_contrast) {
	tonemap.agx_contrast = in_agx_contrast;
	RS::get_singleton()->environment_set_tonemap_agx_contrast(environment, in_agx_contrast);
}

void Environment::_update_tonemap() {
	const float white = tonemap.mapper == TONE_MAPPER_AGX ? tonemap.agx_white : tonemap.white;
	RS::get_singleton()->environment_set_tonemap(environment,
			RenderingSystemEnums::EnvironmentToneMapper(tonemap.mapper), tonemap.exposure, white);
}
