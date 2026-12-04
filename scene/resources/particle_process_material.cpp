/**************************************************************************/
/*  particle_process_material.cpp                                         */

#include "particle_process_material.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/particle_process_shader.h"
#include "systems/rendering/rendering_system.h"

Mutex ParticleProcessMaterial::dirty_materials_mutex;
SelfList<ParticleProcessMaterial>::List ParticleProcessMaterial::dirty_materials;
Mutex ParticleProcessMaterial::shader_map_mutex;
HashMap<ParticleProcessMaterial::MaterialKey, ParticleProcessMaterial::ShaderData, ParticleProcessMaterial::MaterialKey> ParticleProcessMaterial::shader_map;
RBSet<String> ParticleProcessMaterial::min_max_properties;
ParticleProcessMaterial::ShaderNames *ParticleProcessMaterial::shader_names = nullptr;

void ParticleProcessMaterial::init_shaders() {
	shader_names = heap_new(ShaderNames);

	shader_names->direction = "direction";
	shader_names->spread = "spread";
	shader_names->flatness = "flatness";
	shader_names->initial_linear_velocity_min = "initial_linear_velocity_min";
	shader_names->initial_angle_min = "initial_angle_min";
	shader_names->angular_velocity_min = "angular_velocity_min";
	shader_names->orbit_velocity_min = "orbit_velocity_min";
	shader_names->radial_velocity_min = "radial_velocity_min";
	shader_names->linear_accel_min = "linear_accel_min";
	shader_names->radial_accel_min = "radial_accel_min";
	shader_names->tangent_accel_min = "tangent_accel_min";
	shader_names->damping_min = "damping_min";
	shader_names->scale_min = "scale_min";
	shader_names->hue_variation_min = "hue_variation_min";
	shader_names->anim_speed_min = "anim_speed_min";
	shader_names->anim_offset_min = "anim_offset_min";
	shader_names->directional_velocity_min = "directional_velocity_min";
	shader_names->scale_over_velocity_min = "scale_over_velocity_min";
	shader_names->scale_3d_min = "scale_3d_min";
	shader_names->rotation_3d_min = "rotation_3d_min";

	shader_names->initial_linear_velocity_max = "initial_linear_velocity_max";
	shader_names->initial_angle_max = "initial_angle_max";
	shader_names->angular_velocity_max = "angular_velocity_max";
	shader_names->orbit_velocity_max = "orbit_velocity_max";
	shader_names->radial_velocity_max = "radial_velocity_max";
	shader_names->linear_accel_max = "linear_accel_max";
	shader_names->radial_accel_max = "radial_accel_max";
	shader_names->tangent_accel_max = "tangent_accel_max";
	shader_names->damping_max = "damping_max";
	shader_names->scale_max = "scale_max";
	shader_names->hue_variation_max = "hue_variation_max";
	shader_names->anim_speed_max = "anim_speed_max";
	shader_names->anim_offset_max = "anim_offset_max";
	shader_names->directional_velocity_max = "directional_velocity_max";
	shader_names->scale_over_velocity_max = "scale_over_velocity_max";
	shader_names->scale_3d_max = "scale_3d_max";
	shader_names->rotation_3d_max = "rotation_3d_max";

	shader_names->angle_texture = "angle_texture";
	shader_names->angular_velocity_texture = "angular_velocity_texture";
	shader_names->orbit_velocity_texture = "orbit_velocity_curve";
	shader_names->radial_velocity_texture = "radial_velocity_curve";
	shader_names->linear_accel_texture = "linear_accel_texture";
	shader_names->radial_accel_texture = "radial_accel_texture";
	shader_names->tangent_accel_texture = "tangent_accel_texture";
	shader_names->damping_texture = "damping_texture";
	shader_names->scale_texture = "scale_curve";
	shader_names->hue_variation_texture = "hue_rot_curve";
	shader_names->anim_speed_texture = "animation_speed_curve";
	shader_names->anim_offset_texture = "animation_offset_curve";
	shader_names->directional_velocity_texture = "directional_velocity_curve";
	shader_names->scale_over_velocity_texture = "scale_over_velocity_curve";

	shader_names->color = "color_value";
	shader_names->color_ramp = "color_ramp";
	shader_names->alpha_ramp = "alpha_curve";
	shader_names->emission_ramp = "emission_curve";
	shader_names->color_initial_ramp = "color_initial_ramp";
	shader_names->velocity_limit_curve = "velocity_limit_curve";
	shader_names->inherit_emitter_velocity_ratio = "inherit_emitter_velocity_ratio";
	shader_names->velocity_pivot = "velocity_pivot";
	shader_names->rotation_velocity_3d_max = "rotation_velocity_3d_max";
	shader_names->rotation_velocity_3d_min = "rotation_velocity_3d_min";
	shader_names->rotation_velocity_3d_curve = "rotation_velocity_3d_curve";

	shader_names->emission_sphere_radius = "emission_sphere_radius";
	shader_names->emission_box_extents = "emission_box_extents";
	shader_names->emission_texture_point_count = "emission_texture_point_count";
	shader_names->emission_texture_points = "emission_texture_points";
	shader_names->emission_texture_normal = "emission_texture_normal";
	shader_names->emission_texture_color = "emission_texture_color";
	shader_names->emission_ring_axis = "emission_ring_axis";
	shader_names->emission_ring_height = "emission_ring_height";
	shader_names->emission_ring_radius = "emission_ring_radius";
	shader_names->emission_ring_inner_radius = "emission_ring_inner_radius";
	shader_names->emission_ring_cone_angle = "emission_ring_cone_angle";
	shader_names->emission_shape_offset = "emission_shape_offset";
	shader_names->emission_shape_scale = "emission_shape_scale";

	shader_names->turbulence_enabled = "turbulence_enabled";
	shader_names->turbulence_noise_strength = "turbulence_noise_strength";
	shader_names->turbulence_noise_scale = "turbulence_noise_scale";
	shader_names->turbulence_noise_speed = "turbulence_noise_speed";
	shader_names->turbulence_noise_speed_random = "turbulence_noise_speed_random";
	shader_names->turbulence_influence_over_life = "turbulence_influence_over_life";
	shader_names->turbulence_influence_min = "turbulence_influence_min";
	shader_names->turbulence_influence_max = "turbulence_influence_max";
	shader_names->turbulence_initial_displacement_min = "turbulence_initial_displacement_min";
	shader_names->turbulence_initial_displacement_max = "turbulence_initial_displacement_max";

	shader_names->gravity = "gravity";

	shader_names->lifetime_randomness = "lifetime_randomness";

	shader_names->sub_emitter_frequency = "sub_emitter_frequency";
	shader_names->sub_emitter_amount_at_end = "sub_emitter_amount_at_end";
	shader_names->sub_emitter_amount_at_collision = "sub_emitter_amount_at_collision";
	shader_names->sub_emitter_amount_at_start = "sub_emitter_amount_at_start";
	shader_names->sub_emitter_keep_velocity = "sub_emitter_keep_velocity";

	shader_names->collision_friction = "collision_friction";
	shader_names->collision_bounce = "collision_bounce";
}

void ParticleProcessMaterial::finish_shaders() {
	dirty_materials.clear();

	heap_delete(shader_names);
	shader_names = nullptr;
}

void ParticleProcessMaterial::_update_shader() {
	if (!_is_initialized()) {
		_mark_ready();
	}

	const MaterialKey key = _compute_key();
	if (key == current_key || _try_switch_to_shared_shader(key)) {
		return;
	}

	// Built outside the lock. Shader creation can wait on worker threads that
	// are making materials of their own and need the same lock.
	const RID built = RS::get_singleton()->shader_create_from_code(ParticleShaderWriter(*this).write());
	_share_shader(key, built);
}

bool ParticleProcessMaterial::_try_switch_to_shared_shader(const MaterialKey &in_key) {
	MutexLock lock(shader_map_mutex);
	_try_release_shader();
	current_key = in_key;

	ShaderData *shared = shader_map.getptr(in_key);
	if (!shared) {
		return false;
	}
	_use_shader(*shared);
	return true;
}

// The caller holds shader_map_mutex.
bool ParticleProcessMaterial::_try_release_shader() {
	ShaderData *shared = shader_map.getptr(current_key);
	if (!shared) {
		return false;
	}
	shared->users--;
	if (shared->users == 0) {
		RS::get_singleton()->free_rid(shared->shader);
		shader_map.erase(current_key);
		shader_rid = RID();
	}
	return true;
}

void ParticleProcessMaterial::_share_shader(const MaterialKey &in_key, RID in_shader) {
	MutexLock lock(shader_map_mutex);
	ShaderData *shared = shader_map.getptr(in_key);
	if (unlikely(shared)) {
		// Another thread built the same shader first, so theirs is kept.
		RS::get_singleton()->free_rid(in_shader);
	} else {
		ShaderData built;
		built.shader = in_shader;
		shared = &shader_map.insert(in_key, built)->value;
	}
	_use_shader(*shared);
}

// The caller holds shader_map_mutex.
void ParticleProcessMaterial::_use_shader(ShaderData &in_shared) {
	in_shared.users++;
	shader_rid = in_shared.shader;
	RS::get_singleton()->material_set_shader(_get_material(), shader_rid);
}

void ParticleProcessMaterial::flush_changes() {
	MutexLock lock(dirty_materials_mutex);

	while (dirty_materials.first()) {
		dirty_materials.first()->self()->_update_shader();
		dirty_materials.first()->remove_from_list();
	}
}

void ParticleProcessMaterial::_queue_shader_change() {
	if (!_is_initialized()) {
		return;
	}

	MutexLock lock(dirty_materials_mutex);

	if (!element.in_list()) {
		dirty_materials.add(&element);
	}
}

