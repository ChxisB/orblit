/**************************************************************************/
/*  hinge_joint_spatial.h                                                      */

#pragma once

#include "../joint_spatial.h"

// Lets the two bodies turn about one axis, the Z axis of the joint frame. The angle is the opposite of the
// right-handed turn of body B about that axis, which is the angle the scene's hinge reports.
class OrblitHingeJoint3D final : public OrblitJoint3D {
	// Bias, limit bias, softness and relaxation are only kept for callers that read them back.
	real_t params[PS3DE::HINGE_JOINT_MAX] = { 0.3, -Math::PI, Math::PI, 0.3, 0.9, 1.0, 0.0, 0.0 };
	bool flags[PS3DE::HINGE_JOINT_FLAG_MAX] = {};

	// The impulse the joint has held over the step, per row.
	Vector3 held_point;
	Vector2 held_tilt;
	real_t held_motor = 0.0;
	real_t held_lower = 0.0;
	real_t held_upper = 0.0;

	[[nodiscard]] bool _has_limit() const;
	[[nodiscard]] Row _axis_row(const Pose &in_pose) const;
	void _solve_limit(const Solve &in_solve, const Row &in_axis);

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_HINGE; }

	virtual void warm_start(Bodies &out_bodies) override;
	virtual void solve_substep(Bodies &out_bodies, const Step &in_step_arg) override;

	void set_param(PS3DE::HingeJointParam in_param, real_t in_value);
	real_t get_param(PS3DE::HingeJointParam in_param) const;

	void set_flag(PS3DE::HingeJointFlag p_flag, bool in_value);
	bool get_flag(PS3DE::HingeJointFlag p_flag) const;

	OrblitHingeJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b);
	OrblitHingeJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Vector3 &in_pivot_a, const Vector3 &in_pivot_b, const Vector3 &in_axis_a, const Vector3 &in_axis_b);
};
