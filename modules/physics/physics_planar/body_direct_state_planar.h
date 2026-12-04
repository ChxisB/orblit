/**************************************************************************/
/*  body_direct_state_planar.h                                                */

#pragma once

#include "systems/physics_planar/direct_states/physics_direct_body_state_planar.h"

class OrblitBody2D;

class OrblitPhysicsDirectBodyState2D : public PhysicsDirectBodyState2D {
	ORBLIT_CLASS(OrblitPhysicsDirectBodyState2D, PhysicsDirectBodyState2D);

public:
	OrblitBody2D *body = nullptr;

	virtual Vector2 get_total_gravity() const override;
	virtual real_t get_total_angular_damp() const override;
	virtual real_t get_total_linear_damp() const override;

	virtual Vector2 get_center_of_mass() const override;
	virtual Vector2 get_center_of_mass_local() const override;
	virtual real_t get_inverse_mass() const override;
	virtual real_t get_inverse_inertia() const override;

	virtual void set_linear_velocity(const Vector2 &in_velocity) override;
	virtual Vector2 get_linear_velocity() const override;

	virtual void set_angular_velocity(real_t in_velocity) override;
	virtual real_t get_angular_velocity() const override;

	virtual void set_transform(const Transform2D &in_transform) override;
	virtual Transform2D get_transform() const override;

	virtual Vector2 get_velocity_at_local_position(const Vector2 &in_position) const override;

	virtual void apply_central_impulse(const Vector2 &in_impulse) override;
	virtual void apply_impulse(const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) override;
	virtual void apply_torque_impulse(real_t in_torque) override;

	virtual void apply_central_force(const Vector2 &in_force) override;
	virtual void apply_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) override;
	virtual void apply_torque(real_t in_torque) override;

	virtual void add_constant_central_force(const Vector2 &in_force) override;
	virtual void add_constant_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) override;
	virtual void add_constant_torque(real_t in_torque) override;

	virtual void set_constant_force(const Vector2 &in_force) override;
	virtual Vector2 get_constant_force() const override;

	virtual void set_constant_torque(real_t in_torque) override;
	virtual real_t get_constant_torque() const override;

	virtual void set_sleep_state(bool in_enable) override;
	virtual bool is_sleeping() const override;

	virtual void set_collision_layer(uint32_t in_layer) override;
	virtual uint32_t get_collision_layer() const override;

	virtual void set_collision_mask(uint32_t in_mask_arg) override;
	virtual uint32_t get_collision_mask() const override;

	virtual int get_contact_count() const override;

	virtual Vector2 get_contact_local_position(int in_contact_idx) const override;
	virtual Vector2 get_contact_local_normal(int in_contact_idx) const override;
	virtual int get_contact_local_shape(int in_contact_idx) const override;
	virtual Vector2 get_contact_local_velocity_at_position(int in_contact_idx) const override;

	virtual RID get_contact_collider(int in_contact_idx) const override;
	virtual Vector2 get_contact_collider_position(int in_contact_idx) const override;
	virtual ObjectID get_contact_collider_id(int in_contact_idx) const override;
	virtual int get_contact_collider_shape(int in_contact_idx) const override;
	virtual Vector2 get_contact_collider_velocity_at_position(int in_contact_idx) const override;
	virtual Vector2 get_contact_impulse(int in_contact_idx) const override;

	virtual RequiredResult<PhysicsDirectSpaceState2D> get_space_state() override;

	virtual real_t get_step() const override;
};
