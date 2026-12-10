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

OrblitGeneric6DOFJoint3D::OrblitGeneric6DOFJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b) :
		OrblitJoint3D(in_body_a, in_body_b, in_frame_a, in_frame_b) {
	for (uint32_t axis = 0; axis < 3; axis++) {
		memcpy(params[axis], DEFAULT_PARAMS, sizeof(DEFAULT_PARAMS));
		memcpy(flags[axis], DEFAULT_FLAGS, sizeof(DEFAULT_FLAGS));
	}
}

OrblitGeneric6DOFJoint3D::Axis OrblitGeneric6DOFJoint3D::_linear_axis(const Pose &in_pose, uint32_t in_index) const {
	const real_t *param = params[in_index];
	const bool *flag = flags[in_index];
	Axis axis;
	axis.position = in_pose.separation.dot(_axis_of(in_pose.frame[0], in_index));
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

OrblitGeneric6DOFJoint3D::Axis OrblitGeneric6DOFJoint3D::_angular_axis(const Pose &in_pose, uint32_t in_index) const {
	const real_t *param = params[in_index];
	const bool *flag = flags[in_index];
	Axis axis;
	// The scene's angle is the opposite of the right-handed turn, so every angle the caller gives is negated here.
	// shortcut: the angle about one frame axis is read from that axis alone, which is exact only while the turn
	// about the other two is small. Upgrade to a swing and twist split when a joint needs two wide limits at once.
	axis.position = 2.0 * Math::atan2(in_pose.relative[in_index], in_pose.relative.w);
	if (flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT]) {
		axis.lower = -param[PS3DE::G6DOF_JOINT_ANGULAR_UPPER_LIMIT];
		axis.upper = -param[PS3DE::G6DOF_JOINT_ANGULAR_LOWER_LIMIT];
	}
	axis.motor = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_MOTOR];
	axis.spring = flag[PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING] && (param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS] > 0.0 || param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING] > 0.0);
	axis.speed = -param[PS3DE::G6DOF_JOINT_ANGULAR_MOTOR_TARGET_VELOCITY];
	axis.stiffness = param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS];
	axis.damping = param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING];
	axis.equilibrium = has_target ? axis.position - _target_error(in_pose.relative, in_index) : -param[PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT];
	axis.limit = param[PS3DE::G6DOF_JOINT_ANGULAR_DRIVE_TORQUE_LIMIT];
	return axis;
}

real_t OrblitGeneric6DOFJoint3D::_target_error(const Quaternion &in_relative, uint32_t in_index) const {
	// The turn that takes the target to where the frames are, in the axes of frame A. The short way round.
	Quaternion error = in_relative * target_in_frames.inverse();
	if (error.w < 0.0) {
		error = -error;
	}
	return 2.0 * Math::atan2(error[in_index], error.w);
}

bool OrblitGeneric6DOFJoint3D::_is_active(const Axis &in_axis) {
	return in_axis.lower <= in_axis.upper || in_axis.motor || in_axis.spring;
}

OrblitJoint3D::Aim OrblitGeneric6DOFJoint3D::_lock_aim(const Step &in_step_arg, const Axis &in_axis) {
	Aim aim;
	aim.error = in_axis.position - in_axis.lower;
	aim.soft = in_step_arg.softness;
	return aim;
}

OrblitJoint3D::Aim OrblitGeneric6DOFJoint3D::_drive_aim(const Step &in_step_arg, const Row &in_row_arg, const Axis &in_axis) {
	Aim aim;
	// The limit is a rate, so the whole step's impulse may hold the limit for the whole step.
	const real_t most = MIN(in_axis.limit * in_step_arg.delta, FLT_MAX);
	aim.min_held = -most;
	aim.max_held = most;
	if (in_axis.motor) {
		aim.speed = in_axis.speed;
	}
	if (in_axis.spring) {
		aim.error = in_axis.position - in_axis.equilibrium;
		aim.soft = _spring_of(in_axis.stiffness, in_axis.damping, in_row_arg, in_step_arg);
	}
	return aim;
}

