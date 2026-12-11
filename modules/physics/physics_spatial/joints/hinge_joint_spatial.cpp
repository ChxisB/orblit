/**************************************************************************/
/*  hinge_joint_spatial.cpp                                                    */

#include "hinge_joint_spatial.h"

namespace {

constexpr uint32_t HINGE_AXIS = 2;

// The frame of body A for a hinge about in_axis. With no frame given, the zero angle is the body's own X axis, or its
// Z axis when the hinge runs along X.
Transform3D _frame_about(const OrblitBody3D *in_body, const Vector3 &in_pivot, const Vector3 &in_axis, Vector3 &out_reference) {
	const Basis &basis = in_body->get_transform().basis;
	Vector3 reference = basis.get_column(0);
	Vector3 side;
	const real_t projection = in_axis.dot(reference);
	if (projection >= 1.0 - CMP_EPSILON) {
		reference = -basis.get_column(2);
		side = basis.get_column(1);
	} else if (projection <= -1.0 + CMP_EPSILON) {
		reference = basis.get_column(2);
		side = basis.get_column(1);
	} else {
		side = in_axis.cross(reference);
		reference = side.cross(in_axis);
	}
	out_reference = reference;
	return Transform3D(Basis(reference, side, in_axis), in_pivot);
}

} // namespace

OrblitHingeJoint3D::OrblitHingeJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b) :
		OrblitJoint3D(in_body_a, in_body_b, in_frame_a, in_frame_b) {}

OrblitHingeJoint3D::OrblitHingeJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Vector3 &in_pivot_a, const Vector3 &in_pivot_b, const Vector3 &in_axis_a, const Vector3 &in_axis_b) :
		OrblitJoint3D(in_body_a, in_body_b, Transform3D(), Transform3D()) {
	Vector3 reference_a;
	frames[0] = _frame_about(in_body_a, in_pivot_a, in_axis_a, reference_a);
	const Vector3 reference_b = Quaternion(in_axis_a, in_axis_b).xform(reference_a);
	frames[1] = Transform3D(Basis(reference_b, in_axis_b.cross(reference_b), in_axis_b), in_pivot_b);
}

bool OrblitHingeJoint3D::_has_limit() const {
	return flags[PS3DE::HINGE_JOINT_FLAG_USE_LIMIT] && params[PS3DE::HINGE_JOINT_LIMIT_LOWER] <= params[PS3DE::HINGE_JOINT_LIMIT_UPPER];
}

OrblitJoint3D::Row OrblitHingeJoint3D::_axis_row(const Pose &in_pose) const {
	return _turn_row(_axis_of(in_pose.frame[0], HINGE_AXIS));
}

void OrblitHingeJoint3D::_solve_limit(const Solve &in_solve, const Row &in_axis) {
	// The scene's angle is the opposite of the right-handed twist, so its upper limit is the floor of the twist.
	const real_t twist = _twist_of(in_solve.pose.relative, HINGE_AXIS);
	const real_t lower = params[PS3DE::HINGE_JOINT_LIMIT_LOWER];
	const real_t upper = params[PS3DE::HINGE_JOINT_LIMIT_UPPER];
	_solve_row(in_solve, in_axis, _stop_aim(in_solve.step, twist + upper), held_lower);
	_solve_row(in_solve, _reversed(in_axis), _stop_aim(in_solve.step, -lower - twist), held_upper);
}

void OrblitHingeJoint3D::warm_start(Bodies &out_bodies) {
	const Pose pose = _pose(out_bodies);
	_push_point(pose, held_point, out_bodies);
	_warm_collinear(pose, HINGE_AXIS, held_tilt, out_bodies);
	_push(_axis_row(pose), held_motor + held_lower - held_upper, out_bodies);
}

void OrblitHingeJoint3D::solve_substep(Bodies &out_bodies, const Step &in_step_arg) {
	const Solve solve = _begin(out_bodies, in_step_arg);
	const Row axis = _axis_row(solve.pose);
	if (flags[PS3DE::HINGE_JOINT_FLAG_ENABLE_MOTOR]) {
		const real_t most = params[PS3DE::HINGE_JOINT_MOTOR_MAX_IMPULSE];
		Aim aim;
		aim.speed = -params[PS3DE::HINGE_JOINT_MOTOR_TARGET_VELOCITY];
		aim.min_held = -most;
		aim.max_held = most;
		_solve_row(solve, axis, aim, held_motor);
	}
	if (_has_limit()) {
		_solve_limit(solve, axis);
	}
	_solve_collinear(solve, HINGE_AXIS, held_tilt);
	_solve_point(solve, held_point);
}

void OrblitHingeJoint3D::set_param(PS3DE::HingeJointParam in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PS3DE::HINGE_JOINT_MAX);
	params[in_param] = in_value;
}

real_t OrblitHingeJoint3D::get_param(PS3DE::HingeJointParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PS3DE::HINGE_JOINT_MAX, 0.0);
	return params[in_param];
}

void OrblitHingeJoint3D::set_flag(PS3DE::HingeJointFlag p_flag, bool in_value) {
	RETURN_IF_BAD_INDEX(p_flag, PS3DE::HINGE_JOINT_FLAG_MAX);
	flags[p_flag] = in_value;
}

bool OrblitHingeJoint3D::get_flag(PS3DE::HingeJointFlag p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, PS3DE::HINGE_JOINT_FLAG_MAX, false);
	return flags[p_flag];
}
