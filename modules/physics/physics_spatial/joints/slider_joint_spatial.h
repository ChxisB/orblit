/**************************************************************************/
/*  slider_joint_spatial.h                                                     */

#pragma once

#include "../joint_spatial.h"

// Lets body B slide along the X axis of the joint frame and turn about it. Both ranges are stops. A range with
// its lower end above its upper end is free.
class OrblitSliderJoint3D final : public OrblitJoint3D {
	// Only the limits act. The softness, restitution and damping values are kept for callers that read them back.
	real_t params[PS3DE::SLIDER_JOINT_MAX] = {
		-1.0, 1.0, 1.0, 0.7, 1.0, 1.0, 0.7, 0.0, 1.0, 0.7, 1.0, // Linear, upper limit first.
		0.0, 0.0, 1.0, 0.7, 1.0, 1.0, 0.7, 0.0, 1.0, 0.7, 1.0 // Angular, upper limit first.
	};

	// The impulse the joint has held over the step, per row.
	Vector2 held_line; // Along the frame's Y and Z axes.
	Vector2 held_tilt;
	real_t held_slide_lower = 0.0;
	real_t held_slide_upper = 0.0;
	real_t held_twist_lower = 0.0;
	real_t held_twist_upper = 0.0;

	void _solve_slide(const Solve &in_solve);
	void _solve_twist(const Solve &in_solve);

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_SLIDER; }

	virtual void warm_start(Bodies &out_bodies) override;
	virtual void solve_substep(Bodies &out_bodies, const Step &in_step_arg) override;

	void set_param(PS3DE::SliderJointParam in_param, real_t in_value);
	real_t get_param(PS3DE::SliderJointParam in_param) const;

	OrblitSliderJoint3D(OrblitBody3D *in_body_a, OrblitBody3D *in_body_b, const Transform3D &in_frame_a, const Transform3D &in_frame_b);
};
