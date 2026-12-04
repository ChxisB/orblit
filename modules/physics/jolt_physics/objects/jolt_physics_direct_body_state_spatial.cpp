/**************************************************************************/
/*  jolt_physics_direct_body_state_spatial.cpp                                 */

#include "jolt_physics_direct_body_state_spatial.h"

#include "../spaces/jolt_physics_direct_space_state_spatial.h"
#include "../spaces/jolt_space_spatial.h"
#include "jolt_body_spatial.h"

JoltPhysicsDirectBodyState3D::JoltPhysicsDirectBodyState3D(JoltBody3D *in_body) :
		body(in_body) {
}

Vector3 JoltPhysicsDirectBodyState3D::get_total_gravity() const {
	return body->get_total_gravity();
}

real_t JoltPhysicsDirectBodyState3D::get_total_angular_damp() const {
	return (real_t)body->get_total_angular_damp();
}

real_t JoltPhysicsDirectBodyState3D::get_total_linear_damp() const {
	return (real_t)body->get_total_linear_damp();
}

Vector3 JoltPhysicsDirectBodyState3D::get_center_of_mass() const {
	return body->get_center_of_mass_relative();
}

Vector3 JoltPhysicsDirectBodyState3D::get_center_of_mass_local() const {
	return body->get_center_of_mass_local();
}

Basis JoltPhysicsDirectBodyState3D::get_principal_inertia_axes() const {
	return body->get_principal_inertia_axes();
}

real_t JoltPhysicsDirectBodyState3D::get_inverse_mass() const {
	return 1.0 / body->get_mass();
}

Vector3 JoltPhysicsDirectBodyState3D::get_inverse_inertia() const {
	return body->get_inverse_inertia();
}

Basis JoltPhysicsDirectBodyState3D::get_inverse_inertia_tensor() const {
	return body->get_inverse_inertia_tensor();
}

Vector3 JoltPhysicsDirectBodyState3D::get_linear_velocity() const {
	return body->get_linear_velocity();
}

void JoltPhysicsDirectBodyState3D::set_linear_velocity(const Vector3 &in_velocity) {
	return body->set_linear_velocity(in_velocity);
}

Vector3 JoltPhysicsDirectBodyState3D::get_angular_velocity() const {
	return body->get_angular_velocity();
}

void JoltPhysicsDirectBodyState3D::set_angular_velocity(const Vector3 &in_velocity) {
	return body->set_angular_velocity(in_velocity);
}

void JoltPhysicsDirectBodyState3D::set_transform(const Transform3D &in_transform) {
	return body->set_transform(in_transform);
}

Transform3D JoltPhysicsDirectBodyState3D::get_transform() const {
	return body->get_transform_scaled();
}

Vector3 JoltPhysicsDirectBodyState3D::get_velocity_at_local_position(const Vector3 &in_local_position) const {
	return body->get_velocity_at_position(body->get_position() + in_local_position);
}

void JoltPhysicsDirectBodyState3D::apply_central_impulse(const Vector3 &in_impulse) {
	return body->apply_central_impulse(in_impulse);
}

void JoltPhysicsDirectBodyState3D::apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position) {
	return body->apply_impulse(in_impulse, in_position);
}

void JoltPhysicsDirectBodyState3D::apply_torque_impulse(const Vector3 &in_impulse) {
	return body->apply_torque_impulse(in_impulse);
}

void JoltPhysicsDirectBodyState3D::apply_central_force(const Vector3 &in_force) {
	return body->apply_central_force(in_force);
}

void JoltPhysicsDirectBodyState3D::apply_force(const Vector3 &in_force, const Vector3 &in_position) {
	return body->apply_force(in_force, in_position);
}

void JoltPhysicsDirectBodyState3D::apply_torque(const Vector3 &in_torque) {
	return body->apply_torque(in_torque);
}

void JoltPhysicsDirectBodyState3D::add_constant_central_force(const Vector3 &in_force) {
	return body->add_constant_central_force(in_force);
}

