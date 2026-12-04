/**************************************************************************/
/*  environment_bindings.cpp                                              */

// The methods, properties and constants an Environment registers. Method order
// and property order are both part of the class interface.

#include "core/object/class_registry.h"
#include "scene/resources/environment.h"
#include "scene/resources/sky.h"

// Binds the set_ and get_ pair of one value.
#define BIND_ENVIRONMENT_VALUE(m_name, m_argument) \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, m_argument), &Environment::set_##m_name); \
	ClassRegistry::bind_method(D_METHOD("get_" #m_name), &Environment::get_##m_name)

// Binds the set_ and is_ pair of one switch.
#define BIND_ENVIRONMENT_SWITCH(m_name, m_argument) \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, m_argument), &Environment::set_##m_name); \
	ClassRegistry::bind_method(D_METHOD("is_" #m_name), &Environment::is_##m_name)

// Adds a property that the set_ and get_ pair of `in_value` reads and writes.
void Environment::_add_value(const PropertyInfo &in_info, const char *in_value) {
	ADD_PROPERTY(in_info, String("set_") + in_value, String("get_") + in_value);
}

// Adds the checkbox that turns a whole inspector group on.
void Environment::_add_group_switch(const char *in_name) {
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, in_name, PROPERTY_HINT_GROUP_ENABLE),
			String("set_") + in_name, String("is_") + in_name);
}

void Environment::register_members() {
	_bind_background();
	_bind_ambient_light();
	_bind_tonemap();
	_bind_ssr();
	_bind_ssao();
	_bind_ssil();
	_bind_sdfgi();
	_bind_glow_methods();
	_add_glow_properties();
	_bind_fog_methods();
	_add_fog_properties();
	_bind_volumetric_fog_methods();
	_add_volumetric_fog_properties();
	_bind_adjustment();
	_bind_constants();
}

void Environment::_bind_background() {
	BIND_ENVIRONMENT_VALUE(background, "mode");
	BIND_ENVIRONMENT_VALUE(sky, "sky");
	BIND_ENVIRONMENT_VALUE(sky_custom_fov, "scale");
	BIND_ENVIRONMENT_VALUE(sky_rotation, "euler_radians");
	BIND_ENVIRONMENT_VALUE(bg_color, "color");
	BIND_ENVIRONMENT_VALUE(bg_energy_multiplier, "energy");
	BIND_ENVIRONMENT_VALUE(bg_intensity, "energy");
	BIND_ENVIRONMENT_VALUE(canvas_max_layer, "layer");
	BIND_ENVIRONMENT_VALUE(camera_feed_id, "id");

	ADD_GROUP("Background", "background_");
	_add_value(PropertyInfo(Variant::INT, "background_mode", PROPERTY_HINT_ENUM, "Clear Color,Custom Color,Sky,Canvas,Keep,Camera Feed"), "background");
	_add_value(PropertyInfo(Variant::COLOR, "background_color"), "bg_color");
	_add_value(PropertyInfo(Variant::FLOAT, "background_energy_multiplier", PROPERTY_HINT_RANGE, "0,16,0.01"), "bg_energy_multiplier");
	_add_value(PropertyInfo(Variant::FLOAT, "background_intensity", PROPERTY_HINT_RANGE, "0,100000,0.01,suffix:nt"), "bg_intensity");
	_add_value(PropertyInfo(Variant::INT, "background_canvas_max_layer", PROPERTY_HINT_RANGE, "-1000,1000,1"), "canvas_max_layer");
	_add_value(PropertyInfo(Variant::INT, "background_camera_feed_id", PROPERTY_HINT_RANGE, "1,10,1"), "camera_feed_id");
	ADD_GROUP("Sky", "sky_");
	_add_value(PropertyInfo(Variant::OBJECT, "sky", PROPERTY_HINT_RESOURCE_TYPE, Sky::get_static_class_name()), "sky");
	_add_value(PropertyInfo(Variant::FLOAT, "sky_custom_fov", PROPERTY_HINT_RANGE, "0,180,0.1,degrees"), "sky_custom_fov");
	_add_value(PropertyInfo(Variant::VECTOR3, "sky_rotation", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees"), "sky_rotation");
}

void Environment::_bind_ambient_light() {
	BIND_ENVIRONMENT_VALUE(ambient_light_color, "color");
	BIND_ENVIRONMENT_VALUE(ambient_source, "source");
	BIND_ENVIRONMENT_VALUE(ambient_light_energy, "energy");
	BIND_ENVIRONMENT_VALUE(ambient_light_sky_contribution, "ratio");
	BIND_ENVIRONMENT_VALUE(reflection_source, "source");

	ADD_GROUP("Ambient Light", "ambient_light_");
	_add_value(PropertyInfo(Variant::INT, "ambient_light_source", PROPERTY_HINT_ENUM, "Background,Disabled,Color,Sky"), "ambient_source");
	_add_value(PropertyInfo(Variant::COLOR, "ambient_light_color"), "ambient_light_color");
	_add_value(PropertyInfo(Variant::FLOAT, "ambient_light_sky_contribution", PROPERTY_HINT_RANGE, "0,1,0.01"), "ambient_light_sky_contribution");
	_add_value(PropertyInfo(Variant::FLOAT, "ambient_light_energy", PROPERTY_HINT_RANGE, "0,16,0.01"), "ambient_light_energy");
	ADD_GROUP("Reflected Light", "reflected_light_");
	_add_value(PropertyInfo(Variant::INT, "reflected_light_source", PROPERTY_HINT_ENUM, "Background,Disabled,Sky"), "reflection_source");
}

void Environment::_bind_tonemap() {
	BIND_ENVIRONMENT_VALUE(tonemapper, "mode");
	BIND_ENVIRONMENT_VALUE(tonemap_exposure, "exposure");
	BIND_ENVIRONMENT_VALUE(tonemap_white, "white");
	BIND_ENVIRONMENT_VALUE(tonemap_agx_white, "white");
	BIND_ENVIRONMENT_VALUE(tonemap_agx_contrast, "contrast");

	ADD_GROUP("Tonemap", "tonemap_");
	_add_value(PropertyInfo(Variant::INT, "tonemap_mode", PROPERTY_HINT_ENUM, "Linear,Reinhard,Filmic,ACES,AgX"), "tonemapper");
	_add_value(PropertyInfo(Variant::FLOAT, "tonemap_exposure", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "tonemap_exposure");
	_add_value(PropertyInfo(Variant::FLOAT, "tonemap_white", PROPERTY_HINT_RANGE, "1,16,0.01,or_greater"), "tonemap_white");
	_add_value(PropertyInfo(Variant::FLOAT, "tonemap_agx_white", PROPERTY_HINT_RANGE, "2,16.5,0.01,or_greater"), "tonemap_agx_white");
	_add_value(PropertyInfo(Variant::FLOAT, "tonemap_agx_contrast", PROPERTY_HINT_RANGE, "1.0,2.0,0.01,or_greater"), "tonemap_agx_contrast");
}

void Environment::_bind_ssr() {
	BIND_ENVIRONMENT_SWITCH(ssr_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(ssr_max_steps, "max_steps");
	BIND_ENVIRONMENT_VALUE(ssr_fade_in, "fade_in");
	BIND_ENVIRONMENT_VALUE(ssr_fade_out, "fade_out");
	BIND_ENVIRONMENT_VALUE(ssr_depth_tolerance, "depth_tolerance");

	ADD_GROUP("SSR", "ssr_");
	_add_group_switch("ssr_enabled");
	_add_value(PropertyInfo(Variant::INT, "ssr_max_steps", PROPERTY_HINT_RANGE, "32,512,1"), "ssr_max_steps");
	_add_value(PropertyInfo(Variant::FLOAT, "ssr_fade_in", PROPERTY_HINT_EXP_EASING, "positive_only"), "ssr_fade_in");
	_add_value(PropertyInfo(Variant::FLOAT, "ssr_fade_out", PROPERTY_HINT_EXP_EASING, "positive_only"), "ssr_fade_out");
	_add_value(PropertyInfo(Variant::FLOAT, "ssr_depth_tolerance", PROPERTY_HINT_RANGE, "0.01,128,0.1"), "ssr_depth_tolerance");
}

void Environment::_bind_ssao() {
	BIND_ENVIRONMENT_SWITCH(ssao_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(ssao_radius, "radius");
	BIND_ENVIRONMENT_VALUE(ssao_intensity, "intensity");
	BIND_ENVIRONMENT_VALUE(ssao_power, "power");
	BIND_ENVIRONMENT_VALUE(ssao_detail, "detail");
	BIND_ENVIRONMENT_VALUE(ssao_horizon, "horizon");
	BIND_ENVIRONMENT_VALUE(ssao_sharpness, "sharpness");
	BIND_ENVIRONMENT_VALUE(ssao_direct_light_affect, "amount");
	BIND_ENVIRONMENT_VALUE(ssao_ao_channel_affect, "amount");

	ADD_GROUP("SSAO", "ssao_");
	_add_group_switch("ssao_enabled");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_radius", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater"), "ssao_radius");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_intensity", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "ssao_intensity");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_power", PROPERTY_HINT_EXP_EASING, "positive_only"), "ssao_power");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_detail", PROPERTY_HINT_RANGE, "0,5,0.01"), "ssao_detail");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_horizon", PROPERTY_HINT_RANGE, "0,1,0.01"), "ssao_horizon");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_sharpness", PROPERTY_HINT_RANGE, "0,1,0.01"), "ssao_sharpness");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_light_affect", PROPERTY_HINT_RANGE, "0.00,1,0.01"), "ssao_direct_light_affect");
	_add_value(PropertyInfo(Variant::FLOAT, "ssao_ao_channel_affect", PROPERTY_HINT_RANGE, "0.00,1,0.01"), "ssao_ao_channel_affect");
}

