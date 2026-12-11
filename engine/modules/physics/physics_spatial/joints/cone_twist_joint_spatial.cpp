/**************************************************************************/
/*  cone_twist_joint_spatial.cpp                                               */

#include "cone_twist_joint_spatial.h"

namespace {

constexpr uint32_t CONE_AXIS = 0;
constexpr real_t DEGENERATE = 1e-6;

real_t _swing_of(const Quaternion &p_relative) {
	const real_t across = Math::sqrt(p_relative.y * p_relative.y + p_relative.z * p_relative.z);
	const real_t along = Math::sqrt(p_relative.x * p_relative.x + p_relative.w * p_relative.w);
	return 2.0 * Math::atan2(across, along);
}

} // namespace

OrblitConeTwistJoint3D::OrblitConeTwistJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b) :
		OrblitJoint3D(p_body_a, p_body_b, p_frame_a, p_frame_b) {}

bool OrblitConeTwistJoint3D::_swing_axis(const Pose &p_pose, Vector3 &r_axis) const {
	const Vector3 across = _axis_of(p_pose.frame[0], CONE_AXIS).cross(_axis_of(p_pose.frame[1], CONE_AXIS));
	const real_t length = across.length();
	if (length < DEGENERATE) {
		return false;
	}
	r_axis = across / length;
	return true;
}

OrblitJoint3D::Row OrblitConeTwistJoint3D::_twist_row(const Pose &p_pose) const {
	const Vector3 cone = _axis_of(p_pose.frame[0], CONE_AXIS);
	Vector3 swing;
	if (!_swing_axis(p_pose, swing)) {
		return _turn_row(cone);
	}
	// A twist about body B's own axis turns the frames about the cone axis, and about the axis that swings it, at
	// the rate the swing sets.
	const Quaternion &relative = p_pose.relative;
	const real_t across = relative.y * relative.y + relative.z * relative.z;
	const real_t along = relative.x * relative.x + relative.w * relative.w;
	const real_t tan_half = Math::sqrt(across / MAX(along, DEGENERATE));
	return _turn_row(cone + tan_half * swing.cross(cone));
}

void OrblitConeTwistJoint3D::_solve_swing(const Solve &p_solve) {
	const real_t span = params[PS3DE::CONE_TWIST_JOINT_SWING_SPAN];
	Vector3 axis;
	if (span >= Math::PI || !_swing_axis(p_solve.pose, axis)) {
		return;
	}
	// Body B swings about the axis, so the stop pushes it back along the opposite one.
	_solve_row(p_solve, _turn_row(-axis), _stop_aim(p_solve.step, span - _swing_of(p_solve.pose.relative)), held_swing);
}

void OrblitConeTwistJoint3D::_solve_twist(const Solve &p_solve) {
	const real_t span = params[PS3DE::CONE_TWIST_JOINT_TWIST_SPAN];
	if (span >= Math::PI) {
		return;
	}
	const Row row = _twist_row(p_solve.pose);
	const real_t twist = _twist_of(p_solve.pose.relative, CONE_AXIS);
	_solve_row(p_solve, row, _stop_aim(p_solve.step, twist + span), held_twist_lower);
	_solve_row(p_solve, _reversed(row), _stop_aim(p_solve.step, span - twist), held_twist_upper);
}

void OrblitConeTwistJoint3D::warm_start(Bodies &r_bodies) {
	const Pose pose = _pose(r_bodies);
	_push_point(pose, held_point, r_bodies);
	_push(_twist_row(pose), held_twist_lower - held_twist_upper, r_bodies);
	Vector3 axis;
	if (_swing_axis(pose, axis)) {
		_push(_turn_row(-axis), held_swing, r_bodies);
	}
}

void OrblitConeTwistJoint3D::solve_substep(Bodies &r_bodies, const Step &p_step) {
	const Solve solve = _begin(r_bodies, p_step);
	_solve_twist(solve);
	_solve_swing(solve);
	_solve_point(solve, held_point);
}

void OrblitConeTwistJoint3D::set_param(PS3DE::ConeTwistJointParam p_param, real_t p_value) {
	ERR_FAIL_INDEX(p_param, PS3DE::CONE_TWIST_MAX);
	params[p_param] = p_value;
}

real_t OrblitConeTwistJoint3D::get_param(PS3DE::ConeTwistJointParam p_param) const {
	ERR_FAIL_INDEX_V(p_param, PS3DE::CONE_TWIST_MAX, 0.0);
	return params[p_param];
}