bool ParticleProcessMaterial::has_min_max_property(const String &in_name_arg) {
	return min_max_properties.has(in_name_arg);
}

void ParticleProcessMaterial::set_direction(Vector3 in_direction) {
	direction = in_direction;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->direction, direction);
}

Vector3 ParticleProcessMaterial::get_direction() const {
	return direction;
}

void ParticleProcessMaterial::set_spread(float in_spread) {
	spread = in_spread;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->spread, in_spread);
}

float ParticleProcessMaterial::get_spread() const {
	return spread;
}

void ParticleProcessMaterial::set_flatness(float in_flatness) {
	flatness = in_flatness;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->flatness, in_flatness);
}

float ParticleProcessMaterial::get_flatness() const {
	return flatness;
}

void ParticleProcessMaterial::set_velocity_pivot(const Vector3 &in_pivot) {
	velocity_pivot = in_pivot;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->velocity_pivot, in_pivot);
}

Vector3 ParticleProcessMaterial::get_velocity_pivot() {
	return velocity_pivot;
}

void ParticleProcessMaterial::set_param(Parameter in_param, const Vector2 &in_value) {
	set_param_min(in_param, in_value.x);
	set_param_max(in_param, in_value.y);
}

Vector2 ParticleProcessMaterial::get_param(Parameter in_param) const {
	return Vector2(get_param_min(in_param), get_param_max(in_param));
}

void ParticleProcessMaterial::set_param_min(Parameter in_param, float in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	params_min[in_param] = in_value;
	if (params_min[in_param] > params_max[in_param]) {
		set_param_max(in_param, in_value);
	}

	switch (in_param) {
		case PARAM_INITIAL_LINEAR_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->initial_linear_velocity_min, in_value);
		} break;
		case PARAM_ANGULAR_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->angular_velocity_min, in_value);
		} break;
		case PARAM_ORBIT_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->orbit_velocity_min, in_value);
		} break;
		case PARAM_LINEAR_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->linear_accel_min, in_value);
		} break;
		case PARAM_RADIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_accel_min, in_value);
		} break;
		case PARAM_TANGENTIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->tangent_accel_min, in_value);
		} break;
		case PARAM_DAMPING: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->damping_min, in_value);
		} break;
		case PARAM_ANGLE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->initial_angle_min, in_value);
		} break;
		case PARAM_SCALE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_min, in_value);
		} break;
		case PARAM_HUE_VARIATION: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->hue_variation_min, in_value);
		} break;
		case PARAM_ANIM_SPEED: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_speed_min, in_value);
		} break;
		case PARAM_ANIM_OFFSET: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_offset_min, in_value);
		} break;
		case PARAM_TURB_VEL_INFLUENCE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_influence_min, in_value);
		} break;
		case PARAM_TURB_INIT_DISPLACEMENT: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_initial_displacement_min, in_value);
		} break;
		case PARAM_TURB_INFLUENCE_OVER_LIFE: {
			// Can't happen, but silences warning
		} break;
		case PARAM_RADIAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_velocity_min, in_value);
		} break;
		case PARAM_SCALE_OVER_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_over_velocity_min, in_value);
		} break;
		case PARAM_DIRECTIONAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->directional_velocity_min, in_value);
		} break;
		case PARAM_MAX:
			break; // Can't happen, but silences warning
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

	switch (in_param) {
		case PARAM_INITIAL_LINEAR_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->initial_linear_velocity_max, in_value);
		} break;
		case PARAM_ANGULAR_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->angular_velocity_max, in_value);
		} break;
		case PARAM_ORBIT_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->orbit_velocity_max, in_value);
		} break;
		case PARAM_LINEAR_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->linear_accel_max, in_value);
		} break;
		case PARAM_RADIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_accel_max, in_value);
		} break;
		case PARAM_TANGENTIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->tangent_accel_max, in_value);
		} break;
		case PARAM_DAMPING: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->damping_max, in_value);
		} break;
		case PARAM_ANGLE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->initial_angle_max, in_value);
		} break;
		case PARAM_SCALE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_max, in_value);
		} break;
		case PARAM_HUE_VARIATION: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->hue_variation_max, in_value);
		} break;
		case PARAM_ANIM_SPEED: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_speed_max, in_value);
		} break;
		case PARAM_ANIM_OFFSET: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_offset_max, in_value);
		} break;
		case PARAM_TURB_VEL_INFLUENCE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_influence_max, in_value);
		} break;
		case PARAM_TURB_INIT_DISPLACEMENT: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_initial_displacement_max, in_value);
		} break;
		case PARAM_TURB_INFLUENCE_OVER_LIFE: {
			// Can't happen, but silences warning
		} break;
		case PARAM_RADIAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_velocity_max, in_value);
		} break;
		case PARAM_SCALE_OVER_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_over_velocity_max, in_value);
		} break;
		case PARAM_DIRECTIONAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->directional_velocity_max, in_value);
		} break;
		case PARAM_MAX:
			break; // Can't happen, but silences warning
	}
}

float ParticleProcessMaterial::get_param_max(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, 0);

	return params_max[in_param];
}

static void _adjust_curve_range(const Ref<Texture2D> &in_texture, float in_min, float in_max) {
	Ref<CurveTexture> curve_tex = in_texture;
	if (curve_tex.is_valid()) {
		curve_tex->ensure_default_setup(in_min, in_max);
		return;
	}
	Ref<CurveXYZTexture> curve_xyz_tex = in_texture;
	if (curve_xyz_tex.is_valid()) {
		curve_xyz_tex->ensure_default_setup(in_min, in_max);
		return;
	}
}

void ParticleProcessMaterial::set_param_texture(Parameter in_param, const Ref<Texture2D> &in_texture) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_MAX);

	tex_parameters[in_param] = in_texture;

	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();

	switch (in_param) {
		case PARAM_INITIAL_LINEAR_VELOCITY: {
			//do none for this one
		} break;
		case PARAM_ANGULAR_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->angular_velocity_texture, tex_rid);
			_adjust_curve_range(in_texture, -360, 360);
		} break;
		case PARAM_ORBIT_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->orbit_velocity_texture, tex_rid);
			_adjust_curve_range(in_texture, -2, 2);
			notify_property_list_changed();
		} break;
		case PARAM_LINEAR_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->linear_accel_texture, tex_rid);
			_adjust_curve_range(in_texture, -200, 200);
		} break;
		case PARAM_RADIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_accel_texture, tex_rid);
			_adjust_curve_range(in_texture, -200, 200);
		} break;
		case PARAM_TANGENTIAL_ACCEL: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->tangent_accel_texture, tex_rid);
			_adjust_curve_range(in_texture, -200, 200);
		} break;
		case PARAM_DAMPING: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->damping_texture, tex_rid);
			_adjust_curve_range(in_texture, 0, 100);
		} break;
		case PARAM_ANGLE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->angle_texture, tex_rid);
			_adjust_curve_range(in_texture, -1, 1);
		} break;
		case PARAM_SCALE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_texture, tex_rid);
			_adjust_curve_range(in_texture, 0, 1);
		} break;
		case PARAM_HUE_VARIATION: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->hue_variation_texture, tex_rid);
			_adjust_curve_range(in_texture, -1, 1);
		} break;
		case PARAM_ANIM_SPEED: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_speed_texture, tex_rid);
			_adjust_curve_range(in_texture, 0, 200);
		} break;
		case PARAM_ANIM_OFFSET: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->anim_offset_texture, tex_rid);
		} break;
		case PARAM_TURB_INFLUENCE_OVER_LIFE: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_influence_over_life, tex_rid);
			_adjust_curve_range(in_texture, 0, 1);
		} break;
		case PARAM_TURB_VEL_INFLUENCE: {
			// Can't happen, but silences warning
		} break;
		case PARAM_TURB_INIT_DISPLACEMENT: {
			// Can't happen, but silences warning
		} break;
		case PARAM_RADIAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->radial_velocity_texture, tex_rid);
		} break;
		case PARAM_SCALE_OVER_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_over_velocity_texture, tex_rid);
			_adjust_curve_range(in_texture, 0, 3);
			notify_property_list_changed();
		} break;
		case PARAM_DIRECTIONAL_VELOCITY: {
			RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->directional_velocity_texture, tex_rid);
			notify_property_list_changed();
		} break;
		case PARAM_MAX:
			break; // Can't happen, but silences warning
	}

	_queue_shader_change();
}

Ref<Texture2D> ParticleProcessMaterial::get_param_texture(Parameter in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_MAX, Ref<Texture2D>());

	return tex_parameters[in_param];
}

void ParticleProcessMaterial::set_color(const Color &in_color) {
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->color, in_color);
	color = in_color;
}

Color ParticleProcessMaterial::get_color() const {
	return color;
}

