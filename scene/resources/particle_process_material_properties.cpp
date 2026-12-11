/**************************************************************************/
/*  particle_process_material_properties.cpp                              */

// What the inspector and scripts see, and which of it applies right now.

#include "core/config/engine.h"
#include "core/containers/rb_set.h"
#include "core/object/class_registry.h"
#include "scene/resources/material_bindings.h"
#include "scene/resources/particle_process_material.h"

#include <iterator>

static RBSet<String> particle_min_max_properties;

// A minimum or maximum the inspector shows as its own row. The directional
// velocity pair is one of them until _is_property_hidden() drops it.
static bool particle_bound_has_own_row(const String &in_name) {
	return in_name.begins_with("directional_velocity_") || in_name.begins_with("rotation_velocity") || in_name.begins_with("scale_3d") || in_name.begins_with("rotation_3d");
}

// These pairs were registered getter first. The order is part of the extension API.
#define BIND_PARTICLE_GET_SET(m_name, m_argument) \
	ClassRegistry::bind_method(D_METHOD("get_" #m_name), &self_type::get_##m_name); \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, m_argument), &self_type::set_##m_name)

// The param family takes the Parameter first in both directions.
#define BIND_PARTICLE_PARAM(m_name, m_value) \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, "param", m_value), &self_type::set_##m_name); \
	ClassRegistry::bind_method(D_METHOD("get_" #m_name, "param"), &self_type::get_##m_name)

bool ParticleProcessMaterial::has_min_max_property(const String &in_name_arg) {
	return particle_min_max_properties.has(in_name_arg);
}

bool ParticleProcessMaterial::_is_property_hidden(const String &in_name) const {
	if (in_name.begins_with("emission_ring_")) {
		return emission_shape != EMISSION_SHAPE_RING;
	}
	const bool from_points = emission_shape == EMISSION_SHAPE_POINTS || emission_shape == EMISSION_SHAPE_DIRECTED_POINTS;
	const bool not_rigid = collision_mode != COLLISION_RIGID;
	const bool not_directional = tex_parameters[PARAM_DIRECTIONAL_VELOCITY].is_null();
	const MaterialPropertyRule hidden[] = {
		{ "emission_sphere_radius", emission_shape != EMISSION_SHAPE_SPHERE && emission_shape != EMISSION_SHAPE_SPHERE_SURFACE },
		{ "emission_box_extents", emission_shape != EMISSION_SHAPE_BOX },
		{ "emission_point_texture", !from_points },
		{ "emission_color_texture", !from_points },
		{ "emission_point_count", !from_points },
		{ "emission_normal_texture", emission_shape != EMISSION_SHAPE_DIRECTED_POINTS },
		{ "sub_emitter_frequency", sub_emitter_mode != SUB_EMITTER_CONSTANT },
		{ "sub_emitter_amount_at_end", sub_emitter_mode != SUB_EMITTER_AT_END },
		{ "sub_emitter_amount_at_collision", sub_emitter_mode != SUB_EMITTER_AT_COLLISION },
		{ "sub_emitter_amount_at_start", sub_emitter_mode != SUB_EMITTER_AT_START },
		{ "collision_friction", not_rigid },
		{ "collision_bounce", not_rigid },
		{ "directional_velocity_min", not_directional },
		{ "directional_velocity_max", not_directional },
		{ "rotation_velocity_3d_min", !using_rotation_velocity_3d },
		{ "rotation_velocity_3d_max", !using_rotation_velocity_3d },
		{ "rotation_velocity_3d_curve", !using_rotation_velocity_3d },
	};
	return material_rule_applies(in_name, hidden);
}

// Scale over velocity and orbit only do something with their curve. Orbit in two
// dimensions works without one.
bool ParticleProcessMaterial::_is_curve_range_unused(const String &in_name) const {
	if (in_name.begins_with("scale_over_velocity_")) {
		return tex_parameters[PARAM_SCALE_OVER_VELOCITY].is_null();
	}
	return tex_parameters[PARAM_ORBIT_VELOCITY].is_null() && !particle_flags[PARTICLE_FLAG_DISABLE_Z];
}

// Scale and rotation list either their single value or their three axes.
void ParticleProcessMaterial::_hide_replaced_axes(PropertyInfo &in_property) const {
	const bool flat = particle_flags[PARTICLE_FLAG_DISABLE_Z] || !use_rotation_3d;
	const MaterialPropertyRule hidden[] = {
		{ "scale", use_scale_3d },
		{ "scale_3d_min", !use_scale_3d },
		{ "scale_3d_max", !use_scale_3d },
		{ "rotation_3d_min", flat },
		{ "rotation_3d_max", flat },
	};
	if (material_rule_applies(in_property.name, hidden)) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

// The inspector edits each minimum and maximum as one range, so the two floats
// behind it are saved but not listed. A few pairs mean something else and stay.
void ParticleProcessMaterial::_validate_editor_property(PropertyInfo &in_property) const {
	const String property_name = in_property.name;
	const bool is_bound = property_name.ends_with("_min") || property_name.ends_with("_max");
	const bool is_curve_range = property_name.begins_with("scale_over_velocity_") || property_name.begins_with("orbit_velocity_");
	if (is_bound && is_curve_range) {
		if (_is_curve_range_unused(property_name)) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	} else if (is_bound && !particle_bound_has_own_row(property_name)) {
		in_property.usage &= ~PROPERTY_USAGE_EDITOR;
	} else {
		_hide_replaced_axes(in_property);
	}
}

void ParticleProcessMaterial::_validate_property(PropertyInfo &in_property) const {
	if (_is_property_hidden(in_property.name)) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (Engine::get_singleton()->is_editor_hint()) {
		_validate_editor_property(in_property);
	}
}

// Registration order is what the extension API lists, so it is kept here.
void ParticleProcessMaterial::register_members() {
	_bind_launch_methods();
	_bind_shape_methods();
	_bind_behavior_methods();

	_add_flag_properties();
	_add_position_properties();
	_add_launch_properties();
	_add_velocity_properties();
	_add_acceleration_properties();
	_add_display_properties();
	_add_color_properties();
	_add_turbulence_properties();
	_add_collision_properties();
	_add_sub_emitter_properties();

	ADD_SIGNAL(MethodInfo("emission_shape_changed"));
	_bind_constants();
}

void ParticleProcessMaterial::_bind_launch_methods() {
	BIND_MATERIAL_VALUE(direction, "degrees");
	BIND_MATERIAL_VALUE(inherit_velocity_ratio, "ratio");
	BIND_MATERIAL_VALUE(spread, "degrees");
	BIND_MATERIAL_VALUE(flatness, "amount");

	BIND_PARTICLE_PARAM(param, "value");
	BIND_PARTICLE_PARAM(param_min, "value");
	BIND_PARTICLE_PARAM(param_max, "value");
	BIND_PARTICLE_PARAM(param_texture, "texture");
	BIND_MATERIAL_VALUE(color, "color");

	ClassRegistry::bind_method(D_METHOD("set_use_scale_3d", "using_scale_3d"), &self_type::set_use_scale_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_scale_3d"), &self_type::is_using_scale_3d);
	BIND_MATERIAL_VALUE(scale_3d_min, "scale_3d_min");
	BIND_MATERIAL_VALUE(scale_3d_max, "scale_3d_max");
	ClassRegistry::bind_method(D_METHOD("set_use_rotation_3d", "using_rotation_3d"), &self_type::set_use_rotation_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_rotation_3d"), &self_type::is_using_rotation_3d);
	BIND_MATERIAL_VALUE(rotation_3d_min, "rotation_3d_min");
	BIND_MATERIAL_VALUE(rotation_3d_max, "rotation_3d_max");

	BIND_MATERIAL_VALUE(color_ramp, "ramp");
	BIND_MATERIAL_VALUE(alpha_curve, "curve");
	BIND_MATERIAL_VALUE(emission_curve, "curve");
	BIND_MATERIAL_VALUE(color_initial_ramp, "ramp");
	BIND_MATERIAL_VALUE(velocity_limit_curve, "curve");

	ClassRegistry::bind_method(D_METHOD("set_particle_flag", "particle_flag", "enable"), &self_type::set_particle_flag);
	ClassRegistry::bind_method(D_METHOD("get_particle_flag", "particle_flag"), &self_type::get_particle_flag);
	BIND_MATERIAL_VALUE(velocity_pivot, "pivot");
}

void ParticleProcessMaterial::_bind_shape_methods() {
	BIND_MATERIAL_VALUE(emission_shape, "shape");
	BIND_MATERIAL_VALUE(emission_sphere_radius, "radius");
	BIND_MATERIAL_VALUE(emission_box_extents, "extents");
	BIND_MATERIAL_VALUE(emission_point_texture, "texture");
	BIND_MATERIAL_VALUE(emission_normal_texture, "texture");
	BIND_MATERIAL_VALUE(emission_color_texture, "texture");
	BIND_MATERIAL_VALUE(emission_point_count, "point_count");
	BIND_MATERIAL_VALUE(emission_ring_axis, "axis");
	BIND_MATERIAL_VALUE(emission_ring_height, "height");
	BIND_MATERIAL_VALUE(emission_ring_radius, "radius");
	BIND_MATERIAL_VALUE(emission_ring_inner_radius, "inner_radius");
	BIND_MATERIAL_VALUE(emission_ring_cone_angle, "cone_angle");
	BIND_MATERIAL_VALUE(emission_shape_offset, "emission_shape_offset");
	BIND_MATERIAL_VALUE(emission_shape_scale, "emission_shape_scale");
}

void ParticleProcessMaterial::_bind_behavior_methods() {
	BIND_PARTICLE_GET_SET(turbulence_enabled, "turbulence_enabled");
	BIND_PARTICLE_GET_SET(turbulence_noise_strength, "turbulence_noise_strength");
	BIND_PARTICLE_GET_SET(turbulence_noise_scale, "turbulence_noise_scale");
	BIND_PARTICLE_GET_SET(turbulence_noise_speed_random, "turbulence_noise_speed_random");
	BIND_PARTICLE_GET_SET(turbulence_noise_speed, "turbulence_noise_speed");
	BIND_PARTICLE_GET_SET(gravity, "accel_vec");
	BIND_MATERIAL_VALUE(lifetime_randomness, "randomness");

	BIND_PARTICLE_GET_SET(sub_emitter_mode, "mode");
	BIND_PARTICLE_GET_SET(sub_emitter_frequency, "hz");
	BIND_PARTICLE_GET_SET(sub_emitter_amount_at_end, "amount");
	BIND_PARTICLE_GET_SET(sub_emitter_amount_at_collision, "amount");
	BIND_PARTICLE_GET_SET(sub_emitter_amount_at_start, "amount");
	BIND_PARTICLE_GET_SET(sub_emitter_keep_velocity, "enable");

	ClassRegistry::bind_method(D_METHOD("set_attractor_interaction_enabled", "enabled"), &self_type::set_attractor_interaction_enabled);
	ClassRegistry::bind_method(D_METHOD("is_attractor_interaction_enabled"), &self_type::is_attractor_interaction_enabled);
	BIND_MATERIAL_VALUE(collision_mode, "mode");
	ClassRegistry::bind_method(D_METHOD("set_collision_use_scale", "radius"), &self_type::set_collision_use_scale);
	ClassRegistry::bind_method(D_METHOD("is_collision_using_scale"), &self_type::is_collision_using_scale);
	BIND_MATERIAL_VALUE(collision_friction, "friction");
	BIND_MATERIAL_VALUE(collision_bounce, "bounce");

	// The bound setter name differs from the C++ one.
	ClassRegistry::bind_method(D_METHOD("set_using_rotation_velocity_3d", "use_rotation_velocity_3d"), &self_type::set_use_rotation_velocity_3d);
	ClassRegistry::bind_method(D_METHOD("is_using_rotation_velocity_3d"), &self_type::is_using_rotation_velocity_3d);
	BIND_MATERIAL_VALUE(rotation_velocity_3d_max, "rotation_velocity_3d_max");
	BIND_MATERIAL_VALUE(rotation_velocity_3d_min, "rotation_velocity_3d_min");
	BIND_MATERIAL_VALUE(rotation_velocity_3d_curve, "rotation_velocity_3d_curve");
}

// A value ranged per particle: one pair for the inspector and two saved floats.
void ParticleProcessMaterial::_add_param_range(const String &in_name, const char *in_range, Parameter in_param) {
	ADD_PROPERTYI(PropertyInfo(Variant::VECTOR2, in_name, PROPERTY_HINT_RANGE, in_range, PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_INTERNAL), "set_param", "get_param", in_param);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, in_name + "_min", PROPERTY_HINT_RANGE, in_range), "set_param_min", "get_param_min", in_param);
	ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, in_name + "_max", PROPERTY_HINT_RANGE, in_range), "set_param_max", "get_param_max", in_param);
	particle_min_max_properties.insert(in_name);
}

void ParticleProcessMaterial::_add_param_curve(const String &in_name, const String &in_types, Parameter in_param) {
	ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, in_name, PROPERTY_HINT_RESOURCE_TYPE, in_types), "set_param_texture", "get_param_texture", in_param);
}

// For a property whose setter and getter are named after it.
void ParticleProcessMaterial::_add_accessor_property(const PropertyInfo &in_info) {
	ADD_PROPERTY(in_info, "set_" + in_info.name, "get_" + in_info.name);
}

void ParticleProcessMaterial::_add_flag_properties() {
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "lifetime_randomness", PROPERTY_HINT_RANGE, "0,1,0.01"));

	static const char *const flag_names[] = { "align_y", "rotate_y", "disable_z", "damping_as_friction", "inherit_emitter_scale", "preserve_color" };
	static_assert(std::size(flag_names) == PARTICLE_FLAG_MAX, "Name every particle flag.");
	ADD_GROUP("Particle Flags", "particle_flag_");
	for (int i = 0; i < PARTICLE_FLAG_MAX; i++) {
		ADD_PROPERTYI(PropertyInfo(Variant::BOOL, String("particle_flag_") + flag_names[i]), "set_particle_flag", "get_particle_flag", i);
	}
}

