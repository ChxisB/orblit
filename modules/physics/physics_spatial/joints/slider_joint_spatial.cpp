/**************************************************************************/
/*  slider_joint_spatial.cpp                                                   */

#include "slider_joint_spatial.h"

namespace {

constexpr uint32_t SLIDE_AXIS = 0;

} // namespace

OrblitSliderJoint3D::OrblitSliderJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b) :
		OrblitJoint3D(in_body_a, in_body_b, in_frame_a, in_frame_b) {}

void OrblitSliderJoint3D::_solve_slide(const Solve &in_solve) {
	const real_t lower = params[PS3DE::SLIDER_JOINT_LINEAR_LIMIT_LOWER];
	const real_t upper = params[PS3DE::SLIDER_JOINT_LINEAR_LIMIT_UPPER];
	if (lower > upper) {
		return;
	}
	const Vector3 axis = _axis_of(in_solve.pose.frame[0], SLIDE_AXIS);
	const Row row = _line_row(in_solve.pose, axis);
	const real_t travel = in_solve.pose.separation.dot(axis);
	_solve_row(in_solve, row, _stop_aim(in_solve.step, travel - lower), held_slide_lower);
	_solve_row(in_solve, _reversed(row), _stop_aim(in_solve.step, upper - travel), held_slide_upper);
}

void OrblitSliderJoint3D::_solve_twist(const Solve &in_solve) {
	const real_t lower = params[PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_LOWER];
	const real_t upper = params[PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_UPPER];
	if (lower > upper) {
		return;
	}
	const Row row = _turn_row(_axis_of(in_solve.pose.frame[0], SLIDE_AXIS));
	const real_t twist = _twist_of(in_solve.pose.relative, SLIDE_AXIS);
	_solve_row(in_solve, row, _stop_aim(in_solve.step, twist - lower), held_twist_lower);
	_solve_row(in_solve, _reversed(row), _stop_aim(in_solve.step, upper - twist), held_twist_upper);
}

void OrblitSliderJoint3D::warm_start(Bodies &out_bodies) {
	const Pose pose = _pose(out_bodies);
	const Vector3 slide = _axis_of(pose.frame[0], SLIDE_AXIS);
	_push(_line_row(pose, slide), held_slide_lower - held_slide_upper, out_bodies);
	_push(_turn_row(slide), held_twist_lower - held_twist_upper, out_bodies);
	_push(_line_row(pose, _axis_of(pose.frame[0], 1)), held_line.x, out_bodies);
	_push(_line_row(pose, _axis_of(pose.frame[0], 2)), held_line.y, out_bodies);
	_warm_collinear(pose, SLIDE_AXIS, held_tilt, out_bodies);
}

void OrblitSliderJoint3D::solve_substep(Bodies &out_bodies, const Step &in_step_arg) {
	const Solve solve = _begin(out_bodies, in_step_arg);
	_solve_twist(solve);
	_solve_collinear(solve, SLIDE_AXIS, held_tilt);
	_solve_slide(solve);

	const Vector3 side = _axis_of(solve.pose.frame[0], 1);
	const Vector3 up = _axis_of(solve.pose.frame[0], 2);
	const Row rows[2] = { _line_row(solve.pose, side), _line_row(solve.pose, up) };
	_solve_pair(solve, rows, Vector2(solve.pose.separation.dot(side), solve.pose.separation.dot(up)), held_line);
}

void OrblitSliderJoint3D::set_param(PS3DE::SliderJointParam in_param, real_t in_value) {
	RETURN_IF_BAD_INDEX(in_param, PS3DE::SLIDER_JOINT_MAX);
	params[in_param] = in_value;
}

real_t OrblitSliderJoint3D::get_param(PS3DE::SliderJointParam in_param) const {
	RETURN_VALUE_IF_BAD_INDEX(in_param, PS3DE::SLIDER_JOINT_MAX, 0.0);
	return params[in_param];
}
