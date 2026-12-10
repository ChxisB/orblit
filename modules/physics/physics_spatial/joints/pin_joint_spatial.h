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

	virtual void warm_start(Bodies &r_bodies) override;
	virtual void solve_substep(Bodies &r_bodies, const Step &p_step) override;

	void set_param(PS3DE::PinJointParam p_param, real_t p_value);
	real_t get_param(PS3DE::PinJointParam p_param) const;

	void set_pos_a(const Vector3 &p_pos) { frames[0].origin = p_pos; }
	void set_pos_b(const Vector3 &p_pos) { frames[1].origin = p_pos; }

	Vector3 get_position_a() const { return frames[0].origin; }
	Vector3 get_position_b() const { return frames[1].origin; }

	OrblitPinJoint3D(OrblitBody3D *p_body_a, const Vector3 &p_pos_a, OrblitBody3D *p_body_b, const Vector3 &p_pos_b);
};