void Environment::_bind_ssil() {
	BIND_ENVIRONMENT_SWITCH(ssil_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(ssil_radius, "radius");
	BIND_ENVIRONMENT_VALUE(ssil_intensity, "intensity");
	BIND_ENVIRONMENT_VALUE(ssil_sharpness, "sharpness");
	BIND_ENVIRONMENT_VALUE(ssil_normal_rejection, "normal_rejection");

	ADD_GROUP("SSIL", "ssil_");
	_add_group_switch("ssil_enabled");
	_add_value(PropertyInfo(Variant::FLOAT, "ssil_radius", PROPERTY_HINT_RANGE, "0.01,16,0.01,or_greater,suffix:m"), "ssil_radius");
	_add_value(PropertyInfo(Variant::FLOAT, "ssil_intensity", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "ssil_intensity");
	_add_value(PropertyInfo(Variant::FLOAT, "ssil_sharpness", PROPERTY_HINT_RANGE, "0,1,0.01"), "ssil_sharpness");
	_add_value(PropertyInfo(Variant::FLOAT, "ssil_normal_rejection", PROPERTY_HINT_RANGE, "0,1,0.01"), "ssil_normal_rejection");
}

void Environment::_bind_sdfgi() {
	BIND_ENVIRONMENT_SWITCH(sdfgi_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(sdfgi_cascades, "amount");
	BIND_ENVIRONMENT_VALUE(sdfgi_min_cell_size, "size");
	BIND_ENVIRONMENT_VALUE(sdfgi_max_distance, "distance");
	BIND_ENVIRONMENT_VALUE(sdfgi_cascade0_distance, "distance");
	BIND_ENVIRONMENT_VALUE(sdfgi_y_scale, "scale");
	ClassRegistry::bind_method(D_METHOD("set_sdfgi_use_occlusion", "enable"), &Environment::set_sdfgi_use_occlusion);
	ClassRegistry::bind_method(D_METHOD("is_sdfgi_using_occlusion"), &Environment::is_sdfgi_using_occlusion);
	BIND_ENVIRONMENT_VALUE(sdfgi_bounce_feedback, "amount");
	ClassRegistry::bind_method(D_METHOD("set_sdfgi_read_sky_light", "enable"), &Environment::set_sdfgi_read_sky_light);
	ClassRegistry::bind_method(D_METHOD("is_sdfgi_reading_sky_light"), &Environment::is_sdfgi_reading_sky_light);
	BIND_ENVIRONMENT_VALUE(sdfgi_energy, "amount");
	BIND_ENVIRONMENT_VALUE(sdfgi_normal_bias, "bias");
	BIND_ENVIRONMENT_VALUE(sdfgi_probe_bias, "bias");

	ADD_GROUP("SDFGI", "sdfgi_");
	_add_group_switch("sdfgi_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sdfgi_use_occlusion"), "set_sdfgi_use_occlusion", "is_sdfgi_using_occlusion");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sdfgi_read_sky_light"), "set_sdfgi_read_sky_light", "is_sdfgi_reading_sky_light");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_bounce_feedback", PROPERTY_HINT_RANGE, "0,1.99,0.01"), "sdfgi_bounce_feedback");
	_add_value(PropertyInfo(Variant::INT, "sdfgi_cascades", PROPERTY_HINT_RANGE, "1,8,1"), "sdfgi_cascades");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_min_cell_size", PROPERTY_HINT_RANGE, "0.01,64,0.01"), "sdfgi_min_cell_size");
	// Not stored: both distances follow from `sdfgi_min_cell_size`.
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_cascade0_distance", PROPERTY_HINT_RANGE, "0.1,16384,0.1,or_greater", PROPERTY_USAGE_EDITOR), "sdfgi_cascade0_distance");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_max_distance", PROPERTY_HINT_RANGE, "0.1,16384,0.1,or_greater", PROPERTY_USAGE_EDITOR), "sdfgi_max_distance");
	_add_value(PropertyInfo(Variant::INT, "sdfgi_y_scale", PROPERTY_HINT_ENUM, "50% (Compact),75% (Balanced),100% (Sparse)"), "sdfgi_y_scale");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_energy"), "sdfgi_energy");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_normal_bias"), "sdfgi_normal_bias");
	_add_value(PropertyInfo(Variant::FLOAT, "sdfgi_probe_bias"), "sdfgi_probe_bias");
}

