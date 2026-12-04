/**************************************************************************/
/*  jolt_hinge_joint_spatial.h                                                 */

#pragma once

#include "../jolt_physics_system_spatial.h"
#include "jolt_joint_spatial.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Constraints/SliderConstraint.h>

class JoltHingeJoint3D final : public JoltJoint3D {
	typedef PS3DE::HingeJointParam Parameter;
	typedef JoltPhysicsSystem3D::HingeJointParamJolt JoltParameter;
	typedef PS3DE::HingeJointFlag Flag;
	typedef JoltPhysicsSystem3D::HingeJointFlagJolt JoltFlag;

	double limit_lower = 0.0;
	double limit_upper = 0.0;

	double limit_spring_frequency = 0.0;
	double limit_spring_damping = 0.0;

	double motor_target_speed = 0.0f;
	double motor_max_torque = FLT_MAX;

	bool limits_enabled = false;
	bool limit_spring_enabled = false;

	bool motor_enabled = false;

	JPH::Constraint *_build_hinge(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b, float in_limit) const;
	JPH::Constraint *_build_fixed(JPH::Body *in_jolt_body_a, JPH::Body *in_jolt_body_b, const Transform3D &in_shifted_ref_a, const Transform3D &in_shifted_ref_b) const;

	bool _is_sprung() const { return limit_spring_enabled && limit_spring_frequency > 0.0; }
	bool _is_fixed() const { return limits_enabled && limit_lower == limit_upper && !_is_sprung(); }

	void _update_motor_state();
	void _update_motor_velocity();
	void _update_motor_limit();

	void _limits_changed();
	void _limit_spring_changed();
	void _motor_state_changed();
	void _motor_speed_changed();
	void _motor_limit_changed();

public:
	JoltHingeJoint3D(const JoltJoint3D &in_old_joint, JoltBody3D *in_body_a, JoltBody3D *in_body_b, const Transform3D &in_local_ref_a, const Transform3D &in_local_ref_b);

	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_HINGE; }

	double get_param(Parameter in_param) const;
	void set_param(Parameter in_param, double in_value);

	double get_jolt_param(JoltParameter in_param) const;
	void set_jolt_param(JoltParameter in_param, double in_value);

	bool get_flag(Flag p_flag) const;
	void set_flag(Flag p_flag, bool in_enabled);

	bool get_jolt_flag(JoltFlag p_flag) const;
	void set_jolt_flag(JoltFlag p_flag, bool in_enabled);

	float get_applied_force() const;
	float get_applied_torque() const;

	virtual void rebuild() override;
};
