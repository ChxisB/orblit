/**************************************************************************/
/*  pin_joint_spatial.h                                                        */

#pragma once

#include "../joint_spatial.h"

// Holds a point of one body on a point of the other. The bodies turn freely about it.
class OrblitPinJoint3D final : public OrblitJoint3D {
	static constexpr int PARAM_COUNT = PS3DE::PIN_JOINT_IMPULSE_CLAMP + 1;

	// Bias and damping are only kept for callers that read them back. The soft step sets the spring.
	real_t params[PARAM_COUNT] = { 0.3, 1.0, 0.0 };
	// The impulse the joint has held over the step, per world axis.
	Vector3 held;

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_PIN; }

	virtual void warm_start(Bodies &out_bodies) override;
	virtual void solve_substep(Bodies &out_bodies, const Step &in_step_arg) override;

	void set_param(PS3DE::PinJointParam in_param, real_t in_value);
	real_t get_param(PS3DE::PinJointParam in_param) const;

	void set_pos_a(const Vector3 &in_pos_arg) { frames[0].origin = in_pos_arg; }
	void set_pos_b(const Vector3 &in_pos_arg) { frames[1].origin = in_pos_arg; }

	Vector3 get_position_a() const { return frames[0].origin; }
	Vector3 get_position_b() const { return frames[1].origin; }

	OrblitPinJoint3D(OrblitBody3D *in_body_a, const Vector3 &in_pos_a, OrblitBody3D *in_body_b, const Vector3 &in_pos_b);
};