void Environment::_bind_glow_methods() {
	BIND_ENVIRONMENT_SWITCH(glow_enabled, "enabled");
	ClassRegistry::bind_method(D_METHOD("set_glow_level", "idx", "intensity"), &Environment::set_glow_level);
	ClassRegistry::bind_method(D_METHOD("get_glow_level", "idx"), &Environment::get_glow_level);
	BIND_ENVIRONMENT_SWITCH(glow_normalized, "normalize");
	BIND_ENVIRONMENT_VALUE(glow_intensity, "intensity");
	BIND_ENVIRONMENT_VALUE(glow_strength, "strength");
	BIND_ENVIRONMENT_VALUE(glow_mix, "mix");
	BIND_ENVIRONMENT_VALUE(glow_bloom, "amount");
	BIND_ENVIRONMENT_VALUE(glow_blend_mode, "mode");
	BIND_ENVIRONMENT_VALUE(glow_hdr_bleed_threshold, "threshold");
	BIND_ENVIRONMENT_VALUE(glow_hdr_bleed_scale, "scale");
	BIND_ENVIRONMENT_VALUE(glow_hdr_luminance_cap, "amount");
	BIND_ENVIRONMENT_VALUE(glow_map_strength, "strength");
	BIND_ENVIRONMENT_VALUE(glow_map, "mode");
}