void ParticleProcessMaterial::_add_position_properties() {
	const String texture_type = Texture2D::get_static_class_name();
	const char *const ring_range = "0,1000,0.01,or_greater";

	ADD_GROUP("Spawn", "");
	ADD_SUBGROUP("Position", "");
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "emission_shape_offset"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "emission_shape_scale"));
	_add_accessor_property(PropertyInfo(Variant::INT, "emission_shape", PROPERTY_HINT_ENUM, "Point,Sphere,Sphere Surface,Box,Points,Directed Points,Ring"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "emission_sphere_radius", PROPERTY_HINT_RANGE, "0.01,128,0.01,or_greater"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "emission_box_extents"));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "emission_point_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_type));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "emission_normal_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_type));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "emission_color_texture", PROPERTY_HINT_RESOURCE_TYPE, texture_type));
	_add_accessor_property(PropertyInfo(Variant::INT, "emission_point_count", PROPERTY_HINT_RANGE, "0,1000000,1"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "emission_ring_axis"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "emission_ring_height", PROPERTY_HINT_RANGE, ring_range));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "emission_ring_radius", PROPERTY_HINT_RANGE, ring_range));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "emission_ring_inner_radius", PROPERTY_HINT_RANGE, ring_range));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "emission_ring_cone_angle", PROPERTY_HINT_RANGE, "0,90,0.01,degrees"));
}

