/**************************************************************************/
/*  slider_joint_spatial.cpp                                                   */

#include "slider_joint_spatial.h"

namespace {

constexpr uint32_t SLIDE_AXIS = 0;

} // namespace

OrblitSliderJoint3D::OrblitSliderJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b) :
		OrblitJoint3D(p_body_a, p_body_b, p_frame_a, p_frame_b) {}

void OrblitSliderJoint3D::_solve_slide(const Solve &p_solve) {
	const real_t lower = params[PS3DE::SLIDER_JOINT_LINEAR_LIMIT_LOWER];
	const real_t upper = params[PS3DE::SLIDER_JOINT_LINEAR_LIMIT_UPPER];
	if (lower > upper) {
		return;
	}
	const Vector3 axis = _axis_of(p_solve.pose.frame[0], SLIDE_AXIS);
	const Row row = _line_row(p_solve.pose, axis);
	const real_t travel = p_solve.pose.separation.dot(axis);
	_solve_row(p_solve, row, _stop_aim(p_solve.step, travel - lower), held_slide_lower);
	_solve_row(p_solve, _reversed(row), _stop_aim(p_solve.step, upper - travel), held_slide_upper);
}

void OrblitSliderJoint3D::_solve_twist(const Solve &p_solve) {
	const real_t lower = params[PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_LOWER];
	const real_t upper = params[PS3DE::SLIDER_JOINT_ANGULAR_LIMIT_UPPER];
	if (lower > upper) {
		return;
	}
	const Row row = _turn_row(_axis_of(p_solve.pose.frame[0], SLIDE_AXIS));
	const real_t twist = _twist_of(p_solve.pose.relative, SLIDE_AXIS);
	_solve_row(p_solve, row, _stop_aim(p_solve.step, twist - lower), held_twist_lower);
	_solve_row(p_solve, _reversed(row), _stop_aim(p_solve.step, upper - twist), held_twist_upper);
}

void OrblitSliderJoint3D::warm_start(Bodies &r_bodies) {
	const Pose pose = _pose(r_bodies);
	const Vector3 slide = _axis_of(pose.frame[0], SLIDE_AXIS);
	_push(_line_row(pose, slide), held_slide_lower - held_slide_upper, r_bodies);
	_push(_turn_row(slide), held_twist_lower - held_twist_upper, r_bodies);
	_push(_line_row(pose, _axis_of(pose.frame[0], 1)), held_line.x, r_bodies);
	_push(_line_row(pose, _axis_of(pose.frame[0], 2)), held_line.y, r_bodies);
	_warm_collinear(pose, SLIDE_AXIS, held_tilt, r_bodies);
}

void OrblitSliderJoint3D::solve_substep(Bodies &r_bodies, const Step &p_step) {
	const Solve solve = _begin(r_bodies, p_step);
	_solve_twist(solve);
	_solve_collinear(solve, SLIDE_AXIS, held_tilt);
	_solve_slide(solve);

	const Vector3 side = _axis_of(solve.pose.frame[0], 1);
	const Vector3 up = _axis_of(solve.pose.frame[0], 2);
	const Row rows[2] = { _line_row(solve.pose, side), _line_row(solve.pose, up) };
	_solve_pair(solve, rows, Vector2(solve.pose.separation.dot(side), solve.pose.separation.dot(up)), held_line);
}

void OrblitSliderJoint3D::set_param(PS3DE::SliderJointParam p_param, real_t p_value) {
	ERR_FAIL_INDEX(p_param, PS3DE::SLIDER_JOINT_MAX);
	params[p_param] = p_value;
}

real_t OrblitSliderJoint3D::get_param(PS3DE::SliderJointParam p_param) const {
	ERR_FAIL_INDEX_V(p_param, PS3DE::SLIDER_JOINT_MAX, 0.0);
	return params[p_param];
}