void Environment::_add_glow_properties() {
	ADD_GROUP("Glow", "glow_");
	_add_group_switch("glow_enabled");
	// One slider per level, numbered from one.
	for (int level = 0; level < RenderingSystemEnums::MAX_GLOW_LEVELS; level++) {
		ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, "glow_levels/" + itos(level + 1), PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"),
				"set_glow_level", "get_glow_level", level);
	}
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "glow_normalized"), "set_glow_normalized", "is_glow_normalized");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_intensity", PROPERTY_HINT_RANGE, "0.0,8.0,0.01"), "glow_intensity");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_strength", PROPERTY_HINT_RANGE, "0.0,2.0,0.01"), "glow_strength");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_mix", PROPERTY_HINT_RANGE, "0.0,1.0,0.001"), "glow_mix");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_bloom", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "glow_bloom");
	_add_value(PropertyInfo(Variant::INT, "glow_blend_mode", PROPERTY_HINT_ENUM, "Additive,Screen,Soft Light,Replace,Mix"), "glow_blend_mode");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_hdr_threshold", PROPERTY_HINT_RANGE, "0.0,4.0,0.01"), "glow_hdr_bleed_threshold");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_hdr_scale", PROPERTY_HINT_RANGE, "0.0,4.0,0.01"), "glow_hdr_bleed_scale");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_hdr_luminance_cap", PROPERTY_HINT_RANGE, "0.0,256.0,0.01"), "glow_hdr_luminance_cap");
	_add_value(PropertyInfo(Variant::FLOAT, "glow_map_strength", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "glow_map_strength");
	_add_value(PropertyInfo(Variant::OBJECT, "glow_map", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "glow_map");
}

void Environment::_bind_fog_methods() {
	BIND_ENVIRONMENT_SWITCH(fog_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(fog_mode, "mode");
	BIND_ENVIRONMENT_VALUE(fog_light_color, "light_color");
	BIND_ENVIRONMENT_VALUE(fog_light_energy, "light_energy");
	BIND_ENVIRONMENT_VALUE(fog_sun_scatter, "sun_scatter");
	BIND_ENVIRONMENT_VALUE(fog_density, "density");
	BIND_ENVIRONMENT_VALUE(fog_height, "height");
	BIND_ENVIRONMENT_VALUE(fog_height_density, "height_density");
	BIND_ENVIRONMENT_VALUE(fog_aerial_perspective, "aerial_perspective");
	BIND_ENVIRONMENT_VALUE(fog_sky_affect, "sky_affect");
	BIND_ENVIRONMENT_VALUE(fog_depth_curve, "curve");
	BIND_ENVIRONMENT_VALUE(fog_depth_begin, "begin");
	BIND_ENVIRONMENT_VALUE(fog_depth_end, "end");
}

void Environment::_add_fog_properties() {
	ADD_GROUP("Fog", "fog_");
	_add_group_switch("fog_enabled");
	_add_value(PropertyInfo(Variant::INT, "fog_mode", PROPERTY_HINT_ENUM, "Exponential,Depth"), "fog_mode");
	_add_value(PropertyInfo(Variant::COLOR, "fog_light_color", PROPERTY_HINT_COLOR_NO_ALPHA), "fog_light_color");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_light_energy", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "fog_light_energy");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_sun_scatter", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "fog_sun_scatter");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_density", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "fog_density");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_aerial_perspective", PROPERTY_HINT_RANGE, "0,1,0.001"), "fog_aerial_perspective");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_sky_affect", PROPERTY_HINT_RANGE, "0,1,0.001"), "fog_sky_affect");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_height", PROPERTY_HINT_RANGE, "-1024,1024,0.01,or_less,or_greater,suffix:m"), "fog_height");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_height_density", PROPERTY_HINT_RANGE, "-16,16,0.0001,or_less,or_greater"), "fog_height_density");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_depth_curve", PROPERTY_HINT_EXP_EASING), "fog_depth_curve");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_depth_begin", PROPERTY_HINT_RANGE, "0,4000,0.1,or_greater,or_less,suffix:m"), "fog_depth_begin");
	_add_value(PropertyInfo(Variant::FLOAT, "fog_depth_end", PROPERTY_HINT_RANGE, "0,4000,0.1,or_greater,or_less,suffix:m"), "fog_depth_end");
}