void ParticleProcessMaterial::set_color_ramp(const Ref<Texture2D> &in_texture) {
	color_ramp = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->color_ramp, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_color_ramp() const {
	return color_ramp;
}

void ParticleProcessMaterial::set_color_initial_ramp(const Ref<Texture2D> &in_texture) {
	color_initial_ramp = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->color_initial_ramp, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_color_initial_ramp() const {
	return color_initial_ramp;
}

void ParticleProcessMaterial::set_particle_flag(ParticleFlags in_particle_flag, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX);
	particle_flags[in_particle_flag] = in_enable;
	_queue_shader_change();
	if (in_particle_flag == PARTICLE_FLAG_DISABLE_Z) {
		notify_property_list_changed();
	}
}

void ParticleProcessMaterial::set_alpha_curve(const Ref<Texture2D> &in_texture) {
	alpha_curve = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->alpha_ramp, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_alpha_curve() const {
	return alpha_curve;
}

void ParticleProcessMaterial::set_emission_curve(const Ref<Texture2D> &in_texture) {
	emission_curve = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ramp, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_emission_curve() const {
	return emission_curve;
}

void ParticleProcessMaterial::set_velocity_limit_curve(const Ref<Texture2D> &in_texture) {
	velocity_limit_curve = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->velocity_limit_curve, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_velocity_limit_curve() const {
	return velocity_limit_curve;
}

bool ParticleProcessMaterial::get_particle_flag(ParticleFlags in_particle_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(in_particle_flag, PARTICLE_FLAG_MAX, false);
	return particle_flags[in_particle_flag];
}

void ParticleProcessMaterial::set_emission_shape(EmissionShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, EMISSION_SHAPE_MAX);
	emission_shape = in_shape;
	notify_property_list_changed();
	_queue_shader_change();
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_sphere_radius(real_t in_radius) {
	emission_sphere_radius = in_radius;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_sphere_radius, in_radius);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_box_extents(Vector3 in_extents) {
	emission_box_extents = in_extents;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_box_extents, in_extents);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_point_texture(const Ref<Texture2D> &in_points_arg) {
	emission_point_texture = in_points_arg;
	Variant tex_rid = in_points_arg.is_valid() ? Variant(in_points_arg->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_texture_points, tex_rid);
}

void ParticleProcessMaterial::set_emission_normal_texture(const Ref<Texture2D> &in_normals) {
	emission_normal_texture = in_normals;
	Variant tex_rid = in_normals.is_valid() ? Variant(in_normals->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_texture_normal, tex_rid);
}

void ParticleProcessMaterial::set_emission_color_texture(const Ref<Texture2D> &in_colors) {
	emission_color_texture = in_colors;
	Variant tex_rid = in_colors.is_valid() ? Variant(in_colors->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_texture_color, tex_rid);
	_queue_shader_change();
}

void ParticleProcessMaterial::set_emission_point_count(int in_count) {
	emission_point_count = in_count;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_texture_point_count, in_count);
}

void ParticleProcessMaterial::set_emission_ring_axis(Vector3 in_axis) {
	emission_ring_axis = in_axis;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ring_axis, in_axis);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_ring_height(real_t in_height_arg) {
	emission_ring_height = in_height_arg;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ring_height, in_height_arg);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_ring_radius(real_t in_radius) {
	emission_ring_radius = in_radius;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ring_radius, in_radius);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_ring_inner_radius(real_t in_radius) {
	emission_ring_inner_radius = in_radius;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ring_inner_radius, in_radius);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_emission_ring_cone_angle(real_t in_angle) {
	emission_ring_cone_angle = in_angle;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_ring_cone_angle, in_angle);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

void ParticleProcessMaterial::set_inherit_velocity_ratio(double in_ratio) {
	inherit_emitter_velocity_ratio = in_ratio;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->inherit_emitter_velocity_ratio, in_ratio);
}

ParticleProcessMaterial::EmissionShape ParticleProcessMaterial::get_emission_shape() const {
	return emission_shape;
}

real_t ParticleProcessMaterial::get_emission_sphere_radius() const {
	return emission_sphere_radius;
}

Vector3 ParticleProcessMaterial::get_emission_box_extents() const {
	return emission_box_extents;
}

Ref<Texture2D> ParticleProcessMaterial::get_emission_point_texture() const {
	return emission_point_texture;
}

Ref<Texture2D> ParticleProcessMaterial::get_emission_normal_texture() const {
	return emission_normal_texture;
}

Ref<Texture2D> ParticleProcessMaterial::get_emission_color_texture() const {
	return emission_color_texture;
}

int ParticleProcessMaterial::get_emission_point_count() const {
	return emission_point_count;
}

Vector3 ParticleProcessMaterial::get_emission_ring_axis() const {
	return emission_ring_axis;
}

real_t ParticleProcessMaterial::get_emission_ring_height() const {
	return emission_ring_height;
}

real_t ParticleProcessMaterial::get_emission_ring_radius() const {
	return emission_ring_radius;
}

real_t ParticleProcessMaterial::get_emission_ring_inner_radius() const {
	return emission_ring_inner_radius;
}

real_t ParticleProcessMaterial::get_emission_ring_cone_angle() const {
	return emission_ring_cone_angle;
}

void ParticleProcessMaterial::set_emission_shape_offset(const Vector3 &in_emission_shape_offset) {
	emission_shape_offset = in_emission_shape_offset;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_shape_offset, in_emission_shape_offset);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

Vector3 ParticleProcessMaterial::get_emission_shape_offset() const {
	return emission_shape_offset;
}

void ParticleProcessMaterial::set_emission_shape_scale(const Vector3 &in_emission_shape_scale) {
	emission_shape_scale = in_emission_shape_scale;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->emission_shape_scale, in_emission_shape_scale);
#ifdef TOOLS_ENABLED
	emit_signal("emission_shape_changed");
#endif
}

Vector3 ParticleProcessMaterial::get_emission_shape_scale() const {
	return emission_shape_scale;
}

double ParticleProcessMaterial::get_inherit_velocity_ratio() {
	return inherit_emitter_velocity_ratio;
}

void ParticleProcessMaterial::set_use_scale_3d(const bool in_use_scale_3d) {
	if (in_use_scale_3d != use_scale_3d) {
		_queue_shader_change();
	}
	use_scale_3d = in_use_scale_3d;
	notify_property_list_changed();
}

bool ParticleProcessMaterial::is_using_scale_3d() const {
	return use_scale_3d;
}

Vector3 ParticleProcessMaterial::get_scale_3d_min() const {
	return scale_3d_min;
}

void ParticleProcessMaterial::set_scale_3d_min(const Vector3 &in_scale_3d_min) {
	scale_3d_min = in_scale_3d_min;
	if (scale_3d_min > scale_3d_max) {
		set_scale_3d_max(scale_3d_min);
	}
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_3d_min, in_scale_3d_min);
}

Vector3 ParticleProcessMaterial::get_scale_3d_max() const {
	return scale_3d_max;
}

void ParticleProcessMaterial::set_scale_3d_max(const Vector3 &in_scale_3d_max) {
	scale_3d_max = in_scale_3d_max;
	if (scale_3d_max < scale_3d_min) {
		set_scale_3d_min(scale_3d_max);
	}
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->scale_3d_max, in_scale_3d_max);
}

void ParticleProcessMaterial::set_use_rotation_3d(const bool in_use_rotation_3d) {
	if (in_use_rotation_3d != use_rotation_3d) {
		_queue_shader_change();
	}
	use_rotation_3d = in_use_rotation_3d;
	notify_property_list_changed();
}
bool ParticleProcessMaterial::is_using_rotation_3d() const {
	return use_rotation_3d;
}

Vector3 ParticleProcessMaterial::get_rotation_3d_min() const {
	return rotation_3d_min;
}

void ParticleProcessMaterial::set_rotation_3d_min(const Vector3 &in_rotation_3d_min) {
	rotation_3d_min = in_rotation_3d_min;
	if (rotation_3d_min > rotation_3d_max) {
		set_rotation_3d_max(rotation_3d_min);
	}
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->rotation_3d_min, in_rotation_3d_min);
}

Vector3 ParticleProcessMaterial::get_rotation_3d_max() const {
	return rotation_3d_max;
}

void ParticleProcessMaterial::set_rotation_3d_max(const Vector3 &in_rotation_3d_max) {
	rotation_3d_max = in_rotation_3d_max;
	if (rotation_3d_max < rotation_3d_min) {
		set_rotation_3d_min(rotation_3d_max);
	}
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->rotation_3d_max, in_rotation_3d_max);
}

void ParticleProcessMaterial::set_use_rotation_velocity_3d(bool in_use_rotation_velocity_3d) {
	using_rotation_velocity_3d = in_use_rotation_velocity_3d;
	_queue_shader_change();
	notify_property_list_changed();
}

bool ParticleProcessMaterial::is_using_rotation_velocity_3d() const {
	return using_rotation_velocity_3d;
}

void ParticleProcessMaterial::set_rotation_velocity_3d_min(const Vector3 &in_rotation_velocity_3d_min) {
	rotation_velocity_3d_min = in_rotation_velocity_3d_min;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->rotation_velocity_3d_min, in_rotation_velocity_3d_min);
}

Vector3 ParticleProcessMaterial::get_rotation_velocity_3d_min() const {
	return rotation_velocity_3d_min;
}

void ParticleProcessMaterial::set_rotation_velocity_3d_max(const Vector3 &in_rotation_velocity_3d_max) {
	rotation_velocity_3d_max = in_rotation_velocity_3d_max;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->rotation_velocity_3d_max, in_rotation_velocity_3d_max);
}

Vector3 ParticleProcessMaterial::get_rotation_velocity_3d_max() const {
	return rotation_velocity_3d_max;
}

void ParticleProcessMaterial::set_rotation_velocity_3d_curve(const Ref<Texture2D> &in_texture) {
	rotation_velocity_3d_curve = in_texture;
	Variant tex_rid = in_texture.is_valid() ? Variant(in_texture->get_rid()) : Variant();
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->rotation_velocity_3d_curve, tex_rid);
	_queue_shader_change();
	notify_property_list_changed();
}

Ref<Texture2D> ParticleProcessMaterial::get_rotation_velocity_3d_curve() const {
	return rotation_velocity_3d_curve;
}

