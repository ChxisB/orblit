/**************************************************************************/
/*  base_material_3d_setters.cpp                                          */

#include "core/config/project_settings.h"
#include "scene/resources/material.h"

// Uniforms sent straight to the shader.
void BaseMaterial3D::set_albedo(const Color &in_albedo) {
	_store_uniform(albedo, in_albedo, CACHED_NAME("albedo"));
}

void BaseMaterial3D::set_metallic(float in_metallic) {
	_store_uniform(metallic, in_metallic, CACHED_NAME("metallic"));
}

void BaseMaterial3D::set_specular(float in_specular) {
	_store_uniform(specular, in_specular, CACHED_NAME("specular"));
}

void BaseMaterial3D::set_roughness(float in_roughness) {
	_store_uniform(roughness, in_roughness, CACHED_NAME("roughness"));
}

void BaseMaterial3D::set_emission(const Color &in_emission) {
	_store_uniform(emission, in_emission, CACHED_NAME("emission"));
}

void BaseMaterial3D::set_normal_scale(float in_normal_scale) {
	_store_uniform(normal_scale, in_normal_scale, CACHED_NAME("normal_scale"));
}

void BaseMaterial3D::set_rim(float in_rim) {
	_store_uniform(rim, in_rim, CACHED_NAME("rim"));
}

void BaseMaterial3D::set_rim_tint(float in_rim_tint) {
	_store_uniform(rim_tint, in_rim_tint, CACHED_NAME("rim_tint"));
}

void BaseMaterial3D::set_clearcoat(float in_clearcoat) {
	_store_uniform(clearcoat, in_clearcoat, CACHED_NAME("clearcoat"));
}

void BaseMaterial3D::set_clearcoat_roughness(float in_clearcoat_roughness) {
	_store_uniform(clearcoat_roughness, in_clearcoat_roughness, CACHED_NAME("clearcoat_roughness"));
}

void BaseMaterial3D::set_anisotropy(float in_anisotropy) {
	_store_uniform(anisotropy, in_anisotropy, CACHED_NAME("anisotropy_ratio"));
}

void BaseMaterial3D::set_ao_light_affect(float in_ao_light_affect) {
	_store_uniform(ao_light_affect, in_ao_light_affect, CACHED_NAME("ao_light_affect"));
}

void BaseMaterial3D::set_heightmap_scale(float in_heightmap_scale) {
	_store_uniform(heightmap_scale, in_heightmap_scale, CACHED_NAME("heightmap_scale"));
}

void BaseMaterial3D::set_heightmap_deep_parallax_min_layers(int in_layer) {
	_store_uniform(deep_parallax_min_layers, in_layer, CACHED_NAME("heightmap_min_layers"));
}

void BaseMaterial3D::set_heightmap_deep_parallax_max_layers(int in_layer) {
	_store_uniform(deep_parallax_max_layers, in_layer, CACHED_NAME("heightmap_max_layers"));
}

void BaseMaterial3D::set_subsurface_scattering_strength(float in_subsurface_scattering_strength) {
	_store_uniform(subsurface_scattering_strength, in_subsurface_scattering_strength, CACHED_NAME("subsurface_scattering_strength"));
}

void BaseMaterial3D::set_transmittance_color(const Color &in_color) {
	_store_uniform(transmittance_color, in_color, CACHED_NAME("transmittance_color"));
}

void BaseMaterial3D::set_transmittance_depth(float in_depth) {
	_store_uniform(transmittance_depth, in_depth, CACHED_NAME("transmittance_depth"));
}

void BaseMaterial3D::set_transmittance_boost(float in_boost) {
	_store_uniform(transmittance_boost, in_boost, CACHED_NAME("transmittance_boost"));
}

void BaseMaterial3D::set_backlight(const Color &in_backlight) {
	_store_uniform(backlight, in_backlight, CACHED_NAME("backlight"));
}

void BaseMaterial3D::set_refraction(float in_refraction) {
	_store_uniform(refraction, in_refraction, CACHED_NAME("refraction"));
}

void BaseMaterial3D::set_uv1_scale(const Vector3 &in_scale) {
	_store_uniform(uv1_scale, in_scale, CACHED_NAME("uv1_scale"));
}

void BaseMaterial3D::set_uv1_offset(const Vector3 &in_offset) {
	_store_uniform(uv1_offset, in_offset, CACHED_NAME("uv1_offset"));
}

void BaseMaterial3D::set_uv2_scale(const Vector3 &in_scale) {
	_store_uniform(uv2_scale, in_scale, CACHED_NAME("uv2_scale"));
}

void BaseMaterial3D::set_uv2_offset(const Vector3 &in_offset) {
	_store_uniform(uv2_offset, in_offset, CACHED_NAME("uv2_offset"));
}

void BaseMaterial3D::set_particles_anim_h_frames(int in_frames) {
	_store_uniform(particles_anim_h_frames, in_frames, CACHED_NAME("particles_anim_h_frames"));
}