void Environment::_bind_volumetric_fog_methods() {
	BIND_ENVIRONMENT_SWITCH(volumetric_fog_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_emission, "color");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_albedo, "color");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_density, "density");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_emission_energy, "begin");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_anisotropy, "anisotropy");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_length, "length");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_detail_spread, "detail_spread");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_gi_inject, "gi_inject");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_ambient_inject, "enabled");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_sky_affect, "sky_affect");
	BIND_ENVIRONMENT_SWITCH(volumetric_fog_temporal_reprojection_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(volumetric_fog_temporal_reprojection_amount, "temporal_reprojection_amount");
}

void Environment::_add_volumetric_fog_properties() {
	ADD_GROUP("Volumetric Fog", "volumetric_fog_");
	_add_group_switch("volumetric_fog_enabled");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_density", PROPERTY_HINT_RANGE, "0,1,0.0001,or_greater"), "volumetric_fog_density");
	_add_value(PropertyInfo(Variant::COLOR, "volumetric_fog_albedo", PROPERTY_HINT_COLOR_NO_ALPHA), "volumetric_fog_albedo");
	_add_value(PropertyInfo(Variant::COLOR, "volumetric_fog_emission", PROPERTY_HINT_COLOR_NO_ALPHA), "volumetric_fog_emission");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_emission_energy", PROPERTY_HINT_RANGE, "0,1024,0.01,or_greater"), "volumetric_fog_emission_energy");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_gi_inject", PROPERTY_HINT_RANGE, "0.0,16,0.01,exp"), "volumetric_fog_gi_inject");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_anisotropy", PROPERTY_HINT_RANGE, "-0.9,0.9,0.01"), "volumetric_fog_anisotropy");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_length", PROPERTY_HINT_RANGE, "0.01,1024,0.01,or_greater,suffix:m"), "volumetric_fog_length");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_detail_spread", PROPERTY_HINT_EXP_EASING, "positive_only"), "volumetric_fog_detail_spread");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_ambient_inject", PROPERTY_HINT_RANGE, "0.0,16,0.01,exp"), "volumetric_fog_ambient_inject");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_sky_affect", PROPERTY_HINT_RANGE, "0,1,0.001"), "volumetric_fog_sky_affect");
	ADD_SUBGROUP("Temporal Reprojection", "volumetric_fog_temporal_reprojection_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "volumetric_fog_temporal_reprojection_enabled"), "set_volumetric_fog_temporal_reprojection_enabled", "is_volumetric_fog_temporal_reprojection_enabled");
	_add_value(PropertyInfo(Variant::FLOAT, "volumetric_fog_temporal_reprojection_amount", PROPERTY_HINT_RANGE, "0.5,0.99,0.001"), "volumetric_fog_temporal_reprojection_amount");
}