void JoltPhysicsDirectBodyState3D::add_constant_force(const Vector3 &in_force, const Vector3 &in_position) {
	return body->add_constant_force(in_force, in_position);
}

void JoltPhysicsDirectBodyState3D::add_constant_torque(const Vector3 &in_torque) {
	return body->add_constant_torque(in_torque);
}

Vector3 JoltPhysicsDirectBodyState3D::get_constant_force() const {
	return body->get_constant_force();
}

void JoltPhysicsDirectBodyState3D::set_constant_force(const Vector3 &in_force) {
	return body->set_constant_force(in_force);
}

Vector3 JoltPhysicsDirectBodyState3D::get_constant_torque() const {
	return body->get_constant_torque();
}

void JoltPhysicsDirectBodyState3D::set_constant_torque(const Vector3 &in_torque) {
	return body->set_constant_torque(in_torque);
}

bool JoltPhysicsDirectBodyState3D::is_sleeping() const {
	return body->is_sleeping();
}

void JoltPhysicsDirectBodyState3D::set_sleep_state(bool in_enabled) {
	body->set_is_sleeping(in_enabled);
}

void JoltPhysicsDirectBodyState3D::set_collision_layer(uint32_t in_layer) {
	body->set_collision_layer(in_layer);
}

uint32_t JoltPhysicsDirectBodyState3D::get_collision_layer() const {
	return body->get_collision_layer();
}

void JoltPhysicsDirectBodyState3D::set_collision_mask(uint32_t in_mask_arg) {
	body->set_collision_mask(in_mask_arg);
}

uint32_t JoltPhysicsDirectBodyState3D::get_collision_mask() const {
	return body->get_collision_mask();
}

int JoltPhysicsDirectBodyState3D::get_contact_count() const {
	return body->get_contact_count();
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_local_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).position;
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_local_normal(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).normal;
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_impulse(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).impulse;
}

int JoltPhysicsDirectBodyState3D::get_contact_local_shape(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), 0);
	return body->get_contact(in_contact_idx).shape_index;
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_local_velocity_at_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).velocity;
}

RID JoltPhysicsDirectBodyState3D::get_contact_collider(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), RID());
	return body->get_contact(in_contact_idx).collider_rid;
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_collider_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).collider_position;
}

ObjectID JoltPhysicsDirectBodyState3D::get_contact_collider_id(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), ObjectID());
	return body->get_contact(in_contact_idx).collider_id;
}

Object *JoltPhysicsDirectBodyState3D::get_contact_collider_object(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), nullptr);
	return ObjectRegistry::get_instance(body->get_contact(in_contact_idx).collider_id);
}

int JoltPhysicsDirectBodyState3D::get_contact_collider_shape(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), 0);
	return body->get_contact(in_contact_idx).collider_shape_index;
}

Vector3 JoltPhysicsDirectBodyState3D::get_contact_collider_velocity_at_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, (int)body->get_contact_count(), Vector3());
	return body->get_contact(in_contact_idx).collider_velocity;
}

real_t JoltPhysicsDirectBodyState3D::get_step() const {
	return (real_t)body->get_space()->get_last_step();
}

void JoltPhysicsDirectBodyState3D::integrate_forces() {
	const float step = (float)get_step();

	Vector3 linear_velocity = get_linear_velocity();
	Vector3 angular_velocity = get_angular_velocity();

	linear_velocity *= MAX(1.0f - (float)get_total_linear_damp() * step, 0.0f);
	angular_velocity *= MAX(1.0f - (float)get_total_angular_damp() * step, 0.0f);

	linear_velocity += get_total_gravity() * step;

	set_linear_velocity(linear_velocity);
	set_angular_velocity(angular_velocity);
}

RequiredResult<PhysicsDirectSpaceState3D> JoltPhysicsDirectBodyState3D::get_space_state() {
	return body->get_space()->get_direct_state();
}
