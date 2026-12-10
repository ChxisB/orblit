/**************************************************************************/
/*  pin_joint_spatial.cpp                                                      */

#include "pin_joint_spatial.h"

OrblitPinJoint3D::OrblitPinJoint3D(OrblitBody3D *p_body_a, const Vector3 &p_pos_a, OrblitBody3D *p_body_b, const Vector3 &p_pos_b) :
		OrblitJoint3D(p_body_a, p_body_b, Transform3D(Basis(), p_pos_a), Transform3D(Basis(), p_pos_b)) {}

void OrblitPinJoint3D::warm_start(Bodies &r_bodies) {
	_push_point(_pose(r_bodies), held, r_bodies);
}

void OrblitPinJoint3D::solve_substep(Bodies &r_bodies, const Step &p_step) {
	const real_t clamp = params[PS3DE::PIN_JOINT_IMPULSE_CLAMP];
	_solve_point(_begin(r_bodies, p_step), held, clamp > 0.0 ? clamp : FLT_MAX);
}

void OrblitPinJoint3D::set_param(PS3DE::PinJointParam p_param, real_t p_value) {
	ERR_FAIL_INDEX(p_param, PARAM_COUNT);
	params[p_param] = p_value;
}

real_t OrblitPinJoint3D::get_param(PS3DE::PinJointParam p_param) const {
	ERR_FAIL_INDEX_V(p_param, PARAM_COUNT, 0.0);
	return params[p_param];
}