void Environment::_bind_adjustment() {
	BIND_ENVIRONMENT_SWITCH(adjustment_enabled, "enabled");
	BIND_ENVIRONMENT_VALUE(adjustment_brightness, "brightness");
	BIND_ENVIRONMENT_VALUE(adjustment_contrast, "contrast");
	BIND_ENVIRONMENT_VALUE(adjustment_saturation, "saturation");
	BIND_ENVIRONMENT_VALUE(adjustment_color_correction, "color_correction");

	ADD_GROUP("Adjustments", "adjustment_");
	_add_group_switch("adjustment_enabled");
	_add_value(PropertyInfo(Variant::FLOAT, "adjustment_brightness", PROPERTY_HINT_RANGE, "0.0,2.0,0.01,or_greater"), "adjustment_brightness");
	_add_value(PropertyInfo(Variant::FLOAT, "adjustment_contrast", PROPERTY_HINT_RANGE, "0.75,1.25,0.005,or_less,or_greater"), "adjustment_contrast");
	_add_value(PropertyInfo(Variant::FLOAT, "adjustment_saturation", PROPERTY_HINT_RANGE, "0.0,2.0,0.01,or_less,or_greater"), "adjustment_saturation");
	_add_value(PropertyInfo(Variant::OBJECT, "adjustment_color_correction", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D,Texture3D,-AtlasTexture,-CameraTexture,-CanvasTexture,-MeshTexture,-StreamedTexture2D,-Texture2DRD,-ViewportTexture"), "adjustment_color_correction");
}

void Environment::_bind_constants() {
	BIND_ENUM_VALUE(BG_CLEAR_COLOR);
	BIND_ENUM_VALUE(BG_COLOR);
	BIND_ENUM_VALUE(BG_SKY);
	BIND_ENUM_VALUE(BG_CANVAS);
	BIND_ENUM_VALUE(BG_KEEP);
	BIND_ENUM_VALUE(BG_CAMERA_FEED);
	BIND_ENUM_VALUE(BG_MAX);

	BIND_ENUM_VALUE(AMBIENT_SOURCE_BG);
	BIND_ENUM_VALUE(AMBIENT_SOURCE_DISABLED);
	BIND_ENUM_VALUE(AMBIENT_SOURCE_COLOR);
	BIND_ENUM_VALUE(AMBIENT_SOURCE_SKY);

	BIND_ENUM_VALUE(REFLECTION_SOURCE_BG);
	BIND_ENUM_VALUE(REFLECTION_SOURCE_DISABLED);
	BIND_ENUM_VALUE(REFLECTION_SOURCE_SKY);

	BIND_ENUM_VALUE(TONE_MAPPER_LINEAR);
	BIND_ENUM_VALUE(TONE_MAPPER_REINHARDT);
	BIND_ENUM_VALUE(TONE_MAPPER_FILMIC);
	BIND_ENUM_VALUE(TONE_MAPPER_ACES);
	BIND_ENUM_VALUE(TONE_MAPPER_AGX);

	BIND_ENUM_VALUE(GLOW_BLEND_MODE_ADDITIVE);
	BIND_ENUM_VALUE(GLOW_BLEND_MODE_SCREEN);
	BIND_ENUM_VALUE(GLOW_BLEND_MODE_SOFTLIGHT);
	BIND_ENUM_VALUE(GLOW_BLEND_MODE_REPLACE);
	BIND_ENUM_VALUE(GLOW_BLEND_MODE_MIX);

	BIND_ENUM_VALUE(FOG_MODE_EXPONENTIAL);
	BIND_ENUM_VALUE(FOG_MODE_DEPTH);

	BIND_ENUM_VALUE(SDFGI_Y_SCALE_50_PERCENT);
	BIND_ENUM_VALUE(SDFGI_Y_SCALE_75_PERCENT);
	BIND_ENUM_VALUE(SDFGI_Y_SCALE_100_PERCENT);
}
