/**************************************************************************/
/*  particles_storage.h                                                   */

#pragma once

#include "core/math/math_defs.h" // real_t
#include "systems/rendering/rendering_system_enums.h"

class RID;
struct AABB;
struct Color;
struct Transform3D;
struct Vector3;

template <typename T>
class Vector;

class RendererParticlesStorage {
public:
	virtual ~RendererParticlesStorage() {}

	/* PARTICLES */

	virtual RID particles_allocate() = 0;
	virtual void particles_initialize(RID in_rid) = 0;
	virtual void particles_free(RID in_rid) = 0;

	virtual void particles_set_mode(RID in_particles, RenderingSystemEnums::ParticlesMode in_mode) = 0;

	virtual void particles_set_emitting(RID in_particles, bool in_emitting) = 0;
	virtual bool particles_get_emitting(RID in_particles) = 0;

	virtual void particles_set_amount(RID in_particles, int in_amount) = 0;
	virtual void particles_set_amount_ratio(RID in_particles, float in_amount_ratio) = 0;
	virtual void particles_set_lifetime(RID in_particles, double in_lifetime) = 0;
	virtual void particles_set_one_shot(RID in_particles, bool in_one_shot) = 0;
	virtual void particles_set_pre_process_time(RID in_particles, double in_time) = 0;
	virtual void particles_request_process_time(RID in_particles, real_t in_request_process_time, real_t in_request_process_time_residual = 0.0) = 0;
	virtual void particles_set_explosiveness_ratio(RID in_particles, real_t in_ratio) = 0;
	virtual void particles_set_randomness_ratio(RID in_particles, real_t in_ratio) = 0;
	virtual void particles_set_custom_aabb(RID in_particles, const AABB &in_aabb_arg) = 0;
	virtual void particles_set_speed_scale(RID in_particles, double in_scale) = 0;
	virtual void particles_set_use_local_coordinates(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_process_material(RID in_particles, RID in_material) = 0;
	virtual RID particles_get_process_material(RID in_particles) const = 0;
	virtual void particles_set_fixed_fps(RID in_particles, int in_fps) = 0;
	virtual void particles_set_interpolate(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_fractional_delta(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_collision_base_size(RID in_particles, real_t in_size_arg) = 0;

	virtual void particles_set_transform_align(RID in_particles, RenderingSystemEnums::ParticlesTransformAlign in_transform_align) = 0;
	virtual void particles_set_transform_align_channel_filter(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_channel_filter) = 0;
	virtual void particles_set_transform_align_axis(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignAxis in_rotation_axis) = 0;

	virtual void particles_set_seed(RID in_particles, uint32_t in_seed) = 0;

	virtual void particles_set_trails(RID in_particles, bool in_enable, double in_length_arg) = 0;
	virtual void particles_set_trail_bind_poses(RID in_particles, const Vector<Transform3D> &in_bind_poses) = 0;

	virtual void particles_restart(RID in_particles) = 0;
	virtual void particles_emit(RID in_particles, const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags) = 0;
	virtual void particles_set_subemitter(RID in_particles, RID in_subemitter_particles) = 0;

	virtual bool particles_is_inactive(RID in_particles) const = 0;

	virtual void particles_set_draw_order(RID in_particles, RenderingSystemEnums::ParticlesDrawOrder in_order_arg) = 0;

	virtual void particles_set_draw_passes(RID in_particles, int in_count) = 0;
	virtual void particles_set_draw_pass_mesh(RID in_particles, int in_pass, RID in_mesh) = 0;

	virtual void particles_request_process(RID in_particles) = 0;
	virtual AABB particles_get_current_aabb(RID in_particles) = 0;
	virtual AABB particles_get_aabb(RID in_particles) const = 0;

	virtual void particles_set_emission_transform(RID in_particles, const Transform3D &in_transform) = 0;
	virtual void particles_set_emitter_velocity(RID in_particles, const Vector3 &in_velocity) = 0;
	virtual void particles_set_interp_to_end(RID in_particles, float in_interp_to_end) = 0;

	virtual int particles_get_draw_passes(RID in_particles) const = 0;
	virtual RID particles_get_draw_pass_mesh(RID in_particles, int in_pass) const = 0;

	virtual void particles_set_view_axis(RID in_particles, const Vector3 &in_axis, const Vector3 &in_up_axis) = 0;

	virtual void particles_add_collision(RID in_particles, RID in_particles_collision_instance) = 0;
	virtual void particles_remove_collision(RID in_particles, RID in_particles_collision_instance) = 0;

	virtual void update_particles() = 0;

	/* PARTICLES COLLISION */

	virtual RID particles_collision_allocate() = 0;
	virtual void particles_collision_initialize(RID in_rid) = 0;
	virtual void particles_collision_free(RID in_rid) = 0;

	virtual void particles_collision_set_collision_type(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionType in_type_arg) = 0;
	virtual void particles_collision_set_cull_mask(RID in_particles_collision, uint32_t in_cull_mask) = 0;
	virtual void particles_collision_set_sphere_radius(RID in_particles_collision, real_t in_radius) = 0; //for spheres
	virtual void particles_collision_set_box_extents(RID in_particles_collision, const Vector3 &in_extents) = 0; //for non-spheres
	virtual void particles_collision_set_attractor_strength(RID in_particles_collision, real_t in_strength) = 0;
	virtual void particles_collision_set_attractor_directionality(RID in_particles_collision, real_t in_directionality) = 0;
	virtual void particles_collision_set_attractor_attenuation(RID in_particles_collision, real_t in_curve) = 0;
	virtual void particles_collision_set_field_texture(RID in_particles_collision, RID in_texture) = 0; //for SDF and vector field, heightfield is dynamic
	virtual void particles_collision_height_field_update(RID in_particles_collision) = 0; //for SDF and vector field
	virtual void particles_collision_set_height_field_resolution(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionHeightfieldResolution in_resolution) = 0; //for SDF and vector field
	virtual AABB particles_collision_get_aabb(RID in_particles_collision) const = 0;
	virtual bool particles_collision_is_heightfield(RID in_particles_collision) const = 0;
	virtual uint32_t particles_collision_get_height_field_mask(RID in_particles_collision) const = 0;
	virtual void particles_collision_set_height_field_mask(RID in_particles_collision, uint32_t in_heightfield_mask) = 0;
	virtual uint32_t particles_collision_get_cull_mask(RID in_particles_collision) const = 0;

	//used from 2D and 3D
	virtual RID particles_collision_instance_create(RID in_collision) = 0;
	virtual void particles_collision_instance_free(RID in_rid) = 0;
	virtual void particles_collision_instance_set_transform(RID in_collision_instance, const Transform3D &in_transform) = 0;
	virtual void particles_collision_instance_set_active(RID in_collision_instance, bool in_active) = 0;
};
