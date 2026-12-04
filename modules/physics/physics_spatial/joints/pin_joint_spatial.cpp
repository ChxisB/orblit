/**************************************************************************/
/*  pin_joint_spatial.cpp                                                      */

/*
Adapted to Orblit from the Bullet library.
*/

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2006 Erwin Coumans  http://continuousphysics.com/Bullet/

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#include "pin_joint_spatial.h"

bool OrblitPinJoint3D::setup(real_t in_step_arg) {
	dynamic_A = (A->get_mode() > PS3DE::BODY_MODE_KINEMATIC);
	dynamic_B = (B->get_mode() > PS3DE::BODY_MODE_KINEMATIC);

	if (!dynamic_A && !dynamic_B) {
		return false;
	}

	m_appliedImpulse = real_t(0.);

	Vector3 normal(0, 0, 0);

	for (int i = 0; i < 3; i++) {
		normal[i] = 1;
		heap_new_in_place(
				&m_jac[i],
				OrblitJacobianEntry3D(
						A->get_principal_inertia_axes().transposed(),
						B->get_principal_inertia_axes().transposed(),
						A->get_transform().xform(m_pivotInA) - A->get_transform().origin - A->get_center_of_mass(),
						B->get_transform().xform(m_pivotInB) - B->get_transform().origin - B->get_center_of_mass(),
						normal,
						A->get_inv_inertia(),
						A->get_inv_mass(),
						B->get_inv_inertia(),
						B->get_inv_mass()));
		normal[i] = 0;
	}

	return true;
}

void OrblitPinJoint3D::solve(real_t in_step_arg) {
	Vector3 pivotAInW = A->get_transform().xform(m_pivotInA);
	Vector3 pivotBInW = B->get_transform().xform(m_pivotInB);

	Vector3 normal(0, 0, 0);

	//Vector3 angvelA = A->get_transform().origin.getBasis().transpose() * A->getAngularVelocity();
	//Vector3 angvelB = B->get_transform().origin.getBasis().transpose() * B->getAngularVelocity();

	for (int i = 0; i < 3; i++) {
		normal[i] = 1;
		real_t jacDiagABInv = real_t(1.) / m_jac[i].getDiagonal();

		Vector3 rel_pos1 = pivotAInW - A->get_transform().origin;
		Vector3 rel_pos2 = pivotBInW - B->get_transform().origin;
		//this jacobian entry could be reused for all iterations

		Vector3 vel1 = A->get_velocity_in_local_point(rel_pos1);
		Vector3 vel2 = B->get_velocity_in_local_point(rel_pos2);
		Vector3 vel = vel1 - vel2;

		real_t rel_vel;
		rel_vel = normal.dot(vel);

		/*
		//velocity error (first order error)
		real_t rel_vel = m_jac[i].getRelativeVelocity(A->getLinearVelocity(),angvelA,
														B->getLinearVelocity(),angvelB);
	*/

		//positional error (zeroth order error)
		real_t depth = -(pivotAInW - pivotBInW).dot(normal); //this is the error projected on the normal

		real_t impulse = depth * m_tau / in_step_arg * jacDiagABInv - m_damping * rel_vel * jacDiagABInv;

		real_t impulseClamp = m_impulseClamp;
		if (impulseClamp > 0) {
			if (impulse < -impulseClamp) {
				impulse = -impulseClamp;
			}
			if (impulse > impulseClamp) {
				impulse = impulseClamp;
			}
		}

		m_appliedImpulse += impulse;
		Vector3 impulse_vector = normal * impulse;
		if (dynamic_A) {
			A->apply_impulse(impulse_vector, pivotAInW - A->get_transform().origin);
		}
		if (dynamic_B) {
			B->apply_impulse(-impulse_vector, pivotBInW - B->get_transform().origin);
		}

		normal[i] = 0;
	}
}

void OrblitPinJoint3D::set_param(PS3DE::PinJointParam in_param, real_t in_value) {
	switch (in_param) {
		case PS3DE::PIN_JOINT_BIAS:
			m_tau = in_value;
			break;
		case PS3DE::PIN_JOINT_DAMPING:
			m_damping = in_value;
			break;
		case PS3DE::PIN_JOINT_IMPULSE_CLAMP:
			m_impulseClamp = in_value;
			break;
	}
}

real_t OrblitPinJoint3D::get_param(PS3DE::PinJointParam in_param) const {
	switch (in_param) {
		case PS3DE::PIN_JOINT_BIAS:
			return m_tau;
		case PS3DE::PIN_JOINT_DAMPING:
			return m_damping;
		case PS3DE::PIN_JOINT_IMPULSE_CLAMP:
			return m_impulseClamp;
	}

	return 0;
}

OrblitPinJoint3D::OrblitPinJoint3D(OrblitBody3D *in_body_a, const Vector3 &in_pos_a, OrblitBody3D *in_body_b, const Vector3 &in_pos_b) :
		OrblitJoint3D(_arr, 2) {
	A = in_body_a;
	B = in_body_b;
	m_pivotInA = in_pos_a;
	m_pivotInB = in_pos_b;

	A->add_constraint(this, 0);
	B->add_constraint(this, 1);
}

OrblitPinJoint3D::~OrblitPinJoint3D() {
}