void ParticleProcessMaterial::_add_launch_properties() {
	ADD_SUBGROUP("Angle", "");
	_add_param_range("angle", "-720,720,0.1,or_less,or_greater,degrees", PARAM_ANGLE);
	_add_param_curve("angle_curve", CurveTexture::get_static_class_name(), PARAM_ANGLE);

	ADD_SUBGROUP("Rotation 3D", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_rotation_3d", PROPERTY_HINT_GROUP_ENABLE), "set_use_rotation_3d", "is_using_rotation_3d");
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "rotation_3d_min"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "rotation_3d_max"));

	ADD_SUBGROUP("Velocity", "");
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "inherit_velocity_ratio", PROPERTY_HINT_RANGE, "0.0,1.0,0.001,or_less,or_greater"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "velocity_pivot"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "direction"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "spread", PROPERTY_HINT_RANGE, "0,180,0.001"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "flatness", PROPERTY_HINT_RANGE, "0,1,0.001"));
	_add_param_range("initial_velocity", "0,1000,0.01,or_less,or_greater", PARAM_INITIAL_LINEAR_VELOCITY);
}

void ParticleProcessMaterial::_add_velocity_properties() {
	const String curve_type = CurveTexture::get_static_class_name();
	const char *const either_curve = "CurveTexture,CurveXYZTexture";

	ADD_GROUP("Animated Velocity", "");
	ADD_SUBGROUP("Velocity Limit", "");
	ADD_SUBGROUP("Angular Velocity", "angular_");
	_add_param_range("angular_velocity", "-720,720,0.01,or_less,or_greater", PARAM_ANGULAR_VELOCITY);
	_add_param_curve("angular_velocity_curve", curve_type, PARAM_ANGULAR_VELOCITY);
	ADD_SUBGROUP("Directional Velocity", "directional_");
	_add_param_range("directional_velocity", "-720,720,0.01,or_less,or_greater", PARAM_DIRECTIONAL_VELOCITY);
	_add_param_curve("directional_velocity_curve", CurveXYZTexture::get_static_class_name(), PARAM_DIRECTIONAL_VELOCITY);
	ADD_SUBGROUP("Orbit Velocity", "orbit_");
	_add_param_range("orbit_velocity", "-2,2,0.001,or_less,or_greater", PARAM_ORBIT_VELOCITY);
	_add_param_curve("orbit_velocity_curve", either_curve, PARAM_ORBIT_VELOCITY);
	ADD_SUBGROUP("Radial Velocity", "radial_");
	_add_param_range("radial_velocity", "-1000,1000,0.01,or_less,or_greater", PARAM_RADIAL_VELOCITY);
	_add_param_curve("radial_velocity_curve", curve_type, PARAM_RADIAL_VELOCITY);
	ADD_SUBGROUP("Velocity Limit", "");
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "velocity_limit_curve", PROPERTY_HINT_RESOURCE_TYPE, curve_type));

	ADD_SUBGROUP("Rotation Velocity 3D", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_rotation_velocity_3d", PROPERTY_HINT_GROUP_ENABLE), "set_using_rotation_velocity_3d", "is_using_rotation_velocity_3d");
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "rotation_velocity_3d_min"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "rotation_velocity_3d_max"));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "rotation_velocity_3d_curve", PROPERTY_HINT_RESOURCE_TYPE, CurveXYZTexture::get_static_class_name()));
}