void BaseMaterial3D::set_particles_anim_v_frames(int in_frames) {
	_store_uniform(particles_anim_v_frames, in_frames, CACHED_NAME("particles_anim_v_frames"));
}

void BaseMaterial3D::set_particles_anim_loop(bool in_loop) {
	_store_uniform(particles_anim_loop, in_loop, CACHED_NAME("particles_anim_loop"));
}

void BaseMaterial3D::set_alpha_scissor_threshold(float in_threshold) {
	_store_uniform(alpha_scissor_threshold, in_threshold, CACHED_NAME("alpha_scissor_threshold"));
}

void BaseMaterial3D::set_alpha_hash_scale(float in_scale) {
	_store_uniform(alpha_hash_scale, in_scale, CACHED_NAME("alpha_hash_scale"));
}

void BaseMaterial3D::set_alpha_antialiasing_edge(float in_edge) {
	_store_uniform(alpha_antialiasing_edge, in_edge, CACHED_NAME("alpha_antialiasing_edge"));
}

void BaseMaterial3D::set_grow(float in_grow) {
	_store_uniform(grow, in_grow, CACHED_NAME("grow"));
}

void BaseMaterial3D::set_wind_bend(float in_bend) {
	_store_uniform(wind_bend, in_bend, CACHED_NAME("wind_bend"));
}

void BaseMaterial3D::set_wind_height(float in_height) {
	// The shader divides by it.
	_store_uniform(wind_height, MAX(in_height, 0.001f), CACHED_NAME("wind_height"));
}

void BaseMaterial3D::set_wind_flutter(float in_flutter) {
	_store_uniform(wind_flutter, in_flutter, CACHED_NAME("wind_flutter"));
}

void BaseMaterial3D::set_wind_sway(float in_sway) {
	_store_uniform(wind_sway, MAX(in_sway, 0.0f), CACHED_NAME("wind_sway"));
}

void BaseMaterial3D::set_point_size(float in_point_size) {
	_store_uniform(point_size, in_point_size, CACHED_NAME("point_size"));
}

void BaseMaterial3D::set_z_clip_scale(float in_z_clip_scale) {
	_store_uniform(z_clip_scale, in_z_clip_scale, CACHED_NAME("z_clip_scale"));
}

void BaseMaterial3D::set_fov_override(float in_fov_override) {
	_store_uniform(fov_override, in_fov_override, CACHED_NAME("fov_override"));
}

void BaseMaterial3D::set_msdf_pixel_range(float in_range) {
	_store_uniform(msdf_pixel_range, in_range, CACHED_NAME("msdf_pixel_range"));
}

void BaseMaterial3D::set_msdf_outline_size(float in_size) {
	_store_uniform(msdf_outline_size, in_size, CACHED_NAME("msdf_outline_size"));
}

void BaseMaterial3D::set_distance_fade_min_distance(float in_distance) {
	_store_uniform(distance_fade_min_distance, in_distance, CACHED_NAME("distance_fade_min"));
}

void BaseMaterial3D::set_distance_fade_max_distance(float in_distance) {
	_store_uniform(distance_fade_max_distance, in_distance, CACHED_NAME("distance_fade_max"));
}

// Choices that pick a different shader.
void BaseMaterial3D::set_blend_mode(BlendMode in_mode) {
	_switch_variant(blend_mode, in_mode);
}

void BaseMaterial3D::set_cull_mode(CullMode in_mode) {
	_switch_variant(cull_mode, in_mode);
}

void BaseMaterial3D::set_depth_draw_mode(DepthDrawMode in_mode) {
	_switch_variant(depth_draw_mode, in_mode);
}

void BaseMaterial3D::set_depth_test(DepthTest in_test) {
	_switch_variant(depth_test, in_test);
}

void BaseMaterial3D::set_diffuse_mode(DiffuseMode in_mode) {
	_switch_variant(diffuse_mode, in_mode);
}

void BaseMaterial3D::set_specular_mode(SpecularMode in_mode) {
	_switch_variant(specular_mode, in_mode);
}

void BaseMaterial3D::set_detail_uv(DetailUV in_detail_uv) {
	_switch_variant(detail_uv, in_detail_uv);
}

void BaseMaterial3D::set_emission_operator(EmissionOperator in_op) {
	_switch_variant(emission_op, in_op);
}

void BaseMaterial3D::set_detail_blend_mode(BlendMode in_mode) {
	detail_blend_mode = in_mode;
	_queue_shader_change();
}

void BaseMaterial3D::set_texture_filter(TextureFilter in_filter) {
	texture_filter = in_filter;
	_queue_shader_change();
}

// These also show or hide properties in the inspector.
void BaseMaterial3D::set_transparency(Transparency in_transparency) {
	_switch_layout(transparency, in_transparency);
}

void BaseMaterial3D::set_alpha_antialiasing(AlphaAntiAliasing in_alpha_aa) {
	_switch_layout(alpha_antialiasing_mode, in_alpha_aa);
}

void BaseMaterial3D::set_shading_mode(ShadingMode in_shading_mode) {
	_switch_layout(shading_mode, in_shading_mode);
}

