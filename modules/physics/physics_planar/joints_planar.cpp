/**************************************************************************/
/*  joints_planar.cpp                                                         */

#include "joints_planar.h"

#include "space_planar.h"

//based on chipmunk joint constraints

/* Copyright (c) 2007 Scott Lembcke
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

void OrblitJoint2D::copy_settings_from(OrblitJoint2D *in_joint) {
	set_self(in_joint->get_self());
	set_max_force(in_joint->get_max_force());
	set_bias(in_joint->get_bias());
	set_max_bias(in_joint->get_max_bias());
	disable_collisions_between_bodies(in_joint->is_disabled_collisions_between_bodies());
}

real_t OrblitJoint2D::_get_correction_bias(const OrblitSpace2D *in_space) const {
	return bias == 0 ? in_space->get_constraint_bias() : bias;
}

OrblitTwoBodyJoint2D::OrblitTwoBodyJoint2D(OrblitBody2D *in_body_a, OrblitBody2D *in_body_b) :
		OrblitJoint2D(_arr, in_body_b ? 2 : 1) {
	A = in_body_a;
	B = in_body_b;
	A->add_constraint(this, 0);
	if (B) {
		B->add_constraint(this, 1);
	}
}

void OrblitTwoBodyJoint2D::_find_dynamic_bodies() {
	dynamic_A = A->get_mode() > PS2DE::BODY_MODE_KINEMATIC;
	// A pin to the world has no second body.
	dynamic_B = B && B->get_mode() > PS2DE::BODY_MODE_KINEMATIC;
}

static Vector2 anchor_velocity(const OrblitBody2D *in_body, const Vector2 &in_arm) {
	return in_body->get_linear_velocity() - (in_arm - in_body->get_center_of_mass()).orthogonal() * in_body->get_angular_velocity();
}

Vector2 OrblitTwoBodyJoint2D::_get_relative_velocity() const {
	const Vector2 velocity_a = anchor_velocity(A, rA);
	if (!B) {
		return -velocity_a;
	}
	return anchor_velocity(B, rB) - velocity_a;
}

void OrblitTwoBodyJoint2D::_apply_impulses(const Vector2 &in_impulse) {
	if (dynamic_A) {
		A->apply_impulse(-in_impulse, rA);
	}
	if (dynamic_B) {
		B->apply_impulse(in_impulse, rB);
	}
}

// How one body's inertia resists an impulse at the arm, as a 2x2 basis.
static Transform2D pin_inertia_tensor(const OrblitBody2D *in_body, const Vector2 &in_arm) {
	const Vector2 arm = in_arm - in_body->get_center_of_mass();
	const real_t inv_inertia = in_body->get_inv_inertia();
	const real_t across = -inv_inertia * arm.x * arm.y;
	return Transform2D(inv_inertia * arm.y * arm.y, across, across, inv_inertia * arm.x * arm.x, 0, 0);
}

static void add_basis(const Transform2D &in_added, Transform2D &r_total) {
	r_total[0] += in_added[0];
	r_total[1] += in_added[1];
}

void OrblitPinJoint2D::_compute_impulse_matrix() {
	const real_t inv_mass_b = B ? B->get_inv_mass() : 0.0;
	const real_t inv_mass = A->get_inv_mass() + inv_mass_b;

	Transform2D k(inv_mass, 0.0f, 0.0f, inv_mass, 0.0f, 0.0f);
	add_basis(pin_inertia_tensor(A, rA), k);
	if (B) {
		add_basis(pin_inertia_tensor(B, rB), k);
	}
	k[0].x += softness;
	k[1].y += softness;

	M = k.affine_inverse();
}

bool OrblitPinJoint2D::setup(real_t in_step_arg) {
	_find_dynamic_bodies();
	if (!dynamic_A && !dynamic_B) {
		return false;
	}

	OrblitSpace2D *space = A->get_space();
	RETURN_VALUE_IF_NULL(space, false);

	// A pin to the world keeps its second anchor in world space.
	rA = A->get_transform().basis_xform(anchor_A);
	rB = B ? B->get_transform().basis_xform(anchor_B) : anchor_B;

	_compute_impulse_matrix();

	const Vector2 world_a = rA + A->get_transform().get_origin();
	const Vector2 world_b = B ? rB + B->get_transform().get_origin() : rB;
	bias = (world_b - world_a) * -_get_correction_bias(space) * (1.0 / in_step_arg);

	jn_max = get_max_force() * in_step_arg;

	return true;
}

// How far B has turned about A beyond whichever limit it has broken.
real_t OrblitPinJoint2D::_get_angle_past_limit() const {
	const Vector2 offset = B->get_transform().get_origin() - A->get_transform().get_origin();
	const real_t angle = offset.rotated(-initial_angle).angle();
	if (angle > angular_limit_upper) {
		return angle - angular_limit_upper;
	}
	if (angle < angular_limit_lower) {
		return angle - angular_limit_lower;
	}
	return 0.0;
}

// Angle limits joint pre_solve step taken from https://github.com/slembcke/Chipmunk2D/blob/d0239ef4599b3688a5a336373f7d0a68426414ba/src/cpRotaryLimitJoint.c
void OrblitPinJoint2D::_prepare_limit(real_t in_step_arg) {
	const real_t past_limit = _get_angle_past_limit();
	const real_t error_bias = Math::pow(1.0 - 0.15, 60.0);
	bias_velocity = -CLAMP((-1.0 - Math::pow(error_bias, in_step_arg)) * past_limit / in_step_arg, -get_max_bias(), get_max_bias());
	// With no bias velocity the joint is not at a limit.
	is_joint_at_limit = !(bias_velocity >= -CMP_EPSILON && bias_velocity <= CMP_EPSILON);
	if (!is_joint_at_limit) {
		j_acc = 0;
	}
}

bool OrblitPinJoint2D::pre_solve(real_t in_step_arg) {
	// The impulse built up so far is applied again to start from.
	_apply_impulses(P);

	real_t inv_inertia_sum = A->get_inv_inertia();
	if (B) {
		inv_inertia_sum += B->get_inv_inertia();
	}
	i_sum = 1.0 / inv_inertia_sum;

	if (angular_limit_enabled && B) {
		_prepare_limit(in_step_arg);
	} else {
		bias_velocity = 0.0;
	}

	return true;
}

// A broken limit may only push back towards the inside.
real_t OrblitPinJoint2D::_clamp_rotation_impulse(real_t in_impulse) const {
	if (!angular_limit_enabled || !is_joint_at_limit) {
		return CLAMP(in_impulse, -jn_max, jn_max);
	}
	if (bias_velocity < 0.0) {
		return CLAMP(in_impulse, 0.0, jn_max);
	}
	return CLAMP(in_impulse, -jn_max, 0.0);
}

// Angle limits joint solve step taken from https://github.com/slembcke/Chipmunk2D/blob/d0239ef4599b3688a5a336373f7d0a68426414ba/src/cpRotaryLimitJoint.c
void OrblitPinJoint2D::_solve_rotation() {
	real_t turn_speed = B->get_angular_velocity() - A->get_angular_velocity();
	// Motor solve part taken from https://github.com/slembcke/Chipmunk2D/blob/d0239ef4599b3688a5a336373f7d0a68426414ba/src/cpSimpleMotor.c
	if (motor_enabled) {
		turn_speed -= motor_target_velocity;
	}

	const real_t wanted = -(bias_velocity + turn_speed) * i_sum;
	const real_t before = j_acc;
	j_acc = _clamp_rotation_impulse(before + wanted);
	const real_t added = j_acc - before;

	A->apply_torque_impulse(-added * A->get_inv_inertia());
	B->apply_torque_impulse(added * B->get_inv_inertia());
}

void OrblitPinJoint2D::solve(real_t in_step_arg) {
	// Read before the motor and limits turn the bodies.
	const Vector2 relative = _get_relative_velocity();
	if ((angular_limit_enabled || motor_enabled) && B) {
		_solve_rotation();
	}

	const Vector2 impulse = M.basis_xform(bias - relative - Vector2(softness, softness) * P);
	_apply_impulses(impulse);
	P += impulse;
}

void OrblitPinJoint2D::set_param(PS2DE::PinJointParam in_param, real_t in_value) {
	switch (in_param) {
		case PS2DE::PIN_JOINT_SOFTNESS: {
			softness = in_value;
		} break;
		case PS2DE::PIN_JOINT_LIMIT_UPPER: {
			angular_limit_upper = in_value;
		} break;
		case PS2DE::PIN_JOINT_LIMIT_LOWER: {
			angular_limit_lower = in_value;
		} break;
		case PS2DE::PIN_JOINT_MOTOR_TARGET_VELOCITY: {
			motor_target_velocity = in_value;
		} break;
	}
}

real_t OrblitPinJoint2D::get_param(PS2DE::PinJointParam in_param) const {
	switch (in_param) {
		case PS2DE::PIN_JOINT_SOFTNESS: {
			return softness;
		}
		case PS2DE::PIN_JOINT_LIMIT_UPPER: {
			return angular_limit_upper;
		}
		case PS2DE::PIN_JOINT_LIMIT_LOWER: {
			return angular_limit_lower;
		}
		case PS2DE::PIN_JOINT_MOTOR_TARGET_VELOCITY: {
			return motor_target_velocity;
		}
	}
	RETURN_VALUE_AFTER_ERROR(0);
}

void OrblitPinJoint2D::set_flag(PS2DE::PinJointFlag p_flag, bool in_enabled) {
	switch (p_flag) {
		case PS2DE::PIN_JOINT_FLAG_ANGULAR_LIMIT_ENABLED: {
			angular_limit_enabled = in_enabled;
		} break;
		case PS2DE::PIN_JOINT_FLAG_MOTOR_ENABLED: {
			motor_enabled = in_enabled;
		} break;
	}
}

bool OrblitPinJoint2D::get_flag(PS2DE::PinJointFlag p_flag) const {
	switch (p_flag) {
		case PS2DE::PIN_JOINT_FLAG_ANGULAR_LIMIT_ENABLED: {
			return angular_limit_enabled;
		}
		case PS2DE::PIN_JOINT_FLAG_MOTOR_ENABLED: {
			return motor_enabled;
		}
	}
	RETURN_VALUE_AFTER_ERROR(false);
}

OrblitPinJoint2D::OrblitPinJoint2D(const Vector2 &in_pos_arg, OrblitBody2D *in_body_a, OrblitBody2D *in_body_b) :
		OrblitTwoBodyJoint2D(in_body_a, in_body_b) {
	anchor_A = A->get_inv_transform().xform(in_pos_arg);
	anchor_B = B ? B->get_inv_transform().xform(in_pos_arg) : in_pos_arg;
	if (B) {
		initial_angle = A->get_transform().get_origin().angle_to_point(B->get_transform().get_origin());
	}
}

// The anchor on A is the point of the groove level with the anchor on B, or
// the end of the groove once B is past it.
void OrblitGrooveJoint2D::_place_anchors() {
	const Vector2 start = A->get_transform().xform(A_groove_1);
	const Vector2 end = A->get_transform().xform(A_groove_2);
	const Vector2 normal = -(end - start).orthogonal().normalized();

	xf_normal = normal;
	rB = B->get_transform().basis_xform(B_anchor);

	const real_t along = (B->get_transform().get_origin() + rB).cross(normal);
	if (along <= start.cross(normal)) {
		clamp = 1.0f;
		rA = start - A->get_transform().get_origin();
	} else if (along >= end.cross(normal)) {
		clamp = -1.0f;
		rA = end - A->get_transform().get_origin();
	} else {
		clamp = 0.0f;
		rA = ((-normal.orthogonal() * -along) + normal * start.dot(normal)) - A->get_transform().get_origin();
	}
}

// Adds one body's share to the two rows of the mass matrix.
static void add_groove_mass(const OrblitBody2D *in_body, Vector2 in_arm, Vector2 (&r_rows)[2]) {
	in_arm -= in_body->get_center_of_mass();
	const real_t inv_inertia = in_body->get_inv_inertia();
	const real_t xsq = in_arm.x * in_arm.x * inv_inertia;
	const real_t ysq = in_arm.y * in_arm.y * inv_inertia;
	const real_t nxy = -in_arm.x * in_arm.y * inv_inertia;
	r_rows[0].x += ysq;
	r_rows[0].y += nxy;
	r_rows[1].x += nxy;
	r_rows[1].y += xsq;
}

// The rows of the inverted mass matrix, kept as they are when it has none.
void OrblitGrooveJoint2D::_compute_impulse_rows() {
	const real_t inv_mass = A->get_inv_mass() + B->get_inv_mass();
	Vector2 rows[2] = { Vector2(inv_mass, 0.0f), Vector2(0.0f, inv_mass) };
	add_groove_mass(A, rA, rows);
	add_groove_mass(B, rB, rows);

	const real_t determinant = rows[0].x * rows[1].y - rows[0].y * rows[1].x;
	RETURN_IF(determinant == 0.0);

	const real_t det_inv = 1.0f / determinant;
	k1 = Vector2(rows[1].y * det_inv, -rows[0].y * det_inv);
	k2 = Vector2(-rows[1].x * det_inv, rows[0].x * det_inv);
}

bool OrblitGrooveJoint2D::setup(real_t in_step_arg) {
	_find_dynamic_bodies();
	if (!dynamic_A && !dynamic_B) {
		return false;
	}

	OrblitSpace2D *space = A->get_space();
	RETURN_VALUE_IF_NULL(space, false);

	_place_anchors();
	_compute_impulse_rows();
	jn_max = get_max_force() * in_step_arg;

	const Vector2 delta = (B->get_transform().get_origin() + rB) - (A->get_transform().get_origin() + rA);
	gbias = (delta * -_get_correction_bias(space) * (1.0 / in_step_arg)).limit_length(get_max_bias());

	return true;
}

bool OrblitGrooveJoint2D::pre_solve(real_t in_step_arg) {
	_apply_impulses(jn_acc);
	return true;
}

void OrblitGrooveJoint2D::solve(real_t in_step_arg) {
	const Vector2 error = gbias - _get_relative_velocity();
	const Vector2 before = jn_acc;
	Vector2 total = Vector2(error.dot(k1), error.dot(k2));
	total += before;

	// Past an end the groove also pushes along itself, back towards the middle.
	jn_acc = (((clamp * total.cross(xf_normal)) > 0) ? total : total.project(xf_normal)).limit_length(jn_max);

	_apply_impulses(jn_acc - before);
}

OrblitGrooveJoint2D::OrblitGrooveJoint2D(const Vector2 &in_a_groove1, const Vector2 &in_a_groove2, const Vector2 &in_b_anchor, OrblitBody2D *in_body_a, OrblitBody2D *in_body_b) :
		OrblitTwoBodyJoint2D(in_body_a, in_body_b) {
	A_groove_1 = A->get_inv_transform().xform(in_a_groove1);
	A_groove_2 = A->get_inv_transform().xform(in_a_groove2);
	B_anchor = B->get_inv_transform().xform(in_b_anchor);
}

// Adds how readily one body gives way to an impulse along the normal.
static void add_inverse_mass(const OrblitBody2D *in_body, const Vector2 &in_arm, const Vector2 &in_normal, real_t &r_total) {
	r_total += in_body->get_inv_mass();
	const real_t turning = (in_arm - in_body->get_center_of_mass()).cross(in_normal);
	r_total += in_body->get_inv_inertia() * turning * turning;
}

bool OrblitDampedSpringJoint2D::setup(real_t in_step_arg) {
	_find_dynamic_bodies();
	if (!dynamic_A && !dynamic_B) {
		return false;
	}

	rA = A->get_transform().basis_xform(anchor_A);
	rB = B->get_transform().basis_xform(anchor_B);

	const Vector2 delta = (B->get_transform().get_origin() + rB) - (A->get_transform().get_origin() + rA);
	const real_t length = delta.length();
	n = length ? delta / length : Vector2();

	real_t inv_mass = 0.0;
	add_inverse_mass(A, rA, n, inv_mass);
	add_inverse_mass(B, rB, n, inv_mass);
	n_mass = 1.0f / inv_mass;

	target_vrn = 0.0f;
	v_coef = 1.0f - Math::exp(-damping * (in_step_arg)*inv_mass);

	const real_t force = (rest_length - length) * stiffness;
	j = n * force * (in_step_arg);

	return true;
}

bool OrblitDampedSpringJoint2D::pre_solve(real_t in_step_arg) {
	_apply_impulses(j); // The spring's own push.
	return true;
}

void OrblitDampedSpringJoint2D::solve(real_t in_step_arg) {
	const real_t speed = _get_relative_velocity().dot(n) - target_vrn;

	// Damping takes away part of the speed, and the rest is aimed for.
	const real_t damped = -speed * v_coef;
	target_vrn = speed + damped;
	_apply_impulses(n * damped * n_mass);
}

void OrblitDampedSpringJoint2D::set_param(PS2DE::DampedSpringParam in_param, real_t in_value) {
	switch (in_param) {
		case PS2DE::DAMPED_SPRING_REST_LENGTH: {
			rest_length = in_value;
		} break;
		case PS2DE::DAMPED_SPRING_DAMPING: {
			damping = in_value;
		} break;
		case PS2DE::DAMPED_SPRING_STIFFNESS: {
			stiffness = in_value;
		} break;
	}
}

real_t OrblitDampedSpringJoint2D::get_param(PS2DE::DampedSpringParam in_param) const {
	switch (in_param) {
		case PS2DE::DAMPED_SPRING_REST_LENGTH: {
			return rest_length;
		}
		case PS2DE::DAMPED_SPRING_DAMPING: {
			return damping;
		}
		case PS2DE::DAMPED_SPRING_STIFFNESS: {
			return stiffness;
		}
	}

	RETURN_VALUE_AFTER_ERROR(0);
}

OrblitDampedSpringJoint2D::OrblitDampedSpringJoint2D(const Vector2 &in_anchor_a, const Vector2 &in_anchor_b, OrblitBody2D *in_body_a, OrblitBody2D *in_body_b) :
		OrblitTwoBodyJoint2D(in_body_a, in_body_b) {
	anchor_A = A->get_inv_transform().xform(in_anchor_a);
	anchor_B = B->get_inv_transform().xform(in_anchor_b);

	rest_length = in_anchor_a.distance_to(in_anchor_b);
}