void ParticleProcessMaterial::set_turbulence_enabled(const bool in_turbulence_enabled) {
	turbulence_enabled = in_turbulence_enabled;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_enabled, turbulence_enabled);
	_queue_shader_change();
	notify_property_list_changed();
}

bool ParticleProcessMaterial::get_turbulence_enabled() const {
	return turbulence_enabled;
}

void ParticleProcessMaterial::set_turbulence_noise_strength(float in_turbulence_noise_strength) {
	turbulence_noise_strength = in_turbulence_noise_strength;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_noise_strength, in_turbulence_noise_strength);
}

float ParticleProcessMaterial::get_turbulence_noise_strength() const {
	return turbulence_noise_strength;
}

void ParticleProcessMaterial::set_turbulence_noise_scale(float in_turbulence_noise_scale) {
	turbulence_noise_scale = in_turbulence_noise_scale;
	const float noise_frequency_when_slider_is_zero = 4.0;
	const float max_slider_value = 10.0;
	const float curve_exponent = 0.25;
	const float curve_rescale = noise_frequency_when_slider_is_zero / std::pow(max_slider_value, curve_exponent);
	float shader_turbulence_noise_scale = std::pow(in_turbulence_noise_scale, curve_exponent) * curve_rescale - noise_frequency_when_slider_is_zero;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_noise_scale, shader_turbulence_noise_scale);
}

float ParticleProcessMaterial::get_turbulence_noise_scale() const {
	return turbulence_noise_scale;
}

void ParticleProcessMaterial::set_turbulence_noise_speed_random(float in_turbulence_noise_speed_random) {
	turbulence_noise_speed_random = in_turbulence_noise_speed_random;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_noise_speed_random, in_turbulence_noise_speed_random);
}

float ParticleProcessMaterial::get_turbulence_noise_speed_random() const {
	return turbulence_noise_speed_random;
}

void ParticleProcessMaterial::set_turbulence_noise_speed(const Vector3 &in_turbulence_noise_speed) {
	turbulence_noise_speed = in_turbulence_noise_speed;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->turbulence_noise_speed, turbulence_noise_speed);
}

Vector3 ParticleProcessMaterial::get_turbulence_noise_speed() const {
	return turbulence_noise_speed;
}

void ParticleProcessMaterial::set_gravity(const Vector3 &in_gravity) {
	gravity = in_gravity;
	Vector3 gset = gravity;
	if (gset == Vector3()) {
		gset = Vector3(0, -0.000001, 0); //as gravity is used as upvector in some calculations
	}
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->gravity, gset);
}

Vector3 ParticleProcessMaterial::get_gravity() const {
	return gravity;
}

void ParticleProcessMaterial::set_lifetime_randomness(double in_lifetime) {
	lifetime_randomness = in_lifetime;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->lifetime_randomness, lifetime_randomness);
}

double ParticleProcessMaterial::get_lifetime_randomness() const {
	return lifetime_randomness;
}

RID ParticleProcessMaterial::get_rid() const {
	const_cast<ParticleProcessMaterial *>(this)->_update_shader();
	return Material::get_rid();
}

RID ParticleProcessMaterial::get_shader_rid() const {
	const_cast<ParticleProcessMaterial *>(this)->_update_shader();
	return shader_rid;
}

