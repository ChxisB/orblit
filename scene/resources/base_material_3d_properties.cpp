/**************************************************************************/
/*  base_material_3d_properties.cpp                                       */

// What scripts and the inspector see: methods, properties and constants.
// Each list keeps its order, because the extension API records it.

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "scene/resources/material.h"
#include "scene/resources/material_bindings.h"
#include "scene/resources/texture.h"

// Settings whose switch is off. The editor hides them, and they still save.
bool BaseMaterial3D::_is_property_hidden(const String &in_name) const {
	const bool outline = stencil_mode == STENCIL_MODE_OUTLINE;
	const bool preset = outline || stencil_mode == STENCIL_MODE_XRAY;
	const bool custom = stencil_mode == STENCIL_MODE_CUSTOM;
	const bool msdf = flags[FLAG_ALBEDO_TEXTURE_MSDF];
	const bool fades = distance_fade != DISTANCE_FADE_DISABLED;
	const MaterialPropertyRule rules[] = {
		{ "billboard_keep_scale", billboard_mode == BILLBOARD_DISABLED },
		{ "grow_amount", !grow_enabled },
		{ "wind_bend", !wind_enabled },
		{ "wind_height", !wind_enabled },
		{ "wind_flutter", !wind_enabled },
		{ "wind_sway", !wind_enabled },
		{ "point_size", !flags[FLAG_USE_POINT_SIZE] },
		{ "proximity_fade_distance", !proximity_fade_enabled },
		{ "msdf_pixel_range", !msdf },
		{ "msdf_outline_size", !msdf },
		{ "distance_fade_max_distance", !fades },
		{ "distance_fade_min_distance", !fades },
		{ "uv1_triplanar_sharpness", !flags[FLAG_UV1_USE_TRIPLANAR] },
		{ "uv1_world_triplanar", !flags[FLAG_UV1_USE_TRIPLANAR] },
		{ "uv2_triplanar_sharpness", !flags[FLAG_UV2_USE_TRIPLANAR] },
		{ "uv2_world_triplanar", !flags[FLAG_UV2_USE_TRIPLANAR] },
		{ "z_clip_scale", !flags[FLAG_USE_Z_CLIP_SCALE] },
		{ "fov_override", !flags[FLAG_USE_FOV_OVERRIDE] },
		{ "depth_test", flags[FLAG_DISABLE_DEPTH_TEST] },
		{ "stencil_reference", stencil_mode == STENCIL_MODE_DISABLED },
		{ "stencil_flags", !custom },
		{ "stencil_compare", !custom },
		{ "stencil_color", !preset },
		{ "stencil_outline_thickness", !outline },
	};
	return material_rule_applies(in_name, rules);
}

// Settings the current shader cannot read at all. They are neither shown nor saved.
bool BaseMaterial3D::_is_property_unused(const String &in_name) const {
	const bool can_smooth = transparency == TRANSPARENCY_ALPHA_SCISSOR || transparency == TRANSPARENCY_ALPHA_HASH;
	const bool smooths = can_smooth && alpha_antialiasing_mode != ALPHA_ANTIALIASING_OFF;
	const bool skin = flags[FLAG_SUBSURFACE_MODE_SKIN];
	const MaterialPropertyRule rules[] = {
		{ "emission_intensity", !GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units") },
		{ "alpha_scissor_threshold", transparency != TRANSPARENCY_ALPHA_SCISSOR },
		{ "alpha_hash_scale", transparency != TRANSPARENCY_ALPHA_HASH },
		{ "alpha_antialiasing_mode", !can_smooth },
		{ "alpha_antialiasing_edge", !smooths },
		{ "blend_mode", smooths },
		{ "heightmap_min_layers", !deep_parallax },
		{ "heightmap_max_layers", !deep_parallax },
		{ "subsurf_scatter_transmittance_color", skin },
		{ "subsurf_scatter_transmittance_texture", skin },
		{ "orm_texture", !orm },
	};
	if (material_rule_applies(in_name, rules)) {
		return true;
	}

	// A packed texture replaces the separate ones.
	static const char *const PACKED[] = { "roughness", "metallic", "ao_texture" };
	if (orm && material_name_starts_with(in_name, PACKED)) {
		return true;
	}

	static const char *const PIXEL_ONLY[] = { "anisotropy", "clearcoat", "normal", "bent_normal", "backlight", "transmittance" };
	static const char *const LIT_ONLY[] = { "ao", "emission", "metallic", "rim", "roughness", "subsurf_scatter" };
	if (shading_mode == SHADING_MODE_PER_PIXEL) {
		return false;
	}
	if (material_name_starts_with(in_name, PIXEL_ONLY)) {
		return true;
	}
	return shading_mode != SHADING_MODE_PER_VERTEX && material_name_starts_with(in_name, LIT_ONLY);
}

void BaseMaterial3D::_validate_property(PropertyInfo &in_property) const {
	const String property_name = in_property.name;
	if (Engine::get_singleton()->is_editor_hint() && _is_property_hidden(property_name)) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
	if (_is_property_unused(property_name)) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	// Vertex lighting needs its own roughness, which a packed texture lacks.
	if (orm && property_name == "shading_mode") {
		in_property.hint_string = "Unshaded,Per-Pixel";
	}
}

void BaseMaterial3D::register_members() {
	_bind_surface_methods();
	_bind_mode_methods();
	_bind_mapping_methods();
	_bind_effect_methods();
	_add_transparency_properties();
	_add_shading_properties();
	_add_surface_properties();
	_add_emission_and_normal_properties();
	_add_coating_properties();
	_add_height_properties();
	_add_scattering_properties();
	_add_detail_and_uv_properties();
	_add_geometry_properties();
	_add_fade_and_stencil_properties();
	_bind_constants();
}

void BaseMaterial3D::_add_value_property(const PropertyInfo &in_info, const String &in_accessor) {
	ADD_PROPERTY(in_info, "set_" + in_accessor, "get_" + in_accessor);
}

void BaseMaterial3D::_add_texture(const String &in_name, TextureParam in_slot) {
	const PropertyInfo info(Variant::OBJECT, in_name, PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name());
	ADD_PROPERTYI(info, "set_texture", "get_texture", in_slot);
}

void BaseMaterial3D::_add_flag(const String &in_name, Flags in_flag) {
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, in_name), "set_flag", "get_flag", in_flag);
}

