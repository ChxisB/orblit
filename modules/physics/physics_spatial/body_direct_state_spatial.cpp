/**************************************************************************/
/*  body_direct_state_spatial.cpp                                              */

#include "body_direct_state_spatial.h"

#include "body_spatial.h"
#include "space_spatial.h"

Vector3 OrblitPhysicsDirectBodyState3D::get_total_gravity() const {
	return body->gravity;
}

real_t OrblitPhysicsDirectBodyState3D::get_total_angular_damp() const {
	return body->total_angular_damp;
}

real_t OrblitPhysicsDirectBodyState3D::get_total_linear_damp() const {
	return body->total_linear_damp;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_center_of_mass() const {
	return body->get_center_of_mass();
}

Vector3 OrblitPhysicsDirectBodyState3D::get_center_of_mass_local() const {
	return body->get_center_of_mass_local();
}

Basis OrblitPhysicsDirectBodyState3D::get_principal_inertia_axes() const {
	return body->get_principal_inertia_axes();
}

real_t OrblitPhysicsDirectBodyState3D::get_inverse_mass() const {
	return body->get_inv_mass();
}

Vector3 OrblitPhysicsDirectBodyState3D::get_inverse_inertia() const {
	return body->get_inv_inertia();
}

Basis OrblitPhysicsDirectBodyState3D::get_inverse_inertia_tensor() const {
	return body->get_inv_inertia_tensor();
}

void OrblitPhysicsDirectBodyState3D::set_linear_velocity(const Vector3 &in_velocity) {
	body->wakeup();
	body->set_linear_velocity(in_velocity);
}

Vector3 OrblitPhysicsDirectBodyState3D::get_linear_velocity() const {
	return body->get_linear_velocity();
}

void OrblitPhysicsDirectBodyState3D::set_angular_velocity(const Vector3 &in_velocity) {
	body->wakeup();
	body->set_angular_velocity(in_velocity);
}

Vector3 OrblitPhysicsDirectBodyState3D::get_angular_velocity() const {
	return body->get_angular_velocity();
}

void OrblitPhysicsDirectBodyState3D::set_transform(const Transform3D &in_transform) {
	body->set_state(PS3DE::BODY_STATE_TRANSFORM, in_transform);
}

Transform3D OrblitPhysicsDirectBodyState3D::get_transform() const {
	return body->get_transform();
}

Vector3 OrblitPhysicsDirectBodyState3D::get_velocity_at_local_position(const Vector3 &in_position) const {
	return body->get_velocity_in_local_point(in_position);
}

void OrblitPhysicsDirectBodyState3D::apply_central_impulse(const Vector3 &in_impulse) {
	body->wakeup();
	body->apply_central_impulse(in_impulse);
}

void OrblitPhysicsDirectBodyState3D::apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position) {
	body->wakeup();
	body->apply_impulse(in_impulse, in_position);
}

void OrblitPhysicsDirectBodyState3D::apply_torque_impulse(const Vector3 &in_impulse) {
	body->wakeup();
	body->apply_torque_impulse(in_impulse);
}

void OrblitPhysicsDirectBodyState3D::apply_central_force(const Vector3 &in_force) {
	body->wakeup();
	body->apply_central_force(in_force);
}

void OrblitPhysicsDirectBodyState3D::apply_force(const Vector3 &in_force, const Vector3 &in_position) {
	body->wakeup();
	body->apply_force(in_force, in_position);
}

void OrblitPhysicsDirectBodyState3D::apply_torque(const Vector3 &in_torque) {
	body->wakeup();
	body->apply_torque(in_torque);
}

void OrblitPhysicsDirectBodyState3D::add_constant_central_force(const Vector3 &in_force) {
	body->wakeup();
	body->add_constant_central_force(in_force);
}

void OrblitPhysicsDirectBodyState3D::add_constant_force(const Vector3 &in_force, const Vector3 &in_position) {
	body->wakeup();
	body->add_constant_force(in_force, in_position);
}

void OrblitPhysicsDirectBodyState3D::add_constant_torque(const Vector3 &in_torque) {
	body->wakeup();
	body->add_constant_torque(in_torque);
}

void OrblitPhysicsDirectBodyState3D::set_constant_force(const Vector3 &in_force) {
	if (!in_force.is_zero_approx()) {
		body->wakeup();
	}
	body->set_constant_force(in_force);
}

Vector3 OrblitPhysicsDirectBodyState3D::get_constant_force() const {
	return body->get_constant_force();
}

void OrblitPhysicsDirectBodyState3D::set_constant_torque(const Vector3 &in_torque) {
	if (!in_torque.is_zero_approx()) {
		body->wakeup();
	}
	body->set_constant_torque(in_torque);
}

Vector3 OrblitPhysicsDirectBodyState3D::get_constant_torque() const {
	return body->get_constant_torque();
}

void OrblitPhysicsDirectBodyState3D::set_sleep_state(bool in_sleep) {
	body->set_active(!in_sleep);
}

bool OrblitPhysicsDirectBodyState3D::is_sleeping() const {
	return !body->is_active();
}

void OrblitPhysicsDirectBodyState3D::set_collision_layer(uint32_t in_layer) {
	body->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsDirectBodyState3D::get_collision_layer() const {
	return body->get_collision_layer();
}

void OrblitPhysicsDirectBodyState3D::set_collision_mask(uint32_t in_mask_arg) {
	body->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsDirectBodyState3D::get_collision_mask() const {
	return body->get_collision_mask();
}

int OrblitPhysicsDirectBodyState3D::get_contact_count() const {
	return body->contact_count;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_local_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].local_pos;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_local_normal(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].local_normal;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_impulse(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].impulse;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_local_velocity_at_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].local_velocity_at_pos;
}

int OrblitPhysicsDirectBodyState3D::get_contact_local_shape(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, -1);
	return body->contacts[in_contact_idx].local_shape;
}

RID OrblitPhysicsDirectBodyState3D::get_contact_collider(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, RID());
	return body->contacts[in_contact_idx].collider;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_collider_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].collider_pos;
}

ObjectID OrblitPhysicsDirectBodyState3D::get_contact_collider_id(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, ObjectID());
	return body->contacts[in_contact_idx].collider_instance_id;
}

int OrblitPhysicsDirectBodyState3D::get_contact_collider_shape(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, 0);
	return body->contacts[in_contact_idx].collider_shape;
}

Vector3 OrblitPhysicsDirectBodyState3D::get_contact_collider_velocity_at_position(int in_contact_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_contact_idx, body->contact_count, Vector3());
	return body->contacts[in_contact_idx].collider_velocity_at_pos;
}

RequiredResult<PhysicsDirectSpaceState3D> OrblitPhysicsDirectBodyState3D::get_space_state() {
	return body->get_space()->get_direct_state();
}

real_t OrblitPhysicsDirectBodyState3D::get_step() const {
	return body->get_space()->get_last_step();
}