void ParticleProcessMaterial::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "emission_sphere_radius") {
		if (emission_shape != EMISSION_SHAPE_SPHERE && emission_shape != EMISSION_SHAPE_SPHERE_SURFACE) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "emission_box_extents") {
		if (emission_shape != EMISSION_SHAPE_BOX) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if ((in_property.name == "emission_point_texture" || in_property.name == "emission_color_texture")) {
		if ((emission_shape != EMISSION_SHAPE_POINTS && emission_shape != EMISSION_SHAPE_DIRECTED_POINTS)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "emission_normal_texture") {
		if (emission_shape != EMISSION_SHAPE_DIRECTED_POINTS) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "emission_point_count") {
		if ((emission_shape != EMISSION_SHAPE_POINTS && emission_shape != EMISSION_SHAPE_DIRECTED_POINTS)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name.begins_with("emission_ring_")) {
		if (emission_shape != EMISSION_SHAPE_RING) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "sub_emitter_frequency") {
		if (sub_emitter_mode != SUB_EMITTER_CONSTANT) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "sub_emitter_amount_at_end") {
		if (sub_emitter_mode != SUB_EMITTER_AT_END) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "sub_emitter_amount_at_collision") {
		if (sub_emitter_mode != SUB_EMITTER_AT_COLLISION) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "sub_emitter_amount_at_start") {
		if (sub_emitter_mode != SUB_EMITTER_AT_START) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "collision_friction") {
		if (collision_mode != COLLISION_RIGID) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if (in_property.name == "collision_bounce") {
		if (collision_mode != COLLISION_RIGID) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if ((in_property.name == "directional_velocity_min" || in_property.name == "directional_velocity_max")) {
		if (!tex_parameters[PARAM_DIRECTIONAL_VELOCITY].is_valid()) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	} else if ((in_property.name == "rotation_velocity_3d_min" || in_property.name == "rotation_velocity_3d_max" || in_property.name == "rotation_velocity_3d_curve")) {
		if (!using_rotation_velocity_3d) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}

	if (Engine::get_singleton()->is_editor_hint()) {
		if ((in_property.name == "scale_over_velocity_min" || in_property.name == "scale_over_velocity_max") && !tex_parameters[PARAM_SCALE_OVER_VELOCITY].is_valid()) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;

		} else if (in_property.name == "emission_box_extents") {
			if (emission_shape != EMISSION_SHAPE_BOX) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "emission_point_texture" || in_property.name == "emission_color_texture") {
			if (emission_shape != EMISSION_SHAPE_POINTS && emission_shape != EMISSION_SHAPE_DIRECTED_POINTS) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "emission_normal_texture") {
			if (emission_shape != EMISSION_SHAPE_DIRECTED_POINTS) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "emission_point_count") {
			if (emission_shape != EMISSION_SHAPE_POINTS && emission_shape != EMISSION_SHAPE_DIRECTED_POINTS) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name.begins_with("emission_ring_")) {
			if (emission_shape != EMISSION_SHAPE_RING) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "sub_emitter_frequency") {
			if (sub_emitter_mode != SUB_EMITTER_CONSTANT) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "sub_emitter_amount_at_end") {
			if (sub_emitter_mode != SUB_EMITTER_AT_END) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "sub_emitter_amount_at_collision") {
			if (sub_emitter_mode != SUB_EMITTER_AT_COLLISION) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "sub_emitter_amount_at_start") {
			if (sub_emitter_mode != SUB_EMITTER_AT_START) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "collision_friction") {
			if (collision_mode != COLLISION_RIGID) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "collision_bounce") {
			if (collision_mode != COLLISION_RIGID) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "directional_velocity_min" || in_property.name == "directional_velocity_max") {
			if (!tex_parameters[PARAM_DIRECTIONAL_VELOCITY].is_valid()) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else if (in_property.name == "scale_over_velocity_min" || in_property.name == "scale_over_velocity_max") {
			if (!tex_parameters[PARAM_SCALE_OVER_VELOCITY].is_valid()) {
				in_property.usage = PROPERTY_USAGE_NO_EDITOR;
			}
		} else if (in_property.name == "orbit_velocity_min" || in_property.name == "orbit_velocity_max") {
			if (!tex_parameters[PARAM_ORBIT_VELOCITY].is_valid() && !particle_flags[PARTICLE_FLAG_DISABLE_Z]) {
				in_property.usage = PROPERTY_USAGE_NO_EDITOR;
			}
		} else if (in_property.usage & PROPERTY_USAGE_EDITOR && (in_property.name.ends_with("_min") || in_property.name.ends_with("_max")) &&
				!in_property.name.begins_with("rotation_velocity") &&
				!in_property.name.begins_with("scale_3d") &&
				!in_property.name.begins_with("rotation_3d")) {
			in_property.usage &= ~PROPERTY_USAGE_EDITOR;

		} else if ((in_property.name == "scale_3d_min" || in_property.name == "scale_3d_max") && !use_scale_3d) {
			in_property.usage = PROPERTY_USAGE_NONE;
		} else if (in_property.name == "scale" && use_scale_3d) {
			in_property.usage = PROPERTY_USAGE_NONE;
		} else if ((in_property.name == "rotation_3d_max" || in_property.name == "rotation_3d_min") && (particle_flags[PARTICLE_FLAG_DISABLE_Z] || !use_rotation_3d)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
	}
}

void ParticleProcessMaterial::set_sub_emitter_mode(SubEmitterMode in_sub_emitter_mode) {
	sub_emitter_mode = in_sub_emitter_mode;
	_queue_shader_change();
	notify_property_list_changed();
	if (sub_emitter_mode != SUB_EMITTER_DISABLED && RenderingSystem::get_singleton()->is_low_end()) {
		PRINT_EDITOR_WARNING_ONCE("Sub-emitter modes other than SUB_EMITTER_DISABLED are not supported in the Compatibility renderer.");
	}
}

ParticleProcessMaterial::SubEmitterMode ParticleProcessMaterial::get_sub_emitter_mode() const {
	return sub_emitter_mode;
}

void ParticleProcessMaterial::set_sub_emitter_frequency(double in_frequency) {
	sub_emitter_frequency = in_frequency;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->sub_emitter_frequency, 1.0 / in_frequency); //pass delta instead of frequency, since its easier to compute
}

double ParticleProcessMaterial::get_sub_emitter_frequency() const {
	return sub_emitter_frequency;
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_end(int in_amount) {
	sub_emitter_amount_at_end = in_amount;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->sub_emitter_amount_at_end, in_amount);
}

int ParticleProcessMaterial::get_sub_emitter_amount_at_end() const {
	return sub_emitter_amount_at_end;
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_collision(int in_amount) {
	sub_emitter_amount_at_collision = in_amount;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->sub_emitter_amount_at_collision, in_amount);
}

int ParticleProcessMaterial::get_sub_emitter_amount_at_collision() const {
	return sub_emitter_amount_at_collision;
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_start(int in_amount) {
	sub_emitter_amount_at_start = in_amount;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->sub_emitter_amount_at_start, in_amount);
}

int ParticleProcessMaterial::get_sub_emitter_amount_at_start() const {
	return sub_emitter_amount_at_start;
}

void ParticleProcessMaterial::set_sub_emitter_keep_velocity(bool in_enable) {
	sub_emitter_keep_velocity = in_enable;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->sub_emitter_keep_velocity, in_enable);
}
bool ParticleProcessMaterial::get_sub_emitter_keep_velocity() const {
	return sub_emitter_keep_velocity;
}

void ParticleProcessMaterial::set_attractor_interaction_enabled(bool in_enable) {
	attractor_interaction_enabled = in_enable;
	_queue_shader_change();
}

bool ParticleProcessMaterial::is_attractor_interaction_enabled() const {
	return attractor_interaction_enabled;
}

void ParticleProcessMaterial::set_collision_mode(CollisionMode in_collision_mode) {
	collision_mode = in_collision_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

ParticleProcessMaterial::CollisionMode ParticleProcessMaterial::get_collision_mode() const {
	return collision_mode;
}

void ParticleProcessMaterial::set_collision_use_scale(bool in_scale) {
	collision_scale = in_scale;
	_queue_shader_change();
}

bool ParticleProcessMaterial::is_collision_using_scale() const {
	return collision_scale;
}

void ParticleProcessMaterial::set_collision_friction(float in_friction) {
	collision_friction = in_friction;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->collision_friction, in_friction);
}

float ParticleProcessMaterial::get_collision_friction() const {
	return collision_friction;
}

void ParticleProcessMaterial::set_collision_bounce(float in_bounce) {
	collision_bounce = in_bounce;
	RenderingSystem::get_singleton()->material_set_param(_get_material(), shader_names->collision_bounce, in_bounce);
}

float ParticleProcessMaterial::get_collision_bounce() const {
	return collision_bounce;
}

Shader::Mode ParticleProcessMaterial::get_shader_mode() const {
	return Shader::MODE_PARTICLES;
}

void ParticleProcessMaterial::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_direction", "degrees"), &ParticleProcessMaterial::set_direction);
	ClassRegistry::bind_method(D_METHOD("get_direction"), &ParticleProcessMaterial::get_direction);

	ClassRegistry::bind_method(D_METHOD("set_inherit_velocity_ratio", "ratio"), &ParticleProcessMaterial::set_inherit_velocity_ratio);
	ClassRegistry::bind_method(D_METHOD("get_inherit_velocity_ratio"), &ParticleProcessMaterial::get_inherit_velocity_ratio);

	ClassRegistry::bind_method(D_METHOD("set_spread", "degrees"), &ParticleProcessMaterial::set_spread);
	ClassRegistry::bind_method(D_METHOD("get_spread"), &ParticleProcessMaterial::get_spread);

	ClassRegistry::bind_method(D_METHOD("set_flatness", "amount"), &ParticleProcessMaterial::set_flatness);
	ClassRegistry::bind_method(D_METHOD("get_flatness"), &ParticleProcessMaterial::get_flatness);

	ClassRegistry::bind_method(D_METHOD("set_param", "param", "value"), &ParticleProcessMaterial::set_param);
	ClassRegistry::bind_method(D_METHOD("get_param", "param"), &ParticleProcessMaterial::get_param);

	ClassRegistry::bind_method(D_METHOD("set_param_min", "param", "value"), &ParticleProcessMaterial::set_param_min);
	ClassRegistry::bind_method(D_METHOD("get_param_min", "param"), &ParticleProcessMaterial::get_param_min);

	ClassRegistry::bind_method(D_METHOD("set_param_max", "param", "value"), &ParticleProcessMaterial::set_param_max);
	ClassRegistry::bind_method(D_METHOD("get_param_max", "param"), &ParticleProcessMaterial::get_param_max);

	ClassRegistry::bind_method(D_METHOD("set_param_texture", "param", "texture"), &ParticleProcessMaterial::set_param_texture);
	ClassRegistry::bind_method(D_METHOD("get_param_texture", "param"), &ParticleProcessMaterial::get_param_texture);

	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &ParticleProcessMaterial::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &ParticleProcessMaterial::get_color);

	ClassRegistry::bind_method(D_METHOD("set_use_scale_3d", "using_scale_3d"), &ParticleProcessMaterial::set_use_scale_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_scale_3d"), &ParticleProcessMaterial::is_using_scale_3d);

	ClassRegistry::bind_method(D_METHOD("set_scale_3d_min", "scale_3d_min"), &ParticleProcessMaterial::set_scale_3d_min);
	ClassRegistry::bind_method(D_METHOD("get_scale_3d_min"), &ParticleProcessMaterial::get_scale_3d_min);

	ClassRegistry::bind_method(D_METHOD("set_scale_3d_max", "scale_3d_max"), &ParticleProcessMaterial::set_scale_3d_max);
	ClassRegistry::bind_method(D_METHOD("get_scale_3d_max"), &ParticleProcessMaterial::get_scale_3d_max);

	ClassRegistry::bind_method(D_METHOD("set_use_rotation_3d", "using_rotation_3d"), &ParticleProcessMaterial::set_use_rotation_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_rotation_3d"), &ParticleProcessMaterial::is_using_rotation_3d);

	ClassRegistry::bind_method(D_METHOD("set_rotation_3d_min", "rotation_3d_min"), &ParticleProcessMaterial::set_rotation_3d_min);
	ClassRegistry::bind_method(D_METHOD("get_rotation_3d_min"), &ParticleProcessMaterial::get_rotation_3d_min);

	ClassRegistry::bind_method(D_METHOD("set_rotation_3d_max", "rotation_3d_max"), &ParticleProcessMaterial::set_rotation_3d_max);
	ClassRegistry::bind_method(D_METHOD("get_rotation_3d_max"), &ParticleProcessMaterial::get_rotation_3d_max);

	ClassRegistry::bind_method(D_METHOD("set_color_ramp", "ramp"), &ParticleProcessMaterial::set_color_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_ramp"), &ParticleProcessMaterial::get_color_ramp);
	ClassRegistry::bind_method(D_METHOD("set_alpha_curve", "curve"), &ParticleProcessMaterial::set_alpha_curve);
	ClassRegistry::bind_method(D_METHOD("get_alpha_curve"), &ParticleProcessMaterial::get_alpha_curve);

	ClassRegistry::bind_method(D_METHOD("set_emission_curve", "curve"), &ParticleProcessMaterial::set_emission_curve);
	ClassRegistry::bind_method(D_METHOD("get_emission_curve"), &ParticleProcessMaterial::get_emission_curve);

	ClassRegistry::bind_method(D_METHOD("set_color_initial_ramp", "ramp"), &ParticleProcessMaterial::set_color_initial_ramp);
	ClassRegistry::bind_method(D_METHOD("get_color_initial_ramp"), &ParticleProcessMaterial::get_color_initial_ramp);

	ClassRegistry::bind_method(D_METHOD("set_velocity_limit_curve", "curve"), &ParticleProcessMaterial::set_velocity_limit_curve);
	ClassRegistry::bind_method(D_METHOD("get_velocity_limit_curve"), &ParticleProcessMaterial::get_velocity_limit_curve);

	ClassRegistry::bind_method(D_METHOD("set_particle_flag", "particle_flag", "enable"), &ParticleProcessMaterial::set_particle_flag);
	ClassRegistry::bind_method(D_METHOD("get_particle_flag", "particle_flag"), &ParticleProcessMaterial::get_particle_flag);

	ClassRegistry::bind_method(D_METHOD("set_velocity_pivot", "pivot"), &ParticleProcessMaterial::set_velocity_pivot);
	ClassRegistry::bind_method(D_METHOD("get_velocity_pivot"), &ParticleProcessMaterial::get_velocity_pivot);

	ClassRegistry::bind_method(D_METHOD("set_emission_shape", "shape"), &ParticleProcessMaterial::set_emission_shape);
	ClassRegistry::bind_method(D_METHOD("get_emission_shape"), &ParticleProcessMaterial::get_emission_shape);

	ClassRegistry::bind_method(D_METHOD("set_emission_sphere_radius", "radius"), &ParticleProcessMaterial::set_emission_sphere_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_sphere_radius"), &ParticleProcessMaterial::get_emission_sphere_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_box_extents", "extents"), &ParticleProcessMaterial::set_emission_box_extents);
	ClassRegistry::bind_method(D_METHOD("get_emission_box_extents"), &ParticleProcessMaterial::get_emission_box_extents);

	ClassRegistry::bind_method(D_METHOD("set_emission_point_texture", "texture"), &ParticleProcessMaterial::set_emission_point_texture);
	ClassRegistry::bind_method(D_METHOD("get_emission_point_texture"), &ParticleProcessMaterial::get_emission_point_texture);

	ClassRegistry::bind_method(D_METHOD("set_emission_normal_texture", "texture"), &ParticleProcessMaterial::set_emission_normal_texture);
	ClassRegistry::bind_method(D_METHOD("get_emission_normal_texture"), &ParticleProcessMaterial::get_emission_normal_texture);

	ClassRegistry::bind_method(D_METHOD("set_emission_color_texture", "texture"), &ParticleProcessMaterial::set_emission_color_texture);
	ClassRegistry::bind_method(D_METHOD("get_emission_color_texture"), &ParticleProcessMaterial::get_emission_color_texture);

	ClassRegistry::bind_method(D_METHOD("set_emission_point_count", "point_count"), &ParticleProcessMaterial::set_emission_point_count);
	ClassRegistry::bind_method(D_METHOD("get_emission_point_count"), &ParticleProcessMaterial::get_emission_point_count);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_axis", "axis"), &ParticleProcessMaterial::set_emission_ring_axis);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_axis"), &ParticleProcessMaterial::get_emission_ring_axis);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_height", "height"), &ParticleProcessMaterial::set_emission_ring_height);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_height"), &ParticleProcessMaterial::get_emission_ring_height);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_radius", "radius"), &ParticleProcessMaterial::set_emission_ring_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_radius"), &ParticleProcessMaterial::get_emission_ring_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_inner_radius", "inner_radius"), &ParticleProcessMaterial::set_emission_ring_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_inner_radius"), &ParticleProcessMaterial::get_emission_ring_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_emission_ring_cone_angle", "cone_angle"), &ParticleProcessMaterial::set_emission_ring_cone_angle);
	ClassRegistry::bind_method(D_METHOD("get_emission_ring_cone_angle"), &ParticleProcessMaterial::get_emission_ring_cone_angle);

	ClassRegistry::bind_method(D_METHOD("set_emission_shape_offset", "emission_shape_offset"), &ParticleProcessMaterial::set_emission_shape_offset);
	ClassRegistry::bind_method(D_METHOD("get_emission_shape_offset"), &ParticleProcessMaterial::get_emission_shape_offset);

	ClassRegistry::bind_method(D_METHOD("set_emission_shape_scale", "emission_shape_scale"), &ParticleProcessMaterial::set_emission_shape_scale);
	ClassRegistry::bind_method(D_METHOD("get_emission_shape_scale"), &ParticleProcessMaterial::get_emission_shape_scale);

	ClassRegistry::bind_method(D_METHOD("get_turbulence_enabled"), &ParticleProcessMaterial::get_turbulence_enabled);
	ClassRegistry::bind_method(D_METHOD("set_turbulence_enabled", "turbulence_enabled"), &ParticleProcessMaterial::set_turbulence_enabled);

	ClassRegistry::bind_method(D_METHOD("get_turbulence_noise_strength"), &ParticleProcessMaterial::get_turbulence_noise_strength);
	ClassRegistry::bind_method(D_METHOD("set_turbulence_noise_strength", "turbulence_noise_strength"), &ParticleProcessMaterial::set_turbulence_noise_strength);

	ClassRegistry::bind_method(D_METHOD("get_turbulence_noise_scale"), &ParticleProcessMaterial::get_turbulence_noise_scale);
	ClassRegistry::bind_method(D_METHOD("set_turbulence_noise_scale", "turbulence_noise_scale"), &ParticleProcessMaterial::set_turbulence_noise_scale);

	ClassRegistry::bind_method(D_METHOD("get_turbulence_noise_speed_random"), &ParticleProcessMaterial::get_turbulence_noise_speed_random);
	ClassRegistry::bind_method(D_METHOD("set_turbulence_noise_speed_random", "turbulence_noise_speed_random"), &ParticleProcessMaterial::set_turbulence_noise_speed_random);

	ClassRegistry::bind_method(D_METHOD("get_turbulence_noise_speed"), &ParticleProcessMaterial::get_turbulence_noise_speed);
	ClassRegistry::bind_method(D_METHOD("set_turbulence_noise_speed", "turbulence_noise_speed"), &ParticleProcessMaterial::set_turbulence_noise_speed);

	ClassRegistry::bind_method(D_METHOD("get_gravity"), &ParticleProcessMaterial::get_gravity);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "accel_vec"), &ParticleProcessMaterial::set_gravity);

	ClassRegistry::bind_method(D_METHOD("set_lifetime_randomness", "randomness"), &ParticleProcessMaterial::set_lifetime_randomness);
	ClassRegistry::bind_method(D_METHOD("get_lifetime_randomness"), &ParticleProcessMaterial::get_lifetime_randomness);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_mode"), &ParticleProcessMaterial::get_sub_emitter_mode);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_mode", "mode"), &ParticleProcessMaterial::set_sub_emitter_mode);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_frequency"), &ParticleProcessMaterial::get_sub_emitter_frequency);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_frequency", "hz"), &ParticleProcessMaterial::set_sub_emitter_frequency);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_amount_at_end"), &ParticleProcessMaterial::get_sub_emitter_amount_at_end);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_amount_at_end", "amount"), &ParticleProcessMaterial::set_sub_emitter_amount_at_end);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_amount_at_collision"), &ParticleProcessMaterial::get_sub_emitter_amount_at_collision);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_amount_at_collision", "amount"), &ParticleProcessMaterial::set_sub_emitter_amount_at_collision);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_amount_at_start"), &ParticleProcessMaterial::get_sub_emitter_amount_at_start);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_amount_at_start", "amount"), &ParticleProcessMaterial::set_sub_emitter_amount_at_start);

	ClassRegistry::bind_method(D_METHOD("get_sub_emitter_keep_velocity"), &ParticleProcessMaterial::get_sub_emitter_keep_velocity);
	ClassRegistry::bind_method(D_METHOD("set_sub_emitter_keep_velocity", "enable"), &ParticleProcessMaterial::set_sub_emitter_keep_velocity);

	ClassRegistry::bind_method(D_METHOD("set_attractor_interaction_enabled", "enabled"), &ParticleProcessMaterial::set_attractor_interaction_enabled);
	ClassRegistry::bind_method(D_METHOD("is_attractor_interaction_enabled"), &ParticleProcessMaterial::is_attractor_interaction_enabled);

	ClassRegistry::bind_method(D_METHOD("set_collision_mode", "mode"), &ParticleProcessMaterial::set_collision_mode);
	ClassRegistry::bind_method(D_METHOD("get_collision_mode"), &ParticleProcessMaterial::get_collision_mode);

	ClassRegistry::bind_method(D_METHOD("set_collision_use_scale", "radius"), &ParticleProcessMaterial::set_collision_use_scale);
	ClassRegistry::bind_method(D_METHOD("is_collision_using_scale"), &ParticleProcessMaterial::is_collision_using_scale);

	ClassRegistry::bind_method(D_METHOD("set_collision_friction", "friction"), &ParticleProcessMaterial::set_collision_friction);
	ClassRegistry::bind_method(D_METHOD("get_collision_friction"), &ParticleProcessMaterial::get_collision_friction);

	ClassRegistry::bind_method(D_METHOD("set_collision_bounce", "bounce"), &ParticleProcessMaterial::set_collision_bounce);
	ClassRegistry::bind_method(D_METHOD("get_collision_bounce"), &ParticleProcessMaterial::get_collision_bounce);

	ClassRegistry::bind_method(D_METHOD("set_using_rotation_velocity_3d", "use_rotation_velocity_3d"), &ParticleProcessMaterial::set_use_rotation_velocity_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_rotation_velocity_3d"), &ParticleProcessMaterial::is_using_rotation_velocity_3d);
	ClassRegistry::bind_method(D_METHOD("set_rotation_velocity_3d_max", "rotation_velocity_3d_max"), &ParticleProcessMaterial::set_rotation_velocity_3d_max);
	ClassRegistry::bind_method(D_METHOD("get_rotation_velocity_3d_max"), &ParticleProcessMaterial::get_rotation_velocity_3d_max);
	ClassRegistry::bind_method(D_METHOD("set_rotation_velocity_3d_min", "rotation_velocity_3d_min"), &ParticleProcessMaterial::set_rotation_velocity_3d_min);
	ClassRegistry::bind_method(D_METHOD("get_rotation_velocity_3d_min"), &ParticleProcessMaterial::get_rotation_velocity_3d_min);
	ClassRegistry::bind_method(D_METHOD("set_rotation_velocity_3d_curve", "rotation_velocity_3d_curve"), &ParticleProcessMaterial::set_rotation_velocity_3d_curve);
	ClassRegistry::bind_method(D_METHOD("get_rotation_velocity_3d_curve"), &ParticleProcessMaterial::get_rotation_velocity_3d_curve);

#define ADD_MIN_MAX_PROPERTY(m_property, m_range, m_parameter_name) \
	ADD_PROPERTYI(PropertyInfo(Variant::VECTOR2, m_property, PROPERTY_HINT_RANGE, m_range, PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_INTERNAL), "set_param", "get_param", m_parameter_name); \
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, m_property "_min", PROPERTY_HINT_RANGE, m_range), "set_param_min", "get_param_min", m_parameter_name); \
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, m_property "_max", PROPERTY_HINT_RANGE, m_range), "set_param_max", "get_param_max", m_parameter_name); \
	min_max_properties.insert(m_property);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "lifetime_randomness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_lifetime_randomness", "get_lifetime_randomness");
	ADD_GROUP("Particle Flags", "particle_flag_");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_align_y"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_rotate_y"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_ROTATE_Y);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_disable_z"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_DISABLE_Z);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_damping_as_friction"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_DAMPING_AS_FRICTION);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_inherit_emitter_scale"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_INHERIT_EMITTER_SCALE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "particle_flag_preserve_color"), "set_particle_flag", "get_particle_flag", PARTICLE_FLAG_PRESERVE_COLOR);
	ADD_GROUP("Spawn", "");
	ADD_SUBGROUP("Position", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_shape_offset"), "set_emission_shape_offset", "get_emission_shape_offset");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_shape_scale"), "set_emission_shape_scale", "get_emission_shape_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "emission_shape", PROPERTY_HINT_ENUM, "Point,Sphere,Sphere Surface,Box,Points,Directed Points,Ring"), "set_emission_shape", "get_emission_shape");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_sphere_radius", PROPERTY_HINT_RANGE, "0.01,128,0.01,or_greater"), "set_emission_sphere_radius", "get_emission_sphere_radius");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_box_extents"), "set_emission_box_extents", "get_emission_box_extents");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "emission_point_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_emission_point_texture", "get_emission_point_texture");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "emission_normal_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_emission_normal_texture", "get_emission_normal_texture");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "emission_color_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_emission_color_texture", "get_emission_color_texture");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "emission_point_count", PROPERTY_HINT_RANGE, "0,1000000,1"), "set_emission_point_count", "get_emission_point_count");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emission_ring_axis"), "set_emission_ring_axis", "get_emission_ring_axis");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_height", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_height", "get_emission_ring_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_radius", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_radius", "get_emission_ring_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_inner_radius", PROPERTY_HINT_RANGE, "0,1000,0.01,or_greater"), "set_emission_ring_inner_radius", "get_emission_ring_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emission_ring_cone_angle", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"), "set_emission_ring_cone_angle", "get_emission_ring_cone_angle");
	ADD_SUBGROUP("Angle", "");
	ADD_MIN_MAX_PROPERTY("angle", "-720,720,0.1,or_less,or_greater,degrees", PARAM_ANGLE);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "angle_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_ANGLE);
	ADD_SUBGROUP("Rotation 3D", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_rotation_3d", PROPERTY_HINT_GROUP_ENABLE), "set_use_rotation_3d", "is_using_rotation_3d");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation_3d_min"), "set_rotation_3d_min", "get_rotation_3d_min");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation_3d_max"), "set_rotation_3d_max", "get_rotation_3d_max");
	ADD_SUBGROUP("Velocity", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inherit_velocity_ratio", PROPERTY_HINT_RANGE, "0.0,1.0,0.001,or_less,or_greater"), "set_inherit_velocity_ratio", "get_inherit_velocity_ratio");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "velocity_pivot"), "set_velocity_pivot", "get_velocity_pivot");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "direction"), "set_direction", "get_direction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread", PROPERTY_HINT_RANGE, "0,180,0.001"), "set_spread", "get_spread");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "flatness", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_flatness", "get_flatness");
	ADD_MIN_MAX_PROPERTY("initial_velocity", "0,1000,0.01,or_less,or_greater", PARAM_INITIAL_LINEAR_VELOCITY);
	ADD_GROUP("Animated Velocity", "");
	ADD_SUBGROUP("Velocity Limit", "");
	ADD_SUBGROUP("Angular Velocity", "angular_");
	ADD_MIN_MAX_PROPERTY("angular_velocity", "-720,720,0.01,or_less,or_greater", PARAM_ANGULAR_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "angular_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_ANGULAR_VELOCITY);
	ADD_SUBGROUP("Directional Velocity", "directional_");
	ADD_MIN_MAX_PROPERTY("directional_velocity", "-720,720,0.01,or_less,or_greater", PARAM_DIRECTIONAL_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "directional_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveXYZTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_DIRECTIONAL_VELOCITY);
	ADD_SUBGROUP("Orbit Velocity", "orbit_");
	ADD_MIN_MAX_PROPERTY("orbit_velocity", "-2,2,0.001,or_less,or_greater", PARAM_ORBIT_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "orbit_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, "CurveTexture,CurveXYZTexture"), "set_param_texture", "get_param_texture", PARAM_ORBIT_VELOCITY);
	ADD_SUBGROUP("Radial Velocity", "radial_");
	ADD_MIN_MAX_PROPERTY("radial_velocity", "-1000,1000,0.01,or_less,or_greater", PARAM_RADIAL_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "radial_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_RADIAL_VELOCITY);
	ADD_SUBGROUP("Velocity Limit", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "velocity_limit_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_velocity_limit_curve", "get_velocity_limit_curve");
	ADD_SUBGROUP("Rotation Velocity 3D", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_rotation_velocity_3d", PROPERTY_HINT_GROUP_ENABLE), "set_using_rotation_velocity_3d", "is_using_rotation_velocity_3d");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation_velocity_3d_min"), "set_rotation_velocity_3d_min", "get_rotation_velocity_3d_min");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation_velocity_3d_max"), "set_rotation_velocity_3d_max", "get_rotation_velocity_3d_max");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "rotation_velocity_3d_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveXYZTexture::get_static_class_name()), "set_rotation_velocity_3d_curve", "get_rotation_velocity_3d_curve");

	ADD_GROUP("Accelerations", "");
	ADD_SUBGROUP("Gravity", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "gravity"), "set_gravity", "get_gravity");
	ADD_SUBGROUP("Linear Accel", "linear_");
	ADD_MIN_MAX_PROPERTY("linear_accel", "-100,100,0.01,or_less,or_greater", PARAM_LINEAR_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "linear_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_LINEAR_ACCEL);
	ADD_SUBGROUP("Radial Accel", "radial_");
	ADD_MIN_MAX_PROPERTY("radial_accel", "-100,100,0.01,or_less,or_greater", PARAM_RADIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "radial_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_RADIAL_ACCEL);
	ADD_SUBGROUP("Tangential Accel", "tangential_");
	ADD_MIN_MAX_PROPERTY("tangential_accel", "-100,100,0.01,or_less,or_greater", PARAM_TANGENTIAL_ACCEL);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "tangential_accel_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_TANGENTIAL_ACCEL);
	ADD_SUBGROUP("Damping", "");
	ADD_MIN_MAX_PROPERTY("damping", "0,100,0.001,or_greater", PARAM_DAMPING);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "damping_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_DAMPING);
	ADD_SUBGROUP("Attractor Interaction", "attractor_interaction_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "attractor_interaction_enabled"), "set_attractor_interaction_enabled", "is_attractor_interaction_enabled");

	ADD_GROUP("Display", "");
	ADD_SUBGROUP("Scale", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_scale_3d"), "set_use_scale_3d", "is_using_scale_3d");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "scale_3d_min", PROPERTY_HINT_LINK, ""), "set_scale_3d_min", "get_scale_3d_min");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "scale_3d_max", PROPERTY_HINT_LINK, ""), "set_scale_3d_max", "get_scale_3d_max");
	ADD_MIN_MAX_PROPERTY("scale", "0,1000,0.01,or_greater", PARAM_SCALE);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "scale_curve", PROPERTY_HINT_RESOURCE_TYPE, "CurveTexture,CurveXYZTexture"), "set_param_texture", "get_param_texture", PARAM_SCALE);
	ADD_SUBGROUP("Scale Over Velocity", "");
	ADD_MIN_MAX_PROPERTY("scale_over_velocity", "0,1000,0.01,or_greater", PARAM_SCALE_OVER_VELOCITY);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "scale_over_velocity_curve", PROPERTY_HINT_RESOURCE_TYPE, "CurveTexture,CurveXYZTexture"), "set_param_texture", "get_param_texture", PARAM_SCALE_OVER_VELOCITY);

	ADD_SUBGROUP("Color Curves", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_ramp", PROPERTY_HINT_RESOURCE_TYPE, "GradientTexture1D"), "set_color_ramp", "get_color_ramp");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "color_initial_ramp", PROPERTY_HINT_RESOURCE_TYPE, "GradientTexture1D"), "set_color_initial_ramp", "get_color_initial_ramp");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "alpha_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_alpha_curve", "get_alpha_curve");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "emission_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_emission_curve", "get_emission_curve");
	ADD_SUBGROUP("Hue Variation", "hue_");
	ADD_MIN_MAX_PROPERTY("hue_variation", "-1,1,0.01", PARAM_HUE_VARIATION);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "hue_variation_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_HUE_VARIATION);
	ADD_SUBGROUP("Animation", "anim_");
	ADD_MIN_MAX_PROPERTY("anim_speed", "0,16,0.01,or_less,or_greater", PARAM_ANIM_SPEED);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "anim_speed_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_ANIM_SPEED);
	ADD_MIN_MAX_PROPERTY("anim_offset", "0,1,0.0001", PARAM_ANIM_OFFSET);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "anim_offset_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_ANIM_OFFSET);

	ADD_GROUP("Turbulence", "turbulence_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "turbulence_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_turbulence_enabled", "get_turbulence_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turbulence_noise_strength", PROPERTY_HINT_RANGE, "0,20,0.01"), "set_turbulence_noise_strength", "get_turbulence_noise_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turbulence_noise_scale", PROPERTY_HINT_RANGE, "0,10,0.001,or_greater"), "set_turbulence_noise_scale", "get_turbulence_noise_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "turbulence_noise_speed"), "set_turbulence_noise_speed", "get_turbulence_noise_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "turbulence_noise_speed_random", PROPERTY_HINT_RANGE, "0,4,0.01"), "set_turbulence_noise_speed_random", "get_turbulence_noise_speed_random");
	ADD_MIN_MAX_PROPERTY("turbulence_influence", "0,1,0.001", PARAM_TURB_VEL_INFLUENCE);
	ADD_MIN_MAX_PROPERTY("turbulence_initial_displacement", "-100,100,0.1", PARAM_TURB_INIT_DISPLACEMENT);
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, "turbulence_influence_over_life", PROPERTY_HINT_RESOURCE_TYPE, CurveTexture::get_static_class_name()), "set_param_texture", "get_param_texture", PARAM_TURB_INFLUENCE_OVER_LIFE);

	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mode", PROPERTY_HINT_ENUM, "Disabled,Rigid,Hide On Contact"), "set_collision_mode", "get_collision_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_friction", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_collision_friction", "get_collision_friction");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_bounce", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_collision_bounce", "get_collision_bounce");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collision_use_scale"), "set_collision_use_scale", "is_collision_using_scale");
	ADD_GROUP("Sub Emitter", "sub_emitter_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sub_emitter_mode", PROPERTY_HINT_ENUM, "Disabled:0,Constant:1,At Start:4,At End:2,At Collision:3"), "set_sub_emitter_mode", "get_sub_emitter_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sub_emitter_frequency", PROPERTY_HINT_RANGE, "0.01,100,0.01,suffix:Hz"), "set_sub_emitter_frequency", "get_sub_emitter_frequency");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sub_emitter_amount_at_end", PROPERTY_HINT_RANGE, "1,32,1"), "set_sub_emitter_amount_at_end", "get_sub_emitter_amount_at_end");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sub_emitter_amount_at_collision", PROPERTY_HINT_RANGE, "1,32,1"), "set_sub_emitter_amount_at_collision", "get_sub_emitter_amount_at_collision");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sub_emitter_amount_at_start", PROPERTY_HINT_RANGE, "1,32,1"), "set_sub_emitter_amount_at_start", "get_sub_emitter_amount_at_start");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sub_emitter_keep_velocity"), "set_sub_emitter_keep_velocity", "get_sub_emitter_keep_velocity");

	ADD_SIGNAL(MethodInfo("emission_shape_changed"));

	BIND_ENUM_VALUE(PARAM_INITIAL_LINEAR_VELOCITY);
	BIND_ENUM_VALUE(PARAM_ANGULAR_VELOCITY);
	BIND_ENUM_VALUE(PARAM_ORBIT_VELOCITY);
	BIND_ENUM_VALUE(PARAM_LINEAR_ACCEL);
	BIND_ENUM_VALUE(PARAM_RADIAL_ACCEL);
	BIND_ENUM_VALUE(PARAM_TANGENTIAL_ACCEL);
	BIND_ENUM_VALUE(PARAM_DAMPING);
	BIND_ENUM_VALUE(PARAM_ANGLE);
	BIND_ENUM_VALUE(PARAM_SCALE);
	BIND_ENUM_VALUE(PARAM_HUE_VARIATION);
	BIND_ENUM_VALUE(PARAM_ANIM_SPEED);
	BIND_ENUM_VALUE(PARAM_ANIM_OFFSET);
	BIND_ENUM_VALUE(PARAM_RADIAL_VELOCITY);
	BIND_ENUM_VALUE(PARAM_DIRECTIONAL_VELOCITY);
	BIND_ENUM_VALUE(PARAM_SCALE_OVER_VELOCITY);
	BIND_ENUM_VALUE(PARAM_MAX);

	BIND_ENUM_VALUE(PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY);
	BIND_ENUM_VALUE(PARTICLE_FLAG_ROTATE_Y);
	BIND_ENUM_VALUE(PARTICLE_FLAG_DISABLE_Z);
	BIND_ENUM_VALUE(PARTICLE_FLAG_DAMPING_AS_FRICTION);
	BIND_ENUM_VALUE(PARTICLE_FLAG_INHERIT_EMITTER_SCALE);
	BIND_ENUM_VALUE(PARTICLE_FLAG_PRESERVE_COLOR);
	BIND_ENUM_VALUE(PARTICLE_FLAG_MAX);

	BIND_ENUM_VALUE(EMISSION_SHAPE_POINT);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_SPHERE_SURFACE);
	BIND_ENUM_VALUE(EMISSION_SHAPE_BOX);
	BIND_ENUM_VALUE(EMISSION_SHAPE_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_DIRECTED_POINTS);
	BIND_ENUM_VALUE(EMISSION_SHAPE_RING);
	BIND_ENUM_VALUE(EMISSION_SHAPE_MAX);

	BIND_ENUM_VALUE(PARAM_TURB_VEL_INFLUENCE);
	BIND_ENUM_VALUE(PARAM_TURB_INIT_DISPLACEMENT);
	BIND_ENUM_VALUE(PARAM_TURB_INFLUENCE_OVER_LIFE);

	BIND_ENUM_VALUE(SUB_EMITTER_DISABLED);
	BIND_ENUM_VALUE(SUB_EMITTER_CONSTANT);
	BIND_ENUM_VALUE(SUB_EMITTER_AT_END);
	BIND_ENUM_VALUE(SUB_EMITTER_AT_COLLISION);
	BIND_ENUM_VALUE(SUB_EMITTER_AT_START);
	BIND_ENUM_VALUE(SUB_EMITTER_MAX);

	BIND_ENUM_VALUE(COLLISION_DISABLED);
	BIND_ENUM_VALUE(COLLISION_RIGID);
	BIND_ENUM_VALUE(COLLISION_HIDE_ON_CONTACT);
	BIND_ENUM_VALUE(COLLISION_MAX);

