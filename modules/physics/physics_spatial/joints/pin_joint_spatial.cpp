/**************************************************************************/
/*  pin_joint_spatial.cpp                                                      */

#include "pin_joint_spatial.h"

OrblitPinJoint3D::OrblitPinJoint3D(OrblitBody3D *in_body_a, const Vector3 &in_pos_a, OrblitBody3D *in_body_b, const Vector3 &in_pos_b) :
		OrblitJoint3D(in_body_a, in_body_b, Transform3D(Basis(), in_pos_a), Transform3D(Basis(), in_pos_b)) {}

void OrblitPinJoint3D::warm_start(Bodies &out_bodies) {
	_push_point(_pose(out_bodies), held, out_bodies);
}

void OrblitPinJoint3D::solve_substep(Bodies &out_bodies, const Step &in_step_arg) {
	const real_t clamp = params[PS3DE::PIN_JOINT_IMPULSE_CLAMP];
	_solve_point(_begin(out_bodies, in_step_arg), held, clamp > 0.0 ? clamp : FLT_MAX);
}

void OrblitPinJoint3D::set_param(PS3DE::PinJointParam in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PARAM_COUNT);
	params[in_param] = in_value;
}

real_t OrblitPinJoint3D::get_param(PS3DE::PinJointParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PARAM_COUNT, 0.0);
	return params[in_param];
}
