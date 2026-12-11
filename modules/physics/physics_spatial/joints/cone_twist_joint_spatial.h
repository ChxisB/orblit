/**************************************************************************/
/*  cone_twist_joint_spatial.h                                                 */

#pragma once

#include "../joint_spatial.h"

// A ball joint with a cone of swing and a range of twist about the X axis of the joint frame. A span is the
// largest angle either way. A span of pi or more leaves that turn free.
class OrblitConeTwistJoint3D final : public OrblitJoint3D {
	// Bias, softness and relaxation are only kept for callers that read them back.
	real_t params[PS3DE::CONE_TWIST_MAX] = { Math::TAU / 8.0, 0.0, 0.3, 0.0, 1.0 };

	// The impulse the joint has held over the step, per row.
	Vector3 held_point;
	real_t held_swing = 0.0;
	real_t held_twist_lower = 0.0;
	real_t held_twist_upper = 0.0;

	// False when the frames lie on one axis, where a swing has no direction.
	[[nodiscard]] bool _swing_axis(const Pose &in_pose, Vector3 &out_axis) const;
	[[nodiscard]] Row _twist_row(const Pose &in_pose) const;
	void _solve_swing(const Solve &in_solve);
	void _solve_twist(const Solve &in_solve);

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_CONE_TWIST; }

	virtual void warm_start(Bodies &out_bodies) override;
	virtual void solve_substep(Bodies &out_bodies, const Step &in_step_arg) override;

	void set_param(PS3DE::ConeTwistJointParam in_param, real_t in_value);
	real_t get_param(PS3DE::ConeTwistJointParam in_param) const;

	OrblitConeTwistJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b);
};