#undef ADD_MIN_MAX_PROPERTY
}

ParticleProcessMaterial::ParticleProcessMaterial() :
		element(this) {
	_set_material(RS::get_singleton()->material_create());

	set_direction(Vector3(1, 0, 0));
	set_spread(45);
	set_flatness(0);
	set_param_min(PARAM_INITIAL_LINEAR_VELOCITY, 0);
	set_param_min(PARAM_ANGULAR_VELOCITY, 0);
	set_param_min(PARAM_ORBIT_VELOCITY, 0);
	set_param_min(PARAM_LINEAR_ACCEL, 0);
	set_param_min(PARAM_RADIAL_ACCEL, 0);
	set_param_min(PARAM_TANGENTIAL_ACCEL, 0);
	set_param_min(PARAM_DAMPING, 0);
	set_param_min(PARAM_ANGLE, 0);
	set_param_min(PARAM_SCALE, 1);
	set_param_min(PARAM_HUE_VARIATION, 0);
	set_param_min(PARAM_ANIM_SPEED, 0);
	set_param_min(PARAM_ANIM_OFFSET, 0);
	set_param_max(PARAM_INITIAL_LINEAR_VELOCITY, 0);
	set_param_max(PARAM_ANGULAR_VELOCITY, 0);
	set_param_max(PARAM_ORBIT_VELOCITY, 0);
	set_param_max(PARAM_LINEAR_ACCEL, 0);
	set_param_max(PARAM_RADIAL_ACCEL, 0);
	set_param_max(PARAM_TANGENTIAL_ACCEL, 0);
	set_param_max(PARAM_DAMPING, 0);
	set_param_max(PARAM_ANGLE, 0);
	set_param_max(PARAM_SCALE, 1);
	set_param_max(PARAM_HUE_VARIATION, 0);
	set_param_max(PARAM_ANIM_SPEED, 0);
	set_param_max(PARAM_ANIM_OFFSET, 0);
	set_param_min(PARAM_DIRECTIONAL_VELOCITY, 1.0);
	set_param_max(PARAM_DIRECTIONAL_VELOCITY, 1.0);
	set_use_scale_3d(false);
	set_scale_3d_min(Vector3(1.0, 1.0, 1.0));
	set_scale_3d_max(Vector3(1.0, 1.0, 1.0));
	set_use_rotation_3d(false);
	set_rotation_3d_min(Vector3(0.0, 0.0, 0.0));
	set_rotation_3d_max(Vector3(0.0, 0.0, 0.0));
	set_emission_shape(EMISSION_SHAPE_POINT);
	set_emission_sphere_radius(1);
	set_emission_box_extents(Vector3(1, 1, 1));
	set_emission_ring_axis(Vector3(0, 0, 1.0));
	set_emission_ring_height(1);
	set_emission_ring_radius(1);
	set_emission_ring_inner_radius(0);
	set_emission_ring_cone_angle(90);
	set_emission_shape_offset(Vector3(0.0, 0.0, 0.0));
	set_emission_shape_scale(Vector3(1.0, 1.0, 1.0));

	set_turbulence_enabled(false);
	set_turbulence_noise_speed(Vector3(0.0, 0.0, 0.0));
	set_turbulence_noise_strength(1);
	set_turbulence_noise_scale(9);
	set_turbulence_noise_speed_random(0.2);
	set_param_min(PARAM_TURB_VEL_INFLUENCE, 0.1);
	set_param_max(PARAM_TURB_VEL_INFLUENCE, 0.1);
	set_param_min(PARAM_TURB_INIT_DISPLACEMENT, 0.0);
	set_param_max(PARAM_TURB_INIT_DISPLACEMENT, 0.0);

	set_gravity(Vector3(0, -9.8, 0));
	set_lifetime_randomness(0);

	set_sub_emitter_mode(SUB_EMITTER_DISABLED);
	set_sub_emitter_frequency(4);
	set_sub_emitter_amount_at_end(1);
	set_sub_emitter_amount_at_collision(1);
	set_sub_emitter_amount_at_start(1);
	set_sub_emitter_keep_velocity(false);

	set_attractor_interaction_enabled(true);
	set_collision_mode(COLLISION_DISABLED);
	set_collision_bounce(0.0);
	set_collision_friction(0.0);
	set_collision_use_scale(false);

	for (int i = 0; i < PARTICLE_FLAG_MAX; i++) {
		particle_flags[i] = false;
	}

	set_color(Color(1, 1, 1, 1));

	current_key.invalid_key = 1;
}

ParticleProcessMaterial::~ParticleProcessMaterial() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	MutexLock lock(shader_map_mutex);

	if (_try_release_shader()) {
		RS::get_singleton()->material_set_shader(_get_material(), RID());
	}
}
