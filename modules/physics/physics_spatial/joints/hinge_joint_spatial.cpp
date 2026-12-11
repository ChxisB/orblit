/**************************************************************************/
/*  hinge_joint_spatial.cpp                                                    */

#include "hinge_joint_spatial.h"

namespace {

constexpr uint32_t HINGE_AXIS = 2;

// The frame of body A for a hinge about p_axis. With no frame given, the zero angle is the body's own X axis, or its
// Z axis when the hinge runs along X.
Transform3D _frame_about(const OrblitBody3D *p_body, const Vector3 &p_pivot, const Vector3 &p_axis, Vector3 &r_reference) {
	const Basis &basis = p_body->get_transform().basis;
	Vector3 reference = basis.get_column(0);
	Vector3 side;
	const real_t projection = p_axis.dot(reference);
	if (projection >= 1.0 - CMP_EPSILON) {
		reference = -basis.get_column(2);
		side = basis.get_column(1);
	} else if (projection <= -1.0 + CMP_EPSILON) {
		reference = basis.get_column(2);
		side = basis.get_column(1);
	} else {
		side = p_axis.cross(reference);
		reference = side.cross(p_axis);
	}
	r_reference = reference;
	return Transform3D(Basis(reference, side, p_axis), p_pivot);
}

} // namespace

OrblitHingeJoint3D::OrblitHingeJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b) :
		OrblitJoint3D(p_body_a, p_body_b, p_frame_a, p_frame_b) {}

OrblitHingeJoint3D::OrblitHingeJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Vector3 &p_pivot_a, const Vector3 &p_pivot_b, const Vector3 &p_axis_a, const Vector3 &p_axis_b) :
		OrblitJoint3D(p_body_a, p_body_b, Transform3D(), Transform3D()) {
	Vector3 reference_a;
	frames[0] = _frame_about(p_body_a, p_pivot_a, p_axis_a, reference_a);
	const Vector3 reference_b = Quaternion(p_axis_a, p_axis_b).xform(reference_a);
	frames[1] = Transform3D(Basis(reference_b, p_axis_b.cross(reference_b), p_axis_b), p_pivot_b);
}

bool OrblitHingeJoint3D::_has_limit() const {
	return flags[PS3DE::HINGE_JOINT_FLAG_USE_LIMIT] && params[PS3DE::HINGE_JOINT_LIMIT_LOWER] <= params[PS3DE::HINGE_JOINT_LIMIT_UPPER];
}

OrblitJoint3D::Row OrblitHingeJoint3D::_axis_row(const Pose &p_pose) const {
	return _turn_row(_axis_of(p_pose.frame[0], HINGE_AXIS));
}

void OrblitHingeJoint3D::_solve_limit(const Solve &p_solve, const Row &p_axis) {
	// The scene's angle is the opposite of the right-handed twist, so its upper limit is the floor of the twist.
	const real_t twist = _twist_of(p_solve.pose.relative, HINGE_AXIS);
	const real_t lower = params[PS3DE::HINGE_JOINT_LIMIT_LOWER];
	const real_t upper = params[PS3DE::HINGE_JOINT_LIMIT_UPPER];
	_solve_row(p_solve, p_axis, _stop_aim(p_solve.step, twist + upper), held_lower);
	_solve_row(p_solve, _reversed(p_axis), _stop_aim(p_solve.step, -lower - twist), held_upper);
}

void OrblitHingeJoint3D::warm_start(Bodies &r_bodies) {
	const Pose pose = _pose(r_bodies);
	_push_point(pose, held_point, r_bodies);
	_warm_collinear(pose, HINGE_AXIS, held_tilt, r_bodies);
	_push(_axis_row(pose), held_motor + held_lower - held_upper, r_bodies);
}

void OrblitHingeJoint3D::solve_substep(Bodies &r_bodies, const Step &p_step) {
	const Solve solve = _begin(r_bodies, p_step);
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

void OrblitHingeJoint3D::set_param(PS3DE::HingeJointParam p_param, real_t p_value) {
	ERR_FAIL_INDEX(p_param, PS3DE::HINGE_JOINT_MAX);
	params[p_param] = p_value;
}

real_t OrblitHingeJoint3D::get_param(PS3DE::HingeJointParam p_param) const {
	ERR_FAIL_INDEX_V(p_param, PS3DE::HINGE_JOINT_MAX, 0.0);
	return params[p_param];
}

void OrblitHingeJoint3D::set_flag(PS3DE::HingeJointFlag p_flag, bool p_value) {
	ERR_FAIL_INDEX(p_flag, PS3DE::HINGE_JOINT_FLAG_MAX);
	flags[p_flag] = p_value;
}

bool OrblitHingeJoint3D::get_flag(PS3DE::HingeJointFlag p_flag) const {
	ERR_FAIL_INDEX_V(p_flag, PS3DE::HINGE_JOINT_FLAG_MAX, false);
	return flags[p_flag];
}
