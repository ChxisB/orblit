/**************************************************************************/
/*  particle_process_material_params.cpp                                  */

// The uniforms behind each Parameter, and the setters of per particle values
// and colors.

#include "core/object/class_registry.h"
#include "scene/resources/particle_process_material.h"
#include "systems/rendering/rendering_system.h"

#include <iterator>

struct ParticleProcessMaterial::ParamUniforms {
	StringName min;
	StringName max;
	StringName texture;
};

ParticleProcessMaterial::ParamUniforms *ParticleProcessMaterial::param_uniforms = nullptr;

struct ParticleParamRow {
	const char *min_uniform;
	const char *max_uniform;
	const char *texture_uniform;
	// The range a new curve starts with. Equal ends leave the curve alone.
	float curve_low;
	float curve_high;
	// Some sliders only show while this curve is set.
	bool relists_properties;
};

// One row per Parameter, in enum order. No name means the shader has no such
// uniform.
static const ParticleParamRow particle_param_rows[] = {
	{ "initial_linear_velocity_min", "initial_linear_velocity_max", nullptr, 0, 0, false },
	{ "angular_velocity_min", "angular_velocity_max", "angular_velocity_texture", -360, 360, false },
	{ "orbit_velocity_min", "orbit_velocity_max", "orbit_velocity_curve", -2, 2, true },
	{ "linear_accel_min", "linear_accel_max", "linear_accel_texture", -200, 200, false },
	{ "radial_accel_min", "radial_accel_max", "radial_accel_texture", -200, 200, false },
	{ "tangent_accel_min", "tangent_accel_max", "tangent_accel_texture", -200, 200, false },
	{ "damping_min", "damping_max", "damping_texture", 0, 100, false },
	{ "initial_angle_min", "initial_angle_max", "angle_texture", -1, 1, false },
	{ "scale_min", "scale_max", "scale_curve", 0, 1, false },
	{ "hue_variation_min", "hue_variation_max", "hue_rot_curve", -1, 1, false },
	{ "anim_speed_min", "anim_speed_max", "animation_speed_curve", 0, 200, false },
	{ "anim_offset_min", "anim_offset_max", "animation_offset_curve", 0, 0, false },
	{ nullptr, nullptr, "turbulence_influence_over_life", 0, 1, false },
	{ "turbulence_influence_min", "turbulence_influence_max", nullptr, 0, 0, false },
	{ "turbulence_initial_displacement_min", "turbulence_initial_displacement_max", nullptr, 0, 0, false },
	{ "radial_velocity_min", "radial_velocity_max", "radial_velocity_curve", 0, 0, false },
	{ "directional_velocity_min", "directional_velocity_max", "directional_velocity_curve", 0, 0, true },
	{ "scale_over_velocity_min", "scale_over_velocity_max", "scale_over_velocity_curve", 0, 3, true },
};
static_assert(std::size(particle_param_rows) == ParticleProcessMaterial::PARAM_MAX, "One row per particle parameter.");

void ParticleProcessMaterial::init_shaders() {
	param_uniforms = heap_new_array(ParamUniforms, PARAM_MAX);
	for (int i = 0; i < PARAM_MAX; i++) {
		param_uniforms[i].min = StringName(particle_param_rows[i].min_uniform);
		param_uniforms[i].max = StringName(particle_param_rows[i].max_uniform);
		param_uniforms[i].texture = StringName(particle_param_rows[i].texture_uniform);
	}
}

void ParticleProcessMaterial::finish_shaders() {
	dirty_materials.clear();

	heap_delete_array(param_uniforms);
	param_uniforms = nullptr;
}

void ParticleProcessMaterial::_set_uniform(const StringName &in_uniform, const Variant &in_value) {
	RS::get_singleton()->material_set_param(_get_material(), in_uniform, in_value);
}

void ParticleProcessMaterial::_set_texture_uniform(const StringName &in_uniform, const Ref<Texture2D> &in_texture) {
	_set_uniform(in_uniform, in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant());
}