void ParticleProcessMaterial::_add_acceleration_properties() {
	const String curve_type = CurveTexture::get_static_class_name();
	const char *const accel_range = "-100,100,0.01,or_less,or_greater";

	ADD_GROUP("Accelerations", "");
	ADD_SUBGROUP("Gravity", "");
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "gravity"));
	ADD_SUBGROUP("Linear Accel", "linear_");
	_add_param_range("linear_accel", accel_range, PARAM_LINEAR_ACCEL);
	_add_param_curve("linear_accel_curve", curve_type, PARAM_LINEAR_ACCEL);
	ADD_SUBGROUP("Radial Accel", "radial_");
	_add_param_range("radial_accel", accel_range, PARAM_RADIAL_ACCEL);
	_add_param_curve("radial_accel_curve", curve_type, PARAM_RADIAL_ACCEL);
	ADD_SUBGROUP("Tangential Accel", "tangential_");
	_add_param_range("tangential_accel", accel_range, PARAM_TANGENTIAL_ACCEL);
	_add_param_curve("tangential_accel_curve", curve_type, PARAM_TANGENTIAL_ACCEL);
	ADD_SUBGROUP("Damping", "");
	_add_param_range("damping", "0,100,0.001,or_greater", PARAM_DAMPING);
	_add_param_curve("damping_curve", curve_type, PARAM_DAMPING);
	ADD_SUBGROUP("Attractor Interaction", "attractor_interaction_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "attractor_interaction_enabled"), "set_attractor_interaction_enabled", "is_attractor_interaction_enabled");
}