void OrblitGeneric6DOFJoint3D::_solve_axis(const Solve &in_solve, const Row &in_row_arg, const Axis &in_axis, real_t (&out_held)[SLOT_MAX]) const {
	if (in_axis.motor || in_axis.spring) {
		_solve_row(in_solve, in_row_arg, _drive_aim(in_solve.step, in_row_arg, in_axis), out_held[SLOT_DRIVE]);
	}
	if (in_axis.lower > in_axis.upper) {
		return;
	}
	if (in_axis.lower == in_axis.upper) {
		_solve_row(in_solve, in_row_arg, _lock_aim(in_solve.step, in_axis), out_held[SLOT_LOWER]);
		return;
	}
	if (in_axis.lower > -UNBOUNDED) {
		_solve_row(in_solve, in_row_arg, _stop_aim(in_solve.step, in_axis.position - in_axis.lower), out_held[SLOT_LOWER]);
	}
	if (in_axis.upper < UNBOUNDED) {
		_solve_row(in_solve, _reversed(in_row_arg), _stop_aim(in_solve.step, in_axis.upper - in_axis.position), out_held[SLOT_UPPER]);
	}
}

void OrblitGeneric6DOFJoint3D::_solve_linear(const Solve &in_solve, uint32_t in_index) {
	const Axis axis = _linear_axis(in_solve.pose, in_index);
	if (_is_active(axis)) {
		const Row row = _line_row(in_solve.pose, _axis_of(in_solve.pose.frame[0], in_index));
		_solve_axis(in_solve, row, axis, held[in_index]);
	}
}

void OrblitGeneric6DOFJoint3D::_solve_angular(const Solve &in_solve, uint32_t in_index) {
	const Axis axis = _angular_axis(in_solve.pose, in_index);
	if (_is_active(axis)) {
		const Row row = _turn_row(_axis_of(in_solve.pose.frame[0], in_index));
		_solve_axis(in_solve, row, axis, held[3 + in_index]);
	}
}

void OrblitGeneric6DOFJoint3D::warm_start(Bodies &out_bodies) {
	const Pose pose = _pose(out_bodies);
	for (uint32_t index = 0; index < 3; index++) {
		const Vector3 direction = _axis_of(pose.frame[0], index);
		const real_t(&linear)[SLOT_MAX] = held[index];
		const real_t(&angular)[SLOT_MAX] = held[3 + index];
		_push(_line_row(pose, direction), linear[SLOT_LOWER] - linear[SLOT_UPPER] + linear[SLOT_DRIVE], out_bodies);
		_push(_turn_row(direction), angular[SLOT_LOWER] - angular[SLOT_UPPER] + angular[SLOT_DRIVE], out_bodies);
	}
}

void OrblitGeneric6DOFJoint3D::solve_substep(Bodies &out_bodies, const Step &in_step_arg) {
	const Solve solve = _begin(out_bodies, in_step_arg);
	for (uint32_t index = 0; index < 3; index++) {
		_solve_angular(solve, index);
	}
	for (uint32_t index = 0; index < 3; index++) {
		_solve_linear(solve, index);
	}
}

void OrblitGeneric6DOFJoint3D::set_param(Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_axis, 3);
	RETURN_IF_BAD_INDEX(in_param, PS3DE::G6DOF_JOINT_MAX);
	params[in_axis][in_param] = in_value;
	if (in_param == PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT) {
		has_target = false;
		target = Quaternion();
	}
}

real_t OrblitGeneric6DOFJoint3D::get_param(Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, 0.0);
	RETURN_VALUE_IF_BAD_INDEX(in_param, PS3DE::G6DOF_JOINT_MAX, 0.0);
	return params[in_axis][in_param];
}

void OrblitGeneric6DOFJoint3D::set_flag(Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_value) {
	RETURN_IF_BAD_INDEX(in_axis, 3);
	RETURN_IF_BAD_INDEX(p_flag, PS3DE::G6DOF_JOINT_FLAG_MAX);
	flags[in_axis][p_flag] = in_value;
}

bool OrblitGeneric6DOFJoint3D::get_flag(Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(in_axis, 3, false);
	RETURN_VALUE_IF_BAD_INDEX(p_flag, PS3DE::G6DOF_JOINT_FLAG_MAX, false);
	return flags[in_axis][p_flag];
}

void OrblitGeneric6DOFJoint3D::set_target(const Quaternion &in_target) {
	RETURN_IF_MSG(!in_target.is_finite() || in_target.length_squared() <= CMP_EPSILON, "Angular target rotation must be a finite, non-zero quaternion.");
	target = in_target.normalized();
	target_in_frames = (frames[0].basis.get_rotation_quaternion().inverse() * target * frames[1].basis.get_rotation_quaternion()).normalized();
	has_target = true;
}
