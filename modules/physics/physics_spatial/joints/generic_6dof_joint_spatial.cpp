/**************************************************************************/
/*  generic_6dof_joint_spatial.cpp                                             */

#include "generic_6dof_joint_spatial.h"

#include <cstring>

namespace {

// A stop this far out can never be reached. Skipping it keeps the huge default range out of the solve.
constexpr real_t UNBOUNDED = 1e29;

// In the order of the parameter enum.
constexpr real_t DEFAULT_PARAMS[PS3DE::G6DOF_JOINT_MAX] = {
	0.0, 0.0, 0.7, 0.5, 1.0, 0.0, 0.0, 0.0, 0.0, // Linear: stops, softness, restitution, damping, motor, spring.
	-1e30, 1e30, 0.5, 1.0, 0.0, 300.0, 0.5, 0.0, 0.0, 0.0, 0.0, // Angular, the same and the force limit and ERP.
	FLT_MAX, FLT_MAX // The linear force limit and the angular torque limit of the drives.
};

// In the order of the flag enum.
constexpr bool DEFAULT_FLAGS[PS3DE::G6DOF_JOINT_FLAG_MAX] = { true, false, false, false, false, false };

} // namespace

OrblitGeneric6DOFJoint3D::OrblitGeneric6DOFJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b) :
		OrblitJoint3D(p_body_a, p_body_b, p_frame_a, p_frame_b) {
	for (uint32_t axis = 0; axis < 3; axis++) {
		memcpy(params[axis], DEFAULT_PARAMS, sizeof(DEFAULT_PARAMS));
		memcpy(flags[axis], DEFAULT_FLAGS, sizeof(DEFAULT_FLAGS));
	}
}

OrblitGeneric6DOFJoint3D::Axis OrblitGeneric6DOFJoint3D::_linear_axis(const Pose &p_pose, uint32_t p_index) const {
	const real_t *param = params[p_index];
	const bool *flag = flags[p_index];
	Axis axis;
	axis.position = p_pose.separation.dot(_axis_of(p_pose.frame[0], p_index));
	if (flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT]) {
		axis.lower = param[PS3DE::G6DOF_JOINT_LINEAR_LOWER_LIMIT];
		axis.upper = param[PS3DE::G6DOF_JOINT_LINEAR_UPPER_LIMIT];
	}
	axis.motor = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_MOTOR];
	axis.spring = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_SPRING] && (param[PS3DE::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS] > 0.0 || param[PS3DE::G6DOF_JOINT_LINEAR_SPRING_DAMPING] > 0.0);
	axis.speed = param[PS3DE::G6DOF_JOINT_LINEAR_MOTOR_TARGET_VELOCITY];
	axis.stiffness = param[PS3DE::G6DOF_JOINT_LINEAR_SPRING_STIFFNESS];
	axis.damping = param[PS3DE::G6DOF_JOINT_LINEAR_SPRING_DAMPING];
	axis.equilibrium = param[PS3DE::G6DOF_JOINT_LINEAR_SPRING_EQUILIBRIUM_POINT];
	axis.limit = param[PS3DE::G6DOF_JOINT_LINEAR_DRIVE_FORCE_LIMIT];
	return axis;
}

OrblitGeneric6DOFJoint3D::Axis OrblitGeneric6DOFJoint3D::_angular_axis(const Pose &p_pose, uint32_t p_index) const {
	const real_t *param = params[p_index];
	const bool *flag = flags[p_index];
	Axis axis;
	// The scene's angle is the opposite of the right-handed turn, so every angle the caller gives is negated here.
	// shortcut: the angle about one frame axis is read from that axis alone, which is exact only while the turn
	// about the other two is small. Upgrade to a swing and twist split when a joint needs two wide limits at once.
	axis.position = 2.0 * Math::atan2(p_pose.relative[p_index], p_pose.relative.w);
	if (flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT]) {
		axis.lower = -param[PS3DE::G6DOF_JOINT_ANGULAR_UPPER_LIMIT];
		axis.upper = -param[PS3DE::G6DOF_JOINT_ANGULAR_LOWER_LIMIT];
	}
	axis.motor = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_MOTOR];
	axis.spring = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING] && (param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS] > 0.0 || param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING] > 0.0);
	axis.speed = -param[PS3DE::G6DOF_JOINT_ANGULAR_MOTOR_TARGET_VELOCITY];
	axis.stiffness = param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS];
	axis.damping = param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING];
	axis.equilibrium = has_target ? axis.position - _target_error(p_pose.relative, p_index) : -param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT];
	axis.limit = param[PS3DE::G6DOF_JOINT_ANGULAR_DRIVE_TORQUE_LIMIT];
	return axis;
}

real_t OrblitGeneric6DOFJoint3D::_target_error(const Quaternion &p_relative, uint32_t p_index) const {
	// The turn that takes the target to where the frames are, in the axes of frame A. The short way round.
	Quaternion error = p_relative * target_in_frames.inverse();
	if (error.w < 0.0) {
		error = -error;
	}
	return 2.0 * Math::atan2(error[p_index], error.w);
}

bool OrblitGeneric6DOFJoint3D::_is_active(const Axis &p_axis) {
	return p_axis.lower <= p_axis.upper || p_axis.motor || p_axis.spring;
}

OrblitJoint3D::Aim OrblitGeneric6DOFJoint3D::_lock_aim(const Step &p_step, const Axis &p_axis) {
	Aim aim;
	aim.error = p_axis.position - p_axis.lower;
	aim.soft = p_step.softness;
	return aim;
}