void ParticleProcessMaterial::_add_display_properties() {
	const char *const scale_range = "0,1000,0.01,or_greater";
	const char *const either_curve = "CurveTexture,CurveXYZTexture";

	ADD_GROUP("Display", "");
	ADD_SUBGROUP("Scale", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_scale_3d"), "set_use_scale_3d", "is_using_scale_3d");
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "scale_3d_min", PROPERTY_HINT_LINK, ""));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "scale_3d_max", PROPERTY_HINT_LINK, ""));
	_add_param_range("scale", scale_range, PARAM_SCALE);
	_add_param_curve("scale_curve", either_curve, PARAM_SCALE);
	ADD_SUBGROUP("Scale Over Velocity", "");
	_add_param_range("scale_over_velocity", scale_range, PARAM_SCALE_OVER_VELOCITY);
	_add_param_curve("scale_over_velocity_curve", either_curve, PARAM_SCALE_OVER_VELOCITY);
}

void ParticleProcessMaterial::_add_color_properties() {
	const String curve_type = CurveTexture::get_static_class_name();

	ADD_SUBGROUP("Color Curves", "");
	_add_accessor_property(PropertyInfo(Variant::COLOR, "color"));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "color_ramp", PROPERTY_HINT_RESOURCE_TYPE, "GradientTexture1D"));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "color_initial_ramp", PROPERTY_HINT_RESOURCE_TYPE, "GradientTexture1D"));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "alpha_curve", PROPERTY_HINT_RESOURCE_TYPE, curve_type));
	_add_accessor_property(PropertyInfo(Variant::OBJECT, "emission_curve", PROPERTY_HINT_RESOURCE_TYPE, curve_type));

	ADD_SUBGROUP("Hue Variation", "hue_");
	_add_param_range("hue_variation", "-1,1,0.01", PARAM_HUE_VARIATION);
	_add_param_curve("hue_variation_curve", curve_type, PARAM_HUE_VARIATION);
	ADD_SUBGROUP("Animation", "anim_");
	_add_param_range("anim_speed", "0,16,0.01,or_less,or_greater", PARAM_ANIM_SPEED);
	_add_param_curve("anim_speed_curve", curve_type, PARAM_ANIM_SPEED);
	_add_param_range("anim_offset", "0,1,0.0001", PARAM_ANIM_OFFSET);
	_add_param_curve("anim_offset_curve", curve_type, PARAM_ANIM_OFFSET);
}