void BaseMaterial3D::_add_feature_toggle(const String &in_name, Feature in_feature) {
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, in_name, PROPERTY_HINT_GROUP_ENABLE), "set_feature", "get_feature", in_feature);
}

void BaseMaterial3D::_bind_surface_methods() {
	BIND_MATERIAL_VALUE(albedo, "albedo");
	BIND_MATERIAL_VALUE(transparency, "transparency");
	BIND_MATERIAL_VALUE(alpha_antialiasing, "alpha_aa");
	BIND_MATERIAL_VALUE(alpha_antialiasing_edge, "edge");
	BIND_MATERIAL_VALUE(shading_mode, "shading_mode");
	BIND_MATERIAL_VALUE(specular, "specular");
	BIND_MATERIAL_VALUE(metallic, "metallic");
	BIND_MATERIAL_VALUE(roughness, "roughness");
	BIND_MATERIAL_VALUE(emission, "emission");
	BIND_MATERIAL_VALUE(emission_energy_multiplier, "emission_energy_multiplier");
	// The argument name repeats the multiplier's. It is part of the script API.
	BIND_MATERIAL_VALUE(emission_intensity, "emission_energy_multiplier");
	BIND_MATERIAL_VALUE(normal_scale, "normal_scale");
	BIND_MATERIAL_VALUE(rim, "rim");
	BIND_MATERIAL_VALUE(rim_tint, "rim_tint");
	BIND_MATERIAL_VALUE(clearcoat, "clearcoat");
	BIND_MATERIAL_VALUE(clearcoat_roughness, "clearcoat_roughness");
	BIND_MATERIAL_VALUE(anisotropy, "anisotropy");
	BIND_MATERIAL_VALUE(heightmap_scale, "heightmap_scale");
	BIND_MATERIAL_VALUE(subsurface_scattering_strength, "strength");
	BIND_MATERIAL_VALUE(transmittance_color, "color");
	BIND_MATERIAL_VALUE(transmittance_depth, "depth");
	BIND_MATERIAL_VALUE(transmittance_boost, "boost");
	BIND_MATERIAL_VALUE(backlight, "backlight");
	BIND_MATERIAL_VALUE(refraction, "refraction");
	BIND_MATERIAL_VALUE(point_size, "point_size");
}

