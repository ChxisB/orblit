/**************************************************************************/
/*  generic_6dof_joint_spatial.h                                               */

#pragma once

#include "../joint_spatial.h"

// Six axes between two bodies, three of travel along the axes of the joint frame and three of turn about them.
// Each axis can be locked, bounded by stops, driven by a motor or pulled by a spring.
class OrblitGeneric6DOFJoint3D final : public OrblitJoint3D {
	// The impulses an axis holds over the step. A lock is held in the lower slot.
	enum Slot {
		SLOT_LOWER,
		SLOT_UPPER,
		SLOT_DRIVE,
		SLOT_MAX
	};

	// What one axis asks of its row, as one position along a line.
	struct Axis {
		real_t position = 0.0;
		// The stops. The axis is free when the lower stop is above the upper one, and locked when they meet.
		real_t lower = 1.0;
		real_t upper = -1.0;
		bool motor = false;
		bool spring = false;
		real_t speed = 0.0; // The motor's target speed.
		real_t stiffness = 0.0;
		real_t damping = 0.0;
		real_t equilibrium = 0.0;
		real_t limit = FLT_MAX; // The most force or torque the drive may use.
	};

	real_t params[3][PS3DE::G6DOF_JOINT_MAX];
	bool flags[3][PS3DE::G6DOF_JOINT_FLAG_MAX];
	// The three linear axes, then the three angular ones.
	real_t held[6][SLOT_MAX] = {};
	// The body-space orientation of B in A the angular springs pull toward, and the same turn in the joint frames.
	Quaternion target;
	Quaternion target_in_frames;
	bool has_target = false;

	[[nodiscard]] Axis _linear_axis(const Pose &p_pose, uint32_t p_index) const;
	[[nodiscard]] Axis _angular_axis(const Pose &p_pose, uint32_t p_index) const;
	[[nodiscard]] static bool _is_active(const Axis &p_axis);
	[[nodiscard]] static Aim _lock_aim(const Step &p_step, const Axis &p_axis);
	// How far the angular spring has to turn about one frame axis to reach the target.
	[[nodiscard]] real_t _target_error(const Quaternion &p_relative, uint32_t p_index) const;
	[[nodiscard]] static Aim _drive_aim(const Step &p_step, const Row &p_row, const Axis &p_axis);

	void _solve_axis(const Solve &p_solve, const Row &p_row, const Axis &p_axis, real_t (&r_held)[SLOT_MAX]) const;
	void _solve_linear(const Solve &p_solve, uint32_t p_index);
	void _solve_angular(const Solve &p_solve, uint32_t p_index);

public:
	virtual PS3DE::JointType get_type() const override { return PS3DE::JOINT_TYPE_6DOF; }

	virtual void warm_start(Bodies &r_bodies) override;
	virtual void solve_substep(Bodies &r_bodies, const Step &p_step) override;

	void set_param(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisParam p_param, real_t p_value);
	real_t get_param(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisParam p_param) const;

	void set_flag(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisFlag p_flag, bool p_value);
	bool get_flag(Vector3::Axis p_axis, PS3DE::G6DOFJointAxisFlag p_flag) const;

	// Takes over the angular springs from their equilibrium points. Setting an equilibrium point takes it back.
	void set_target(const Quaternion &p_target);
	// The identity when no target is set.
	Quaternion get_target() const { return target; }

	OrblitGeneric6DOFJoint3D(OrblitBody3D *p_body_a, OrblitBody3D *p_body_b, const Transform3D &p_frame_a, const Transform3D &p_frame_b);
};