void ParticleProcessMaterial::_add_turbulence_properties() {
	ADD_GROUP("Turbulence", "turbulence_");
	_add_accessor_property(PropertyInfo(Variant::BOOL, "turbulence_enabled", PROPERTY_HINT_GROUP_ENABLE));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "turbulence_noise_strength", PROPERTY_HINT_RANGE, "0,20,0.01"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "turbulence_noise_scale", PROPERTY_HINT_RANGE, "0,10,0.001,or_greater"));
	_add_accessor_property(PropertyInfo(Variant::VECTOR3, "turbulence_noise_speed"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "turbulence_noise_speed_random", PROPERTY_HINT_RANGE, "0,4,0.01"));
	_add_param_range("turbulence_influence", "0,1,0.001", PARAM_TURB_VEL_INFLUENCE);
	_add_param_range("turbulence_initial_displacement", "-100,100,0.1", PARAM_TURB_INIT_DISPLACEMENT);
	_add_param_curve("turbulence_influence_over_life", CurveTexture::get_static_class_name(), PARAM_TURB_INFLUENCE_OVER_LIFE);
}

void ParticleProcessMaterial::_add_collision_properties() {
	ADD_GROUP("Collision", "collision_");
	_add_accessor_property(PropertyInfo(Variant::INT, "collision_mode", PROPERTY_HINT_ENUM, "Disabled,Rigid,Hide On Contact"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "collision_friction", PROPERTY_HINT_RANGE, "0,1,0.01"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "collision_bounce", PROPERTY_HINT_RANGE, "0,1,0.01"));
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collision_use_scale"), "set_collision_use_scale", "is_collision_using_scale");
}

