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
	[[nodiscard]] bool _swing_axis(const Pose &p_pose, Vector3 &r_axis) const;
	[[nodiscard]] Row _twist_row(const Pose &p_pose) const;
	void _solve_swing(const Solve &p_solve);
	void _solve_twist(const Solve &p_solve);

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_CONE_TWIST; }

	virtual void warm_start(Bodies &r_bodies) override;
	virtual void solve_substep(Bodies &r_bodies, const Step &p_step) override;

	void set_param(PS3DE::ConeTwistJointParam p_param, real_t p_value);
	real_t get_param(PS3DE::ConeTwistJointParam p_param) const;

	OrblitConeTwistJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b);
};