void ParticleProcessMaterial::_set_feature_texture(Ref<Texture2D> &r_texture, const StringName &in_uniform, const Ref<Texture2D> &in_texture) {
	r_texture = in_texture;
	_set_texture_uniform(in_uniform, in_texture);
	_queue_shader_change();
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_param(Parameter in_param, const Vector2 &in_value) {
	set_param_min(in_param, in_value.x);
	set_param_max(in_param, in_value.y);
}

Vector2 ParticleProcessMaterial::get_param(Parameter in_param) const {
	return Vector2(get_param_min(in_param), get_param_max(in_param));
}

// A minimum above the maximum drags the maximum with it, and the other way round.
void ParticleProcessMaterial::set_param_min(Parameter in_param, float in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	params_min[in_param] = in_value;
	if (params_min[in_param] > params_max[in_param]) {
		set_param_max(in_param, in_value);
	}
	if (!param_uniforms[in_param].min.is_empty()) {
		_set_uniform(param_uniforms[in_param].min, in_value);
	}
}

float ParticleProcessMaterial::get_param_min(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return params_min[in_param];
}

void ParticleProcessMaterial::set_param_max(Parameter in_param, float in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	params_max[in_param] = in_value;
	if (params_min[in_param] > params_max[in_param]) {
		set_param_min(in_param, in_value);
	}
	if (!param_uniforms[in_param].max.is_empty()) {
		_set_uniform(param_uniforms[in_param].max, in_value);
	}
}

float ParticleProcessMaterial::get_param_max(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return params_max[in_param];
}

// Gives a curve that was never edited the value range of its new use.
static void particle_default_curve_range(const Ref<Texture2D> &in_texture, float in_low, float in_high) {
	const Ref<CurveTexture> curve = in_texture;
	if (curve.is_valid()) {
		curve->ensure_default_setup(in_low, in_high);
		return;
	}
	const Ref<CurveXYZTexture> curve_xyz = in_texture;
	if (curve_xyz.is_valid()) {
		curve_xyz->ensure_default_setup(in_low, in_high);
	}
}

void ParticleProcessMaterial::set_param_texture(Parameter in_param, const Ref<Texture2D> &in_texture) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	tex_parameters[in_param] = in_texture;

	const ParticleParamRow &row = particle_param_rows[in_param];
	if (!param_uniforms[in_param].texture.is_empty()) {
		_set_texture_uniform(param_uniforms[in_param].texture, in_texture);
		if (row.curve_low < row.curve_high) {
			particle_default_curve_range(in_texture, row.curve_low, row.curve_high);
		}
		if (row.relists_properties) {
			notify_property_list_changed();
		}
	}

	_queue_shader_change();
}

Ref<Texture2D> ParticleProcessMaterial::get_param_texture(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, Ref<Texture2D>());

	return tex_parameters[in_param];
}

void ParticleProcessMaterial::set_particle_flag(ParticleFlags in_particle_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX);
	particle_flags[in_particle_flag] = in_enable;
	_queue_shader_change();
	if (in_particle_flag == PARTICLE_FLAG_DISABLE_Z) {
		notify_property_list_changed();
	}
}

bool ParticleProcessMaterial::get_particle_flag(ParticleFlags in_particle_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX, false);
	return particle_flags[in_particle_flag];
}

void ParticleProcessMaterial::set_color(const Color &in_color) {
	color = in_color;
	_set_uniform(CACHED_NAME("color_value"), in_color);
}

void ParticleProcessMaterial::set_color_ramp(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(color_ramp, CACHED_NAME("color_ramp"), in_texture);
}

void ParticleProcessMaterial::set_color_initial_ramp(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(color_initial_ramp, CACHED_NAME("color_initial_ramp"), in_texture);
}

void ParticleProcessMaterial::set_alpha_curve(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(alpha_curve, CACHED_NAME("alpha_curve"), in_texture);
}

void ParticleProcessMaterial::set_emission_curve(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(emission_curve, CACHED_NAME("emission_curve"), in_texture);
}

void ParticleProcessMaterial::set_velocity_limit_curve(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(velocity_limit_curve, CACHED_NAME("velocity_limit_curve"), in_texture);
}