void BaseMaterial3D::set_billboard_mode(BillboardMode in_mode) {
	billboard_mode = in_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_heightmap_deep_parallax(bool in_enable) {
	deep_parallax = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_grow_enabled(bool in_enable) {
	grow_enabled = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_wind_enabled(bool in_enable) {
	wind_enabled = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_weather_enabled(bool in_enable) {
	weather_enabled = in_enable;
	_queue_shader_change();
}

void BaseMaterial3D::set_proximity_fade_enabled(bool in_enable) {
	proximity_fade_enabled = in_enable;
	_queue_shader_change();
	notify_property_list_changed();
}

void BaseMaterial3D::set_distance_fade(DistanceFadeMode in_mode) {
	distance_fade = in_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

// Setters that convert or check their value first.
void BaseMaterial3D::set_emission_energy_multiplier(float in_emission_energy_multiplier) {
	emission_energy_multiplier = in_emission_energy_multiplier;
	// With physical light units the shader takes nits, the multiplier times the intensity.
	const bool physical = GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units");
	const float intensity = physical ? emission_intensity : 1.0f;
	_material_set_param(CACHED_NAME("emission_energy"), emission_energy_multiplier * intensity);
}

void BaseMaterial3D::set_emission_intensity(float in_emission_intensity) {
	RETURN_IF_EDITOR_MSG(!GET_PROJECT_SETTING_CACHED(bool, "rendering/lights_and_shadows/use_physical_light_units"), "Cannot set material emission intensity when Physical Light Units disabled.");
	emission_intensity = in_emission_intensity;
	_material_set_param(CACHED_NAME("emission_energy"), emission_energy_multiplier * emission_intensity);
}

// Triplanar blending produces NaNs for sharpness below 0 or above 150.
void BaseMaterial3D::set_uv1_triplanar_blend_sharpness(float in_sharpness) {
	_store_uniform<float>(uv1_triplanar_sharpness, CLAMP(in_sharpness, 0.0, 150.0), CACHED_NAME("uv1_blend_sharpness"));
}

void BaseMaterial3D::set_uv2_triplanar_blend_sharpness(float in_sharpness) {
	_store_uniform<float>(uv2_triplanar_sharpness, CLAMP(in_sharpness, 0.0, 150.0), CACHED_NAME("uv2_blend_sharpness"));
}

void BaseMaterial3D::set_proximity_fade_distance(float in_distance) {
	_store_uniform<float>(proximity_fade_distance, MAX(in_distance, 0.01), CACHED_NAME("proximity_fade_distance"));
}

// One uniform mirrors the height map on either tangent axis.
void BaseMaterial3D::set_heightmap_deep_parallax_flip_tangent(bool in_flip) {
	heightmap_parallax_flip_tangent = in_flip;
	_send_heightmap_flip();
}

void BaseMaterial3D::set_heightmap_deep_parallax_flip_binormal(bool in_flip) {
	heightmap_parallax_flip_binormal = in_flip;
	_send_heightmap_flip();
}

void BaseMaterial3D::_send_heightmap_flip() {
	const Vector2 flip(heightmap_parallax_flip_tangent ? -1 : 1, heightmap_parallax_flip_binormal ? -1 : 1);
	_material_set_param(CACHED_NAME("heightmap_flip"), flip);
}

// The shader takes the dot product of a sample with this to read one channel.
static Vector4 material_channel_mask(BaseMaterial3D::TextureChannel in_channel) {
	Vector4 mask;
	if (in_channel == BaseMaterial3D::TEXTURE_CHANNEL_GRAYSCALE) {
		const real_t third = 0.3333333;
		mask = Vector4(third, third, third, 0);
	} else {
		mask[in_channel] = 1;
	}
	return mask;
}

void BaseMaterial3D::set_metallic_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	metallic_texture_channel = in_channel;
	_material_set_param(CACHED_NAME("metallic_texture_channel"), material_channel_mask(in_channel));
}

// Roughness is read while importing normal maps, so the shader names its channel itself.
void BaseMaterial3D::set_roughness_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	roughness_texture_channel = in_channel;
	_queue_shader_change();
}

void BaseMaterial3D::set_ao_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	ao_texture_channel = in_channel;
	_material_set_param(CACHED_NAME("ao_texture_channel"), material_channel_mask(in_channel));
}

void BaseMaterial3D::set_refraction_texture_channel(TextureChannel in_channel) {
	RETURN_IF_BAD_INDEX(in_channel, 5);
	refraction_texture_channel = in_channel;
	_material_set_param(CACHED_NAME("refraction_texture_channel"), material_channel_mask(in_channel));
}

// Transparent materials draw last, over everything, with no depth test.
void BaseMaterial3D::set_on_top_of_alpha() {
	set_transparency(TRANSPARENCY_DISABLED);
	set_render_priority(RENDER_PRIORITY_MAX);
	set_flag(FLAG_DISABLE_DEPTH_TEST, true);
}