OrblitJoint3D::Aim OrblitGeneric6DOFJoint3D::_drive_aim(const Step &p_step, const Row &p_row, const Axis &p_axis) {
	Aim aim;
	// The limit is a rate, so the whole step's impulse may hold the limit for the whole step.
	const real_t most = MIN(p_axis.limit * p_step.delta, FLT_MAX);
	aim.min_held = -most;
	aim.max_held = most;
	if (p_axis.motor) {
		aim.speed = p_axis.speed;
	}
	if (p_axis.spring) {
		aim.error = p_axis.position - p_axis.equilibrium;
		aim.soft = _spring_of(p_axis.stiffness, p_axis.damping, p_row, p_step);
	}
	return aim;
}

void OrblitGeneric6DOFJoint3D::_solve_axis(const Solve &p_solve, const Row &p_row, const Axis &p_axis, real_t (&r_held)[SLOT_MAX]) const {
	if (p_axis.motor || p_axis.spring) {
		_solve_row(p_solve, p_row, _drive_aim(p_solve.step, p_row, p_axis), r_held[SLOT_DRIVE]);
	}
	if (p_axis.lower > p_axis.upper) {
		return;
	}
	if (p_axis.lower == p_axis.upper) {
		_solve_row(p_solve, p_row, _lock_aim(p_solve.step, p_axis), r_held[SLOT_LOWER]);
		return;
	}
	if (p_axis.lower > -UNBOUNDED) {
		_solve_row(p_solve, p_row, _stop_aim(p_solve.step, p_axis.position - p_axis.lower), r_held[SLOT_LOWER]);
	}
	if (p_axis.upper < UNBOUNDED) {
		_solve_row(p_solve, _reversed(p_row), _stop_aim(p_solve.step, p_axis.upper - p_axis.position), r_held[SLOT_UPPER]);
	}
}

void OrblitGeneric6DOFJoint3D::_solve_linear(const Solve &p_solve, uint32_t p_index) {
	const Axis axis = _linear_axis(p_solve.pose, p_index);
	if (_is_active(axis)) {
		const Row row = _line_row(p_solve.pose, _axis_of(p_solve.pose.frame[0], p_index));
		_solve_axis(p_solve, row, axis, held[p_index]);
	}
}

void OrblitGeneric6DOFJoint3D::_solve_angular(const Solve &p_solve, uint32_t p_index) {
	const Axis axis = _angular_axis(p_solve.pose, p_index);
	if (_is_active(axis)) {
		const Row row = _turn_row(_axis_of(p_solve.pose.frame[0], p_index));
		_solve_axis(p_solve, row, axis, held[3 + p_index]);
	}
}

void OrblitGeneric6DOFJoint3D::warm_start(Bodies &r_bodies) {
	const Pose pose = _pose(r_bodies);
	for (uint32_t index = 0; index < 3; index++) {
		const Vector3 direction = _axis_of(pose.frame[0], index);
		const real_t(&linear)[SLOT_MAX] = held[index];
		const real_t(&angular)[SLOT_MAX] = held[3 + index];
		_push(_line_row(pose, direction), linear[SLOT_LOWER] - linear[SLOT_UPPER] + linear[SLOT_DRIVE], r_bodies);
		_push(_turn_row(direction), angular[SLOT_LOWER] - angular[SLOT_UPPER] + angular[SLOT_DRIVE], r_bodies);
	}
}

void OrblitGeneric6DOFJoint3D::solve_substep(Bodies &r_bodies, const Step &p_step) {
	const Solve solve = _begin(r_bodies, p_step);
	for (uint32_t index = 0; index < 3; index++) {
		_solve_angular(solve, index);
	}
	for (uint32_t index = 0; index < 3; index++) {
		_solve_linear(solve, index);
	}
}

void OrblitGeneric6DOFJoint3D::set_param(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisParam p_param, real_t p_value) {
	ERR_FAIL_INDEX(p_axis, 3);
	ERR_FAIL_INDEX(p_param, PS3DE::G6DOF_JOINT_MAX);
	params[p_axis][p_param] = p_value;
	if (p_param == PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT) {
		has_target = false;
		target = Quaternion();
	}
}

real_t OrblitGeneric6DOFJoint3D::get_param(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisParam p_param) const {
	ERR_FAIL_INDEX_V(p_axis, 3, 0.0);
	ERR_FAIL_INDEX_V(p_param, PS3DE::G6DOF_JOINT_MAX, 0.0);
	return params[p_axis][p_param];
}

void OrblitGeneric6DOFJoint3D::set_flag(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisFlag p_flag, bool p_value) {
	ERR_FAIL_INDEX(p_axis, 3);
	ERR_FAIL_INDEX(p_flag, PS3DE::G6DOF_JOINT_FLAG_MAX);
	flags[p_axis][p_flag] = p_value;
}

bool OrblitGeneric6DOFJoint3D::get_flag(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisFlag p_flag) const {
	ERR_FAIL_INDEX_V(p_axis, 3, false);
	ERR_FAIL_INDEX_V(p_flag, PS3DE::G6DOF_JOINT_FLAG_MAX, false);
	return flags[p_axis][p_flag];
}

void OrblitGeneric6DOFJoint3D::set_target(const Quaternion &p_target) {
	ERR_FAIL_COND_MSG(!p_target.is_finite() || p_target.length_squared() <= CMP_EPSILON, "Angular target rotation must be a finite, non-zero quaternion.");
	target = p_target.normalized();
	target_in_frames = (frames[0].basis.get_rotation_quaternion().inverse() * target * frames[1].basis.get_rotation_quaternion()).normalized();
	has_target = true;
}
