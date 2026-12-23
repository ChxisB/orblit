/**************************************************************************/
/*  particle_process_material_settings.cpp                                */

// Setters of the launch, emitter, 3D, turbulence, sub emitter and collision
// settings.

#include "core/object/class_registry.h"
#include "scene/resources/particle_process_material.h"
#include "systems/rendering/rendering_system.h"

void ParticleProcessMaterial::set_direction(Vector3 in_direction) {
	direction = in_direction;
	_set_uniform(CACHED_NAME("direction"), direction);
}

void ParticleProcessMaterial::set_spread(float in_spread) {
	spread = in_spread;
	_set_uniform(CACHED_NAME("spread"), in_spread);
}

void ParticleProcessMaterial::set_flatness(float in_flatness) {
	flatness = in_flatness;
	_set_uniform(CACHED_NAME("flatness"), in_flatness);
}

void ParticleProcessMaterial::set_velocity_pivot(const Vector3 &in_pivot) {
	velocity_pivot = in_pivot;
	_set_uniform(CACHED_NAME("velocity_pivot"), in_pivot);
}

void ParticleProcessMaterial::set_inherit_velocity_ratio(double in_ratio) {
	inherit_emitter_velocity_ratio = in_ratio;
	_set_uniform(CACHED_NAME("inherit_emitter_velocity_ratio"), in_ratio);
}

void ParticleProcessMaterial::set_gravity(const Vector3 &in_gravity) {
	gravity = in_gravity;
	// The shader takes its up vector from gravity, so it is never zero there.
	_set_uniform(CACHED_NAME("gravity"), gravity == Vector3() ? Vector3(0, -0.000001, 0) : gravity);
}

void ParticleProcessMaterial::set_lifetime_randomness(double in_lifetime) {
	lifetime_randomness = in_lifetime;
	_set_uniform(CACHED_NAME("lifetime_randomness"), lifetime_randomness);
}

void ParticleProcessMaterial::_emit_emission_shape_changed() {
#ifdef TOOLS_ENABLED
	emit_signal(CACHED_NAME("emission_shape_changed"));
#endif
}

void ParticleProcessMaterial::_set_shape_uniform(const StringName &in_uniform, const Variant &in_value) {
	_set_uniform(in_uniform, in_value);
	_emit_emission_shape_changed();
}

void ParticleProcessMaterial::set_emission_shape(EmissionShape in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, EMISSION_SHAPE_MAX);
	emission_shape = in_shape;
	notify_property_list_changed();
	_queue_shader_change();
	_emit_emission_shape_changed();
}

void ParticleProcessMaterial::set_emission_shape_offset(const Vector3 &in_emission_shape_offset) {
	emission_shape_offset = in_emission_shape_offset;
	_set_shape_uniform(CACHED_NAME("emission_shape_offset"), in_emission_shape_offset);
}

void ParticleProcessMaterial::set_emission_shape_scale(const Vector3 &in_emission_shape_scale) {
	emission_shape_scale = in_emission_shape_scale;
	_set_shape_uniform(CACHED_NAME("emission_shape_scale"), in_emission_shape_scale);
}

void ParticleProcessMaterial::set_emission_sphere_radius(real_t in_radius) {
	emission_sphere_radius = in_radius;
	_set_shape_uniform(CACHED_NAME("emission_sphere_radius"), in_radius);
}

void ParticleProcessMaterial::set_emission_box_extents(Vector3 in_extents) {
	emission_box_extents = in_extents;
	_set_shape_uniform(CACHED_NAME("emission_box_extents"), in_extents);
}

void ParticleProcessMaterial::set_emission_ring_axis(Vector3 in_axis) {
	emission_ring.axis = in_axis;
	_set_shape_uniform(CACHED_NAME("emission_ring_axis"), in_axis);
}

void ParticleProcessMaterial::set_emission_ring_height(real_t in_height_arg) {
	emission_ring.height = in_height_arg;
	_set_shape_uniform(CACHED_NAME("emission_ring_height"), in_height_arg);
}

void ParticleProcessMaterial::set_emission_ring_radius(real_t in_radius) {
	emission_ring.radius = in_radius;
	_set_shape_uniform(CACHED_NAME("emission_ring_radius"), in_radius);
}

void ParticleProcessMaterial::set_emission_ring_inner_radius(real_t in_radius) {
	emission_ring.inner_radius = in_radius;
	_set_shape_uniform(CACHED_NAME("emission_ring_inner_radius"), in_radius);
}