void BaseMaterial3D::_bind_mode_methods() {
	BIND_MATERIAL_VALUE(detail_uv, "detail_uv");
	BIND_MATERIAL_VALUE(blend_mode, "blend_mode");
	BIND_MATERIAL_VALUE(depth_draw_mode, "depth_draw_mode");
	BIND_MATERIAL_VALUE(depth_test, "depth_test");
	BIND_MATERIAL_VALUE(cull_mode, "cull_mode");
	BIND_MATERIAL_VALUE(diffuse_mode, "diffuse_mode");
	BIND_MATERIAL_VALUE(specular_mode, "specular_mode");
	ClassRegistry::bind_method(D_METHOD("set_flag", "flag", "enable"), &BaseMaterial3D::set_flag);
	ClassRegistry::bind_method(D_METHOD("get_flag", "flag"), &BaseMaterial3D::get_flag);
	BIND_MATERIAL_VALUE(texture_filter, "mode");
	ClassRegistry::bind_method(D_METHOD("set_feature", "feature", "enable"), &BaseMaterial3D::set_feature);
	ClassRegistry::bind_method(D_METHOD("get_feature", "feature"), &BaseMaterial3D::get_feature);
	ClassRegistry::bind_method(D_METHOD("set_texture", "param", "texture"), &BaseMaterial3D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture", "param"), &BaseMaterial3D::get_texture);
	BIND_MATERIAL_VALUE(detail_blend_mode, "detail_blend_mode");
}

void BaseMaterial3D::_bind_mapping_methods() {
	BIND_MATERIAL_VALUE(uv1_scale, "scale");
	BIND_MATERIAL_VALUE(uv1_offset, "offset");
	BIND_MATERIAL_VALUE(uv1_triplanar_blend_sharpness, "sharpness");
	BIND_MATERIAL_VALUE(uv2_scale, "scale");
	BIND_MATERIAL_VALUE(uv2_offset, "offset");
	BIND_MATERIAL_VALUE(uv2_triplanar_blend_sharpness, "sharpness");
	BIND_MATERIAL_VALUE(billboard_mode, "mode");
	BIND_MATERIAL_VALUE(particles_anim_h_frames, "frames");
	BIND_MATERIAL_VALUE(particles_anim_v_frames, "frames");
	BIND_MATERIAL_VALUE(particles_anim_loop, "loop");
}

void BaseMaterial3D::_bind_effect_methods() {
	ClassRegistry::bind_method(D_METHOD("set_heightmap_deep_parallax", "enable"), &BaseMaterial3D::set_heightmap_deep_parallax);
	ClassRegistry::bind_method(D_METHOD("is_heightmap_deep_parallax_enabled"), &BaseMaterial3D::is_heightmap_deep_parallax_enabled);
	BIND_MATERIAL_VALUE(heightmap_deep_parallax_min_layers, "layer");
	BIND_MATERIAL_VALUE(heightmap_deep_parallax_max_layers, "layer");
	BIND_MATERIAL_VALUE(heightmap_deep_parallax_flip_tangent, "flip");
	BIND_MATERIAL_VALUE(heightmap_deep_parallax_flip_binormal, "flip");
	BIND_MATERIAL_VALUE(grow, "amount");
	BIND_MATERIAL_VALUE(wind_bend, "bend");
	BIND_MATERIAL_VALUE(wind_height, "height");
	BIND_MATERIAL_VALUE(wind_flutter, "flutter");
	BIND_MATERIAL_VALUE(wind_sway, "sway");
	ClassRegistry::bind_method(D_METHOD("set_wind_enabled", "enable"), &BaseMaterial3D::set_wind_enabled);
	ClassRegistry::bind_method(D_METHOD("is_wind_enabled"), &BaseMaterial3D::is_wind_enabled);
	BIND_MATERIAL_VALUE(emission_operator, "operator");
	BIND_MATERIAL_VALUE(ao_light_affect, "amount");
	BIND_MATERIAL_VALUE(alpha_scissor_threshold, "threshold");
	BIND_MATERIAL_VALUE(alpha_hash_scale, "threshold");
	ClassRegistry::bind_method(D_METHOD("set_grow_enabled", "enable"), &BaseMaterial3D::set_grow_enabled);
	ClassRegistry::bind_method(D_METHOD("is_grow_enabled"), &BaseMaterial3D::is_grow_enabled);
	ClassRegistry::bind_method(D_METHOD("set_weather_enabled", "enable"), &BaseMaterial3D::set_weather_enabled);
	ClassRegistry::bind_method(D_METHOD("is_weather_enabled"), &BaseMaterial3D::is_weather_enabled);
	BIND_MATERIAL_VALUE(metallic_texture_channel, "channel");
	BIND_MATERIAL_VALUE(roughness_texture_channel, "channel");
	BIND_MATERIAL_VALUE(ao_texture_channel, "channel");
	BIND_MATERIAL_VALUE(refraction_texture_channel, "channel");
	ClassRegistry::bind_method(D_METHOD("set_proximity_fade_enabled", "enabled"), &BaseMaterial3D::set_proximity_fade_enabled);
	ClassRegistry::bind_method(D_METHOD("is_proximity_fade_enabled"), &BaseMaterial3D::is_proximity_fade_enabled);
	BIND_MATERIAL_VALUE(proximity_fade_distance, "distance");
	BIND_MATERIAL_VALUE(msdf_pixel_range, "range");
	BIND_MATERIAL_VALUE(msdf_outline_size, "size");
	BIND_MATERIAL_VALUE(distance_fade, "mode");
	BIND_MATERIAL_VALUE(distance_fade_max_distance, "distance");
	BIND_MATERIAL_VALUE(distance_fade_min_distance, "distance");
	BIND_MATERIAL_VALUE(z_clip_scale, "scale");
	BIND_MATERIAL_VALUE(fov_override, "scale");
	BIND_MATERIAL_VALUE(stencil_mode, "stencil_mode");
	BIND_MATERIAL_VALUE(stencil_flags, "stencil_flags");
	BIND_MATERIAL_VALUE(stencil_compare, "stencil_compare");
	BIND_MATERIAL_VALUE(stencil_reference, "stencil_reference");
	BIND_MATERIAL_VALUE(stencil_effect_color, "stencil_color");
	BIND_MATERIAL_VALUE(stencil_effect_outline_thickness, "stencil_outline_thickness");
}

void BaseMaterial3D::_add_transparency_properties() {
	ADD_GROUP("Transparency", "");
	_add_value_property(PropertyInfo(Variant::INT, "transparency", PROPERTY_HINT_ENUM, "Disabled,Alpha,Alpha Scissor,Alpha Hash,Depth Pre-Pass"), "transparency");
	_add_value_property(PropertyInfo(Variant::FLOAT, "alpha_scissor_threshold", PROPERTY_HINT_RANGE, "0,1,0.001"), "alpha_scissor_threshold");
	_add_value_property(PropertyInfo(Variant::FLOAT, "alpha_hash_scale", PROPERTY_HINT_RANGE, "0,2,0.01"), "alpha_hash_scale");
	_add_value_property(PropertyInfo(Variant::INT, "alpha_antialiasing_mode", PROPERTY_HINT_ENUM, "Disabled,Alpha Edge Blend,Alpha Edge Clip"), "alpha_antialiasing");
	_add_value_property(PropertyInfo(Variant::FLOAT, "alpha_antialiasing_edge", PROPERTY_HINT_RANGE, "0,1,0.01"), "alpha_antialiasing_edge");
	_add_value_property(PropertyInfo(Variant::INT, "blend_mode", PROPERTY_HINT_ENUM, "Mix,Add,Subtract,Multiply,Premultiplied Alpha"), "blend_mode");
	_add_value_property(PropertyInfo(Variant::INT, "cull_mode", PROPERTY_HINT_ENUM, "Back,Front,Disabled"), "cull_mode");
	_add_value_property(PropertyInfo(Variant::INT, "depth_draw_mode", PROPERTY_HINT_ENUM, "Opaque Only,Always,Never"), "depth_draw_mode");
	_add_flag("no_depth_test", FLAG_DISABLE_DEPTH_TEST);
	_add_value_property(PropertyInfo(Variant::INT, "depth_test", PROPERTY_HINT_ENUM, "Default,Inverted"), "depth_test");
}

void BaseMaterial3D::_add_shading_properties() {
	ADD_GROUP("Shading", "");
	_add_value_property(PropertyInfo(Variant::INT, "shading_mode", PROPERTY_HINT_ENUM, "Unshaded,Per-Pixel,Per-Vertex"), "shading_mode");
	_add_value_property(PropertyInfo(Variant::INT, "diffuse_mode", PROPERTY_HINT_ENUM, "Burley,Lambert,Lambert Wrap,Toon"), "diffuse_mode");
	_add_value_property(PropertyInfo(Variant::INT, "specular_mode", PROPERTY_HINT_ENUM, "SchlickGGX,Toon,Disabled"), "specular_mode");
	_add_flag("disable_ambient_light", FLAG_DISABLE_AMBIENT_LIGHT);
	_add_flag("disable_fog", FLAG_DISABLE_FOG);
	_add_flag("disable_specular_occlusion", FLAG_DISABLE_SPECULAR_OCCLUSION);

	ADD_GROUP("Vertex Color", "vertex_color");
	_add_flag("vertex_color_use_as_albedo", FLAG_ALBEDO_FROM_VERTEX_COLOR);
	_add_flag("vertex_color_is_srgb", FLAG_SRGB_VERTEX_COLOR);
}

void BaseMaterial3D::_add_surface_properties() {
	ADD_GROUP("Albedo", "albedo_");
	_add_value_property(PropertyInfo(Variant::COLOR, "albedo_color"), "albedo");
	_add_texture("albedo_texture", TEXTURE_ALBEDO);
	_add_flag("albedo_texture_force_srgb", FLAG_ALBEDO_TEXTURE_FORCE_SRGB);
	_add_flag("albedo_texture_msdf", FLAG_ALBEDO_TEXTURE_MSDF);

	ADD_GROUP("ORM", "orm_");
	_add_texture("orm_texture", TEXTURE_ORM);

	ADD_GROUP("Metallic", "metallic_");
	_add_value_property(PropertyInfo(Variant::FLOAT, "metallic", PROPERTY_HINT_RANGE, "0,1,0.01"), "metallic");
	_add_value_property(PropertyInfo(Variant::FLOAT, "metallic_specular", PROPERTY_HINT_RANGE, "0,1,0.01"), "specular");
	_add_texture("metallic_texture", TEXTURE_METALLIC);
	_add_value_property(PropertyInfo(Variant::INT, "metallic_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "metallic_texture_channel");

	ADD_GROUP("Roughness", "roughness_");
	_add_value_property(PropertyInfo(Variant::FLOAT, "roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "roughness");
	_add_texture("roughness_texture", TEXTURE_ROUGHNESS);
	_add_value_property(PropertyInfo(Variant::INT, "roughness_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "roughness_texture_channel");
}

void BaseMaterial3D::_add_emission_and_normal_properties() {
	ADD_GROUP("Emission", "emission_");
	_add_feature_toggle("emission_enabled", FEATURE_EMISSION);
	_add_value_property(PropertyInfo(Variant::COLOR, "emission", PROPERTY_HINT_COLOR_NO_ALPHA), "emission");
	_add_value_property(PropertyInfo(Variant::FLOAT, "emission_energy_multiplier", PROPERTY_HINT_RANGE, "0,16,0.01,or_greater"), "emission_energy_multiplier");
	_add_value_property(PropertyInfo(Variant::FLOAT, "emission_intensity", PROPERTY_HINT_RANGE, "0,100000.0,0.01,or_greater,suffix:nt"), "emission_intensity");
	_add_value_property(PropertyInfo(Variant::INT, "emission_operator", PROPERTY_HINT_ENUM, "Add,Multiply"), "emission_operator");
	_add_flag("emission_on_uv2", FLAG_EMISSION_ON_UV2);
	_add_texture("emission_texture", TEXTURE_EMISSION);

	ADD_GROUP("Normal Map", "normal_");
	_add_feature_toggle("normal_enabled", FEATURE_NORMAL_MAPPING);
	_add_value_property(PropertyInfo(Variant::FLOAT, "normal_scale", PROPERTY_HINT_RANGE, "-16,16,0.01"), "normal_scale");
	_add_texture("normal_texture", TEXTURE_NORMAL);

	ADD_GROUP("Bent Normal Map", "bent_normal_");
	_add_feature_toggle("bent_normal_enabled", FEATURE_BENT_NORMAL_MAPPING);
	_add_texture("bent_normal_texture", TEXTURE_BENT_NORMAL);
}

void BaseMaterial3D::_add_coating_properties() {
	ADD_GROUP("Rim", "rim_");
	_add_feature_toggle("rim_enabled", FEATURE_RIM);
	_add_value_property(PropertyInfo(Variant::FLOAT, "rim", PROPERTY_HINT_RANGE, "0,1,0.01"), "rim");
	_add_value_property(PropertyInfo(Variant::FLOAT, "rim_tint", PROPERTY_HINT_RANGE, "0,1,0.01"), "rim_tint");
	_add_texture("rim_texture", TEXTURE_RIM);

	ADD_GROUP("Clearcoat", "clearcoat_");
	_add_feature_toggle("clearcoat_enabled", FEATURE_CLEARCOAT);
	_add_value_property(PropertyInfo(Variant::FLOAT, "clearcoat", PROPERTY_HINT_RANGE, "0,1,0.01"), "clearcoat");
	_add_value_property(PropertyInfo(Variant::FLOAT, "clearcoat_roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "clearcoat_roughness");
	_add_texture("clearcoat_texture", TEXTURE_CLEARCOAT);

	ADD_GROUP("Anisotropy", "anisotropy_");
	_add_feature_toggle("anisotropy_enabled", FEATURE_ANISOTROPY);
	_add_value_property(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE, "-1,1,0.01"), "anisotropy");
	_add_texture("anisotropy_flowmap", TEXTURE_FLOWMAP);

	ADD_GROUP("Ambient Occlusion", "ao_");
	_add_feature_toggle("ao_enabled", FEATURE_AMBIENT_OCCLUSION);
	_add_value_property(PropertyInfo(Variant::FLOAT, "ao_light_affect", PROPERTY_HINT_RANGE, "0,1,0.01"), "ao_light_affect");
	_add_texture("ao_texture", TEXTURE_AMBIENT_OCCLUSION);
	_add_flag("ao_on_uv2", FLAG_AO_ON_UV2);
	_add_value_property(PropertyInfo(Variant::INT, "ao_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "ao_texture_channel");
}

void BaseMaterial3D::_add_height_properties() {
	ADD_GROUP("Height", "heightmap_");
	_add_feature_toggle("heightmap_enabled", FEATURE_HEIGHT_MAPPING);
	_add_value_property(PropertyInfo(Variant::FLOAT, "heightmap_scale", PROPERTY_HINT_RANGE, "-16,16,0.001"), "heightmap_scale");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "heightmap_deep_parallax"), "set_heightmap_deep_parallax", "is_heightmap_deep_parallax_enabled");
	_add_value_property(PropertyInfo(Variant::INT, "heightmap_min_layers", PROPERTY_HINT_RANGE, "1,64,1"), "heightmap_deep_parallax_min_layers");
	_add_value_property(PropertyInfo(Variant::INT, "heightmap_max_layers", PROPERTY_HINT_RANGE, "1,64,1"), "heightmap_deep_parallax_max_layers");
	_add_value_property(PropertyInfo(Variant::BOOL, "heightmap_flip_tangent"), "heightmap_deep_parallax_flip_tangent");
	_add_value_property(PropertyInfo(Variant::BOOL, "heightmap_flip_binormal"), "heightmap_deep_parallax_flip_binormal");
	_add_texture("heightmap_texture", TEXTURE_HEIGHTMAP);
	_add_flag("heightmap_flip_texture", FLAG_INVERT_HEIGHTMAP);
}

void BaseMaterial3D::_add_scattering_properties() {
	ADD_GROUP("Subsurf Scatter", "subsurf_scatter_");
	_add_feature_toggle("subsurf_scatter_enabled", FEATURE_SUBSURFACE_SCATTERING);
	_add_value_property(PropertyInfo(Variant::FLOAT, "subsurf_scatter_strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "subsurface_scattering_strength");
	_add_flag("subsurf_scatter_skin_mode", FLAG_SUBSURFACE_MODE_SKIN);
	_add_texture("subsurf_scatter_texture", TEXTURE_SUBSURFACE_SCATTERING);

	ADD_SUBGROUP("Transmittance", "subsurf_scatter_transmittance_");
	_add_feature_toggle("subsurf_scatter_transmittance_enabled", FEATURE_SUBSURFACE_TRANSMITTANCE);
	_add_value_property(PropertyInfo(Variant::COLOR, "subsurf_scatter_transmittance_color"), "transmittance_color");
	_add_texture("subsurf_scatter_transmittance_texture", TEXTURE_SUBSURFACE_TRANSMITTANCE);
	_add_value_property(PropertyInfo(Variant::FLOAT, "subsurf_scatter_transmittance_depth", PROPERTY_HINT_RANGE, "0.001,8,0.001,or_greater"), "transmittance_depth");
	_add_value_property(PropertyInfo(Variant::FLOAT, "subsurf_scatter_transmittance_boost", PROPERTY_HINT_RANGE, "0.00,1.0,0.01"), "transmittance_boost");

	ADD_GROUP("Back Lighting", "backlight_");
	_add_feature_toggle("backlight_enabled", FEATURE_BACKLIGHT);
	_add_value_property(PropertyInfo(Variant::COLOR, "backlight", PROPERTY_HINT_COLOR_NO_ALPHA), "backlight");
	_add_texture("backlight_texture", TEXTURE_BACKLIGHT);

	ADD_GROUP("Refraction", "refraction_");
	_add_feature_toggle("refraction_enabled", FEATURE_REFRACTION);
	_add_value_property(PropertyInfo(Variant::FLOAT, "refraction_scale", PROPERTY_HINT_RANGE, "-1,1,0.01"), "refraction");
	_add_texture("refraction_texture", TEXTURE_REFRACTION);
	_add_value_property(PropertyInfo(Variant::INT, "refraction_texture_channel", PROPERTY_HINT_ENUM, "Red,Green,Blue,Alpha,Gray"), "refraction_texture_channel");
}

void BaseMaterial3D::_add_detail_and_uv_properties() {
	ADD_GROUP("Detail", "detail_");
	_add_feature_toggle("detail_enabled", FEATURE_DETAIL);
	_add_texture("detail_mask", TEXTURE_DETAIL_MASK);
	_add_value_property(PropertyInfo(Variant::INT, "detail_blend_mode", PROPERTY_HINT_ENUM, "Mix,Add,Subtract,Multiply"), "detail_blend_mode");
	_add_value_property(PropertyInfo(Variant::INT, "detail_uv_layer", PROPERTY_HINT_ENUM, "UV1,UV2"), "detail_uv");
	_add_texture("detail_albedo", TEXTURE_DETAIL_ALBEDO);
	_add_texture("detail_normal", TEXTURE_DETAIL_NORMAL);

	ADD_GROUP("UV1", "uv1_");
	_add_value_property(PropertyInfo(Variant::VECTOR3, "uv1_scale", PROPERTY_HINT_LINK), "uv1_scale");
	_add_value_property(PropertyInfo(Variant::VECTOR3, "uv1_offset"), "uv1_offset");
	_add_flag("uv1_triplanar", FLAG_UV1_USE_TRIPLANAR);
	_add_value_property(PropertyInfo(Variant::FLOAT, "uv1_triplanar_sharpness", PROPERTY_HINT_EXP_EASING), "uv1_triplanar_blend_sharpness");
	_add_flag("uv1_world_triplanar", FLAG_UV1_USE_WORLD_TRIPLANAR);

	ADD_GROUP("UV2", "uv2_");
	_add_value_property(PropertyInfo(Variant::VECTOR3, "uv2_scale", PROPERTY_HINT_LINK), "uv2_scale");
	_add_value_property(PropertyInfo(Variant::VECTOR3, "uv2_offset"), "uv2_offset");
	_add_flag("uv2_triplanar", FLAG_UV2_USE_TRIPLANAR);
	_add_value_property(PropertyInfo(Variant::FLOAT, "uv2_triplanar_sharpness", PROPERTY_HINT_EXP_EASING), "uv2_triplanar_blend_sharpness");
	_add_flag("uv2_world_triplanar", FLAG_UV2_USE_WORLD_TRIPLANAR);

	ADD_GROUP("Sampling", "texture_");
	_add_value_property(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "texture_filter");
	_add_flag("texture_repeat", FLAG_USE_TEXTURE_REPEAT);
}

void BaseMaterial3D::_add_geometry_properties() {
	ADD_GROUP("Shadows", "");
	_add_flag("disable_receive_shadows", FLAG_DONT_RECEIVE_SHADOWS);
	_add_flag("shadow_to_opacity", FLAG_USE_SHADOW_TO_OPACITY);

	ADD_GROUP("Billboard", "billboard_");
	_add_value_property(PropertyInfo(Variant::INT, "billboard_mode", PROPERTY_HINT_ENUM, "Disabled,Enabled,Y-Billboard,Particle Billboard"), "billboard_mode");
	_add_flag("billboard_keep_scale", FLAG_BILLBOARD_KEEP_SCALE);

	ADD_GROUP("Particles Anim", "particles_anim_");
	_add_feature_toggle("particles_anim_enabled", FEATURE_PARTICLES_ANIMATION);
	_add_value_property(PropertyInfo(Variant::INT, "particles_anim_h_frames", PROPERTY_HINT_RANGE, "1,128,1"), "particles_anim_h_frames");
	_add_value_property(PropertyInfo(Variant::INT, "particles_anim_v_frames", PROPERTY_HINT_RANGE, "1,128,1"), "particles_anim_v_frames");
	_add_value_property(PropertyInfo(Variant::BOOL, "particles_anim_loop"), "particles_anim_loop");

	ADD_GROUP("Weather", "weather_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "weather_enabled"), "set_weather_enabled", "is_weather_enabled");

	ADD_GROUP("Grow", "grow_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "grow", PROPERTY_HINT_GROUP_ENABLE), "set_grow_enabled", "is_grow_enabled");
	_add_value_property(PropertyInfo(Variant::FLOAT, "grow_amount", PROPERTY_HINT_RANGE, "-16,16,0.001,suffix:m"), "grow");

	ADD_GROUP("Wind", "wind_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "wind", PROPERTY_HINT_GROUP_ENABLE), "set_wind_enabled", "is_wind_enabled");
	_add_value_property(PropertyInfo(Variant::FLOAT, "wind_bend", PROPERTY_HINT_RANGE, "0,4,0.001,or_greater,suffix:m"), "wind_bend");
	_add_value_property(PropertyInfo(Variant::FLOAT, "wind_height", PROPERTY_HINT_RANGE, "0.01,50,0.01,or_greater,suffix:m"), "wind_height");
	_add_value_property(PropertyInfo(Variant::FLOAT, "wind_flutter", PROPERTY_HINT_RANGE, "0,0.5,0.001,or_greater,suffix:m"), "wind_flutter");
	_add_value_property(PropertyInfo(Variant::FLOAT, "wind_sway", PROPERTY_HINT_RANGE, "0,2,0.001,or_greater,suffix:m"), "wind_sway");

	ADD_GROUP("Transform", "");
	_add_flag("fixed_size", FLAG_FIXED_SIZE);
	_add_flag("use_point_size", FLAG_USE_POINT_SIZE);
	_add_value_property(PropertyInfo(Variant::FLOAT, "point_size", PROPERTY_HINT_RANGE, "0.1,128,0.1,suffix:px"), "point_size");
	_add_flag("use_particle_trails", FLAG_PARTICLE_TRAILS_MODE);
	_add_flag("use_z_clip_scale", FLAG_USE_Z_CLIP_SCALE);
	_add_value_property(PropertyInfo(Variant::FLOAT, "z_clip_scale", PROPERTY_HINT_RANGE, "0.01,1.0,0.01"), "z_clip_scale");
	_add_flag("use_fov_override", FLAG_USE_FOV_OVERRIDE);
	_add_value_property(PropertyInfo(Variant::FLOAT, "fov_override", PROPERTY_HINT_RANGE, "1,179,0.1,degrees"), "fov_override");
}

void BaseMaterial3D::_add_fade_and_stencil_properties() {
	ADD_GROUP("Proximity Fade", "proximity_fade_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "proximity_fade_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_proximity_fade_enabled", "is_proximity_fade_enabled");
	_add_value_property(PropertyInfo(Variant::FLOAT, "proximity_fade_distance", PROPERTY_HINT_RANGE, "0.01,4096,0.01,suffix:m"), "proximity_fade_distance");

	ADD_GROUP("MSDF", "msdf_");
	_add_value_property(PropertyInfo(Variant::FLOAT, "msdf_pixel_range", PROPERTY_HINT_RANGE, "1,100,1"), "msdf_pixel_range");
	_add_value_property(PropertyInfo(Variant::FLOAT, "msdf_outline_size", PROPERTY_HINT_RANGE, "0,250,1"), "msdf_outline_size");

	ADD_GROUP("Distance Fade", "distance_fade_");
	_add_value_property(PropertyInfo(Variant::INT, "distance_fade_mode", PROPERTY_HINT_ENUM, "Disabled,PixelAlpha,PixelDither,ObjectDither"), "distance_fade");
	_add_value_property(PropertyInfo(Variant::FLOAT, "distance_fade_min_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,suffix:m"), "distance_fade_min_distance");
	_add_value_property(PropertyInfo(Variant::FLOAT, "distance_fade_max_distance", PROPERTY_HINT_RANGE, "0,4096,0.01,suffix:m"), "distance_fade_max_distance");

	ADD_GROUP("Stencil", "stencil_");
	_add_value_property(PropertyInfo(Variant::INT, "stencil_mode", PROPERTY_HINT_ENUM, "Disabled,Outline,X-Ray,Custom"), "stencil_mode");
	_add_value_property(PropertyInfo(Variant::INT, "stencil_flags", PROPERTY_HINT_FLAGS, "Read,Write,Write Depth Fail"), "stencil_flags");
	_add_value_property(PropertyInfo(Variant::INT, "stencil_compare", PROPERTY_HINT_ENUM, "Always,Less,Equal,Less Or Equal,Greater,Not Equal,Greater Or Equal"), "stencil_compare");
	_add_value_property(PropertyInfo(Variant::INT, "stencil_reference", PROPERTY_HINT_RANGE, "0,255,1"), "stencil_reference");
	_add_value_property(PropertyInfo(Variant::COLOR, "stencil_color", PROPERTY_HINT_NONE), "stencil_effect_color");
	_add_value_property(PropertyInfo(Variant::FLOAT, "stencil_outline_thickness", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"), "stencil_effect_outline_thickness");
}

void BaseMaterial3D::_bind_constants() {
	BIND_MATERIAL_ENUM(TextureParam, TEXTURE_ALBEDO, TEXTURE_METALLIC, TEXTURE_ROUGHNESS, TEXTURE_EMISSION, TEXTURE_NORMAL, TEXTURE_BENT_NORMAL, TEXTURE_RIM, TEXTURE_CLEARCOAT, TEXTURE_FLOWMAP, TEXTURE_AMBIENT_OCCLUSION, TEXTURE_HEIGHTMAP, TEXTURE_SUBSURFACE_SCATTERING, TEXTURE_SUBSURFACE_TRANSMITTANCE, TEXTURE_BACKLIGHT, TEXTURE_REFRACTION, TEXTURE_DETAIL_MASK, TEXTURE_DETAIL_ALBEDO, TEXTURE_DETAIL_NORMAL, TEXTURE_ORM, TEXTURE_MAX);
	BIND_MATERIAL_ENUM(TextureFilter, TEXTURE_FILTER_NEAREST, TEXTURE_FILTER_LINEAR, TEXTURE_FILTER_NEAREST_WITH_MIPMAPS, TEXTURE_FILTER_LINEAR_WITH_MIPMAPS, TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC, TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC, TEXTURE_FILTER_MAX);
	BIND_MATERIAL_ENUM(DetailUV, DETAIL_UV_1, DETAIL_UV_2);
	BIND_MATERIAL_ENUM(Transparency, TRANSPARENCY_DISABLED, TRANSPARENCY_ALPHA, TRANSPARENCY_ALPHA_SCISSOR, TRANSPARENCY_ALPHA_HASH, TRANSPARENCY_ALPHA_DEPTH_PRE_PASS, TRANSPARENCY_MAX);
	BIND_MATERIAL_ENUM(ShadingMode, SHADING_MODE_UNSHADED, SHADING_MODE_PER_PIXEL, SHADING_MODE_PER_VERTEX, SHADING_MODE_MAX);
	BIND_MATERIAL_ENUM(Feature, FEATURE_EMISSION, FEATURE_NORMAL_MAPPING, FEATURE_RIM, FEATURE_CLEARCOAT, FEATURE_ANISOTROPY, FEATURE_AMBIENT_OCCLUSION, FEATURE_HEIGHT_MAPPING, FEATURE_SUBSURFACE_SCATTERING, FEATURE_SUBSURFACE_TRANSMITTANCE, FEATURE_BACKLIGHT, FEATURE_REFRACTION, FEATURE_DETAIL, FEATURE_BENT_NORMAL_MAPPING, FEATURE_PARTICLES_ANIMATION, FEATURE_MAX);
	BIND_MATERIAL_ENUM(BlendMode, BLEND_MODE_MIX, BLEND_MODE_ADD, BLEND_MODE_SUB, BLEND_MODE_MUL, BLEND_MODE_PREMULT_ALPHA);
	BIND_MATERIAL_ENUM(AlphaAntiAliasing, ALPHA_ANTIALIASING_OFF, ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE, ALPHA_ANTIALIASING_ALPHA_TO_COVERAGE_AND_TO_ONE);
	BIND_MATERIAL_ENUM(DepthDrawMode, DEPTH_DRAW_OPAQUE_ONLY, DEPTH_DRAW_ALWAYS, DEPTH_DRAW_DISABLED);
	BIND_MATERIAL_ENUM(DepthTest, DEPTH_TEST_DEFAULT, DEPTH_TEST_INVERTED);
	BIND_MATERIAL_ENUM(CullMode, CULL_BACK, CULL_FRONT, CULL_DISABLED);
	BIND_MATERIAL_ENUM(Flags, FLAG_DISABLE_DEPTH_TEST, FLAG_ALBEDO_FROM_VERTEX_COLOR, FLAG_SRGB_VERTEX_COLOR, FLAG_USE_POINT_SIZE, FLAG_FIXED_SIZE, FLAG_BILLBOARD_KEEP_SCALE, FLAG_UV1_USE_TRIPLANAR, FLAG_UV2_USE_TRIPLANAR, FLAG_UV1_USE_WORLD_TRIPLANAR, FLAG_UV2_USE_WORLD_TRIPLANAR, FLAG_AO_ON_UV2, FLAG_EMISSION_ON_UV2, FLAG_ALBEDO_TEXTURE_FORCE_SRGB, FLAG_DONT_RECEIVE_SHADOWS, FLAG_DISABLE_AMBIENT_LIGHT, FLAG_USE_SHADOW_TO_OPACITY, FLAG_USE_TEXTURE_REPEAT, FLAG_INVERT_HEIGHTMAP, FLAG_SUBSURFACE_MODE_SKIN, FLAG_PARTICLE_TRAILS_MODE, FLAG_ALBEDO_TEXTURE_MSDF, FLAG_DISABLE_FOG, FLAG_DISABLE_SPECULAR_OCCLUSION, FLAG_USE_Z_CLIP_SCALE, FLAG_USE_FOV_OVERRIDE, FLAG_MAX);
	BIND_MATERIAL_ENUM(DiffuseMode, DIFFUSE_BURLEY, DIFFUSE_LAMBERT, DIFFUSE_LAMBERT_WRAP, DIFFUSE_TOON);
	BIND_MATERIAL_ENUM(SpecularMode, SPECULAR_SCHLICK_GGX, SPECULAR_TOON, SPECULAR_DISABLED);
	BIND_MATERIAL_ENUM(BillboardMode, BILLBOARD_DISABLED, BILLBOARD_ENABLED, BILLBOARD_FIXED_Y, BILLBOARD_PARTICLES);
	BIND_MATERIAL_ENUM(TextureChannel, TEXTURE_CHANNEL_RED, TEXTURE_CHANNEL_GREEN, TEXTURE_CHANNEL_BLUE, TEXTURE_CHANNEL_ALPHA, TEXTURE_CHANNEL_GRAYSCALE);
	BIND_MATERIAL_ENUM(EmissionOperator, EMISSION_OP_ADD, EMISSION_OP_MULTIPLY);
	BIND_MATERIAL_ENUM(DistanceFadeMode, DISTANCE_FADE_DISABLED, DISTANCE_FADE_PIXEL_ALPHA, DISTANCE_FADE_PIXEL_DITHER, DISTANCE_FADE_OBJECT_DITHER);
	BIND_MATERIAL_ENUM(StencilMode, STENCIL_MODE_DISABLED, STENCIL_MODE_OUTLINE, STENCIL_MODE_XRAY, STENCIL_MODE_CUSTOM);
	BIND_MATERIAL_ENUM(StencilFlags, STENCIL_FLAG_READ, STENCIL_FLAG_WRITE, STENCIL_FLAG_WRITE_DEPTH_FAIL);
	BIND_MATERIAL_ENUM(StencilCompare, STENCIL_COMPARE_ALWAYS, STENCIL_COMPARE_LESS, STENCIL_COMPARE_EQUAL, STENCIL_COMPARE_LESS_OR_EQUAL, STENCIL_COMPARE_GREATER, STENCIL_COMPARE_NOT_EQUAL, STENCIL_COMPARE_GREATER_OR_EQUAL);
}