void ParticleProcessMaterial::_add_sub_emitter_properties() {
	const char *const amount_range = "1,32,1";

	ADD_GROUP("Sub Emitter", "sub_emitter_");
	_add_accessor_property(PropertyInfo(Variant::INT, "sub_emitter_mode", PROPERTY_HINT_ENUM, "Disabled:0,Constant:1,At Start:4,At End:2,At Collision:3"));
	_add_accessor_property(PropertyInfo(Variant::FLOAT, "sub_emitter_frequency", PROPERTY_HINT_RANGE, "0.01,100,0.01,suffix:Hz"));
	_add_accessor_property(PropertyInfo(Variant::INT, "sub_emitter_amount_at_end", PROPERTY_HINT_RANGE, amount_range));
	_add_accessor_property(PropertyInfo(Variant::INT, "sub_emitter_amount_at_collision", PROPERTY_HINT_RANGE, amount_range));
	_add_accessor_property(PropertyInfo(Variant::INT, "sub_emitter_amount_at_start", PROPERTY_HINT_RANGE, amount_range));
	_add_accessor_property(PropertyInfo(Variant::BOOL, "sub_emitter_keep_velocity"));
}

// The turbulence parameters were added later and keep their later place.
void ParticleProcessMaterial::_bind_constants() {
	BIND_MATERIAL_ENUM(Parameter, PARAM_INITIAL_LINEAR_VELOCITY, PARAM_ANGULAR_VELOCITY, PARAM_ORBIT_VELOCITY, PARAM_LINEAR_ACCEL,
			PARAM_RADIAL_ACCEL, PARAM_TANGENTIAL_ACCEL, PARAM_DAMPING, PARAM_ANGLE, PARAM_SCALE, PARAM_HUE_VARIATION, PARAM_ANIM_SPEED,
			PARAM_ANIM_OFFSET, PARAM_RADIAL_VELOCITY, PARAM_DIRECTIONAL_VELOCITY, PARAM_SCALE_OVER_VELOCITY, PARAM_MAX);
	BIND_MATERIAL_ENUM(ParticleFlags, PARTICLE_FLAG_ALIGN_Y_TO_VELOCITY, PARTICLE_FLAG_ROTATE_Y, PARTICLE_FLAG_DISABLE_Z,
			PARTICLE_FLAG_DAMPING_AS_FRICTION, PARTICLE_FLAG_INHERIT_EMITTER_SCALE, PARTICLE_FLAG_PRESERVE_COLOR, PARTICLE_FLAG_MAX);
	BIND_MATERIAL_ENUM(EmissionShape, EMISSION_SHAPE_POINT, EMISSION_SHAPE_SPHERE, EMISSION_SHAPE_SPHERE_SURFACE, EMISSION_SHAPE_BOX,
			EMISSION_SHAPE_POINTS, EMISSION_SHAPE_DIRECTED_POINTS, EMISSION_SHAPE_RING, EMISSION_SHAPE_MAX);
	BIND_MATERIAL_ENUM(Parameter, PARAM_TURB_VEL_INFLUENCE, PARAM_TURB_INIT_DISPLACEMENT, PARAM_TURB_INFLUENCE_OVER_LIFE);
	BIND_MATERIAL_ENUM(SubEmitterMode, SUB_EMITTER_DISABLED, SUB_EMITTER_CONSTANT, SUB_EMITTER_AT_END, SUB_EMITTER_AT_COLLISION,
			SUB_EMITTER_AT_START, SUB_EMITTER_MAX);
	BIND_MATERIAL_ENUM(CollisionMode, COLLISION_DISABLED, COLLISION_RIGID, COLLISION_HIDE_ON_CONTACT, COLLISION_MAX);
}