void ParticleProcessMaterial::set_emission_ring_cone_angle(real_t in_angle) {
	emission_ring.cone_angle = in_angle;
	_set_shape_uniform(CACHED_NAME("emission_ring_cone_angle"), in_angle);
}

void ParticleProcessMaterial::set_emission_point_texture(const Ref<Texture2D> &in_points_arg) {
	emission_point_texture = in_points_arg;
	_set_texture_uniform(CACHED_NAME("emission_texture_points"), in_points_arg);
}

void ParticleProcessMaterial::set_emission_normal_texture(const Ref<Texture2D> &in_normals) {
	emission_normal_texture = in_normals;
	_set_texture_uniform(CACHED_NAME("emission_texture_normal"), in_normals);
}

// Colors add a lookup to the shader, so this one rebuilds it.
void ParticleProcessMaterial::set_emission_color_texture(const Ref<Texture2D> &in_colors) {
	emission_color_texture = in_colors;
	_set_texture_uniform(CACHED_NAME("emission_texture_color"), in_colors);
	_queue_shader_change();
}

void ParticleProcessMaterial::set_emission_point_count(int in_count) {
	emission_point_count = in_count;
	_set_uniform(CACHED_NAME("emission_texture_point_count"), in_count);
}

void ParticleProcessMaterial::set_use_scale_3d(const bool in_use_scale_3d) {
	if (in_use_scale_3d != use_scale_3d) {
		_queue_shader_change();
	}
	use_scale_3d = in_use_scale_3d;
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_scale_3d_min(const Vector3 &in_scale_3d_min) {
	scale_3d.minimum = in_scale_3d_min;
	if (scale_3d.minimum > scale_3d.maximum) {
		set_scale_3d_max(scale_3d.minimum);
	}
	_set_uniform(CACHED_NAME("scale_3d_min"), in_scale_3d_min);
}

void ParticleProcessMaterial::set_scale_3d_max(const Vector3 &in_scale_3d_max) {
	scale_3d.maximum = in_scale_3d_max;
	if (scale_3d.maximum < scale_3d.minimum) {
		set_scale_3d_min(scale_3d.maximum);
	}
	_set_uniform(CACHED_NAME("scale_3d_max"), in_scale_3d_max);
}

void ParticleProcessMaterial::set_use_rotation_3d(const bool in_use_rotation_3d) {
	if (in_use_rotation_3d != use_rotation_3d) {
		_queue_shader_change();
	}
	use_rotation_3d = in_use_rotation_3d;
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_rotation_3d_min(const Vector3 &in_rotation_3d_min) {
	rotation_3d.minimum = in_rotation_3d_min;
	if (rotation_3d.minimum > rotation_3d.maximum) {
		set_rotation_3d_max(rotation_3d.minimum);
	}
	_set_uniform(CACHED_NAME("rotation_3d_min"), in_rotation_3d_min);
}

void ParticleProcessMaterial::set_rotation_3d_max(const Vector3 &in_rotation_3d_max) {
	rotation_3d.maximum = in_rotation_3d_max;
	if (rotation_3d.maximum < rotation_3d.minimum) {
		set_rotation_3d_min(rotation_3d.maximum);
	}
	_set_uniform(CACHED_NAME("rotation_3d_max"), in_rotation_3d_max);
}

void ParticleProcessMaterial::set_use_rotation_velocity_3d(bool in_use_rotation_velocity_3d) {
	using_rotation_velocity_3d = in_use_rotation_velocity_3d;
	_queue_shader_change();
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_rotation_velocity_3d_min(const Vector3 &in_rotation_velocity_3d_min) {
	rotation_velocity_3d.minimum = in_rotation_velocity_3d_min;
	_set_uniform(CACHED_NAME("rotation_velocity_3d_min"), in_rotation_velocity_3d_min);
}

void ParticleProcessMaterial::set_rotation_velocity_3d_max(const Vector3 &in_rotation_velocity_3d_max) {
	rotation_velocity_3d.maximum = in_rotation_velocity_3d_max;
	_set_uniform(CACHED_NAME("rotation_velocity_3d_max"), in_rotation_velocity_3d_max);
}

void ParticleProcessMaterial::set_rotation_velocity_3d_curve(const Ref<Texture2D> &in_texture) {
	_set_feature_texture(rotation_velocity_3d_curve, CACHED_NAME("rotation_velocity_3d_curve"), in_texture);
}

void ParticleProcessMaterial::set_turbulence_enabled(const bool in_turbulence_enabled) {
	turbulence_enabled = in_turbulence_enabled;
	_set_uniform(CACHED_NAME("turbulence_enabled"), turbulence_enabled);
	_queue_shader_change();
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_turbulence_noise_strength(float in_turbulence_noise_strength) {
	turbulence_noise_strength = in_turbulence_noise_strength;
	_set_uniform(CACHED_NAME("turbulence_noise_strength"), in_turbulence_noise_strength);
}

void ParticleProcessMaterial::set_turbulence_noise_scale(float in_turbulence_noise_scale) {
	turbulence_noise_scale = in_turbulence_noise_scale;
	// The slider runs from 0 to 10. A fourth root maps that to -4 to 0 in the
	// shader, which gives the low end of the slider more room.
	const float exponent = 0.25;
	const float offset = 4.0;
	const float slider_max = 10.0;
	const float rescale = offset / std::pow(slider_max, exponent);
	_set_uniform(CACHED_NAME("turbulence_noise_scale"), std::pow(in_turbulence_noise_scale, exponent) * rescale - offset);
}

void ParticleProcessMaterial::set_turbulence_noise_speed(const Vector3 &in_turbulence_noise_speed) {
	turbulence_noise_speed = in_turbulence_noise_speed;
	_set_uniform(CACHED_NAME("turbulence_noise_speed"), turbulence_noise_speed);
}

void ParticleProcessMaterial::set_turbulence_noise_speed_random(float in_turbulence_noise_speed_random) {
	turbulence_noise_speed_random = in_turbulence_noise_speed_random;
	_set_uniform(CACHED_NAME("turbulence_noise_speed_random"), in_turbulence_noise_speed_random);
}

void ParticleProcessMaterial::set_sub_emitter_mode(SubEmitterMode in_sub_emitter_mode) {
	sub_emitter_mode = in_sub_emitter_mode;
	_queue_shader_change();
	notify_property_list_changed();
	if (sub_emitter_mode != SUB_EMITTER_DISABLED && RenderingSystem::get_singleton()->is_low_end()) {
		PRINT_EDITOR_WARNING_ONCE("Sub-emitter modes other than SUB_EMITTER_DISABLED are not supported in the Compatibility renderer.");
	}
}

void ParticleProcessMaterial::set_sub_emitter_frequency(double in_frequency) {
	sub_emitter_frequency = in_frequency;
	// The shader wants the time between two spawns.
	_set_uniform(CACHED_NAME("sub_emitter_frequency"), 1.0 / in_frequency);
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_start(int in_amount) {
	sub_emitter_amount_at_start = in_amount;
	_set_uniform(CACHED_NAME("sub_emitter_amount_at_start"), in_amount);
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_end(int in_amount) {
	sub_emitter_amount_at_end = in_amount;
	_set_uniform(CACHED_NAME("sub_emitter_amount_at_end"), in_amount);
}

void ParticleProcessMaterial::set_sub_emitter_amount_at_collision(int in_amount) {
	sub_emitter_amount_at_collision = in_amount;
	_set_uniform(CACHED_NAME("sub_emitter_amount_at_collision"), in_amount);
}

void ParticleProcessMaterial::set_sub_emitter_keep_velocity(bool in_enable) {
	sub_emitter_keep_velocity = in_enable;
	_set_uniform(CACHED_NAME("sub_emitter_keep_velocity"), in_enable);
}

void ParticleProcessMaterial::set_attractor_interaction_enabled(bool in_enable) {
	attractor_interaction_enabled = in_enable;
	_queue_shader_change();
}

void ParticleProcessMaterial::set_collision_mode(CollisionMode in_collision_mode) {
	collision_mode = in_collision_mode;
	_queue_shader_change();
	notify_property_list_changed();
}

void ParticleProcessMaterial::set_collision_friction(float in_friction) {
	collision_friction = in_friction;
	_set_uniform(CACHED_NAME("collision_friction"), in_friction);
}

void ParticleProcessMaterial::set_collision_bounce(float in_bounce) {
	collision_bounce = in_bounce;
	_set_uniform(CACHED_NAME("collision_bounce"), in_bounce);
}

void ParticleProcessMaterial::set_collision_use_scale(bool in_scale) {
	collision_scale = in_scale;
	_queue_shader_change();
}
