/**************************************************************************/
/*  joint_spatial.h                                                            */

#pragma once

#include "body_spatial.h"
#include "constraint_spatial.h"
#include "contact_solver_spatial.h"

#include "core/math/quaternion.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"

#include <cfloat>

// A joint between two bodies. The contact solver calls it each substep, and it answers with impulses that follow
// box3d: a soft push toward the joint's rest, then a rigid relax that takes the added speed back out.
//
// Every impulse is the whole step's. A joint holds the sum of its impulses over the step, warm starts with it at
// the start of the next, and the softness shares it out by substep.
class OrblitJoint3D : public OrblitConstraint3D, public OrblitContactSolver3D::Joint {
	OrblitBody3D *body_pair[2] = {};

protected:
	using Bodies = OrblitContactSolver3D::JointBodies;
	using Step = OrblitContactSolver3D::JointStep;
	using Softness = OrblitContactSolver3D::Softness;

	// One end of the joint at the start of the step.
	struct End {
		Vector3 arm; // From the center of mass to the anchor.
		Quaternion frame; // The joint frame in the world.
		real_t inv_mass = 0.0; // Zero for a body the joint must not push.
		Basis inv_inertia;
	};

	// The joint as the substeps have left it.
	struct Pose {
		Quaternion frame[2];
		Vector3 arm[2];
		Vector3 separation; // The anchor of B minus the anchor of A.
		Quaternion relative; // The frame of B in the frame of A, on the side where it turns the short way.
	};

	// One direction the joint pushes along, and what a unit of impulse along it does to the two bodies.
	struct Row {
		Vector3 linear;
		Vector3 turn_A, turn_B; // The angular part of the direction at each body.
		Vector3 spin_A, spin_B; // Angular velocity change per unit of impulse.
		real_t mass = 0.0; // Impulse that changes the speed along the row by one. Zero for a row nothing can push.
	};

	// What one row is asked to do in a substep.
	struct Aim {
		real_t error = 0.0; // How far the row is from where it should rest.
		real_t speed = 0.0; // The speed it should move at.
		// The whole step's impulse on the row stays between these.
		real_t min_held = -FLT_MAX;
		real_t max_held = FLT_MAX;
		Softness soft;
	};

	// What a substep needs to solve one joint.
	struct Solve {
		Pose pose;
		const Step &step;
		Bodies &bodies;
	};

	// The anchor of each body in its own space.
	Transform3D frames[2];
	End ends[2];
	// The center of B minus the center of A at the start of the step.
	Vector3 delta_center;

	[[nodiscard]] Pose _pose(const Bodies &in_bodies) const;
	[[nodiscard]] Solve _begin(Bodies &out_bodies, const Step &in_step_arg) const;
	[[nodiscard]] Row _row(const Vector3 &in_linear, const Vector3 &in_turn_A, const Vector3 &in_turn_B) const;
	[[nodiscard]] Row _turn_row(const Vector3 &in_axis) const { return _row(Vector3(), in_axis, in_axis); }
	// The row's opposite. A stop at the far end of a range pushes back along it.
	[[nodiscard]] static Row _reversed(const Row &in_row_arg);
	[[nodiscard]] real_t _speed(const Row &in_row_arg, const Bodies &in_bodies) const;
	// How hard pushing along one row pushes back along another.
	[[nodiscard]] real_t _coupling(const Row &in_a_arg, const Row &in_b_arg) const;
	void _push(const Row &in_row_arg, real_t in_impulse, Bodies &out_bodies) const;

	// An axis of a joint frame, in the world.
	[[nodiscard]] static Vector3 _axis_of(const Quaternion &in_frame_arg, uint32_t in_index);
	// The row of a point on body B along in_axis, which turns with body A.
	[[nodiscard]] Row _line_row(const Pose &in_pose, const Vector3 &in_axis) const;

	// The softness of a spring with in_stiffness and in_damping, on the row's own mass.
	[[nodiscard]] static Softness _spring_of(real_t in_stiffness, real_t in_damping, const Row &in_row_arg, const Step &in_step_arg);
	// A stop keeps the impulse from pulling. Before the stop is reached, the row only keeps the bodies from crossing it.
	[[nodiscard]] static Aim _stop_aim(const Step &in_step_arg, real_t in_gap);
	// Pushes the row toward its aim and adds the push to the impulse it holds.
	void _solve_row(const Solve &in_solve, const Row &in_row_arg, const Aim &in_aim, real_t &out_held) const;
	// Holds two rows at zero error together.
	void _solve_pair(const Solve &in_solve, const Row (&in_rows)[2], const Vector2 &in_error_arg, Vector2 &out_held) const;

	// The turn rows that keep two frames from tilting apart. Twist about the free axis stays free.
	void _collinear_rows(const Pose &in_pose, uint32_t in_free, Row (&out_rows)[2]) const;
	void _solve_collinear(const Solve &in_solve, uint32_t in_free, Vector2 &out_held) const;
	void _warm_collinear(const Pose &in_pose, uint32_t in_free, const Vector2 &in_held, Bodies &out_bodies) const;

	[[nodiscard]] Vector3 _point_impulse(const Solve &in_solve, const Vector3 &in_held) const;
	void _push_point(const Pose &in_pose, const Vector3 &in_impulse, Bodies &out_bodies) const;
	// Holds the anchors together. The held impulse never grows past in_max_length.
	void _solve_point(const Solve &in_solve, Vector3 &out_held, real_t in_max_length = FLT_MAX) const;

	// The angle the frames of B has turned about frame axis in_axis relative to A.
	[[nodiscard]] static real_t _twist_of(const Quaternion &in_relative, uint32_t in_axis);

	OrblitJoint3D(OrblitBody3D *in_body_A, OrblitBody3D *in_body_B, const Transform3D &in_frame_A, const Transform3D &in_frame_B);

public:
	// An empty joint holds no bodies and never solves. The server fills one in later.
	OrblitJoint3D() :
			OrblitConstraint3D(body_pair, 0) {}

	// Fills the start state from the bodies' transforms. False when neither body can move.
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override { return true; }
	// The contact solver solves joints.
	virtual void solve(real_t in_step_arg) override {}
	virtual OrblitJoint3D *get_joint() override { return this; }

	virtual void warm_start(Bodies &out_bodies) override {}
	virtual void solve_substep(Bodies &out_bodies, const Step &in_step_arg) override {}

	void copy_settings_from(OrblitJoint3D *in_joint) {
		set_self(in_joint->get_self());
		set_priority(in_joint->get_priority());
		disable_collisions_between_bodies(in_joint->is_disabled_collisions_between_bodies());
	}

	virtual PS3DE::JointType get_type() const { return PS3DE::JOINT_TYPE_MAX; }

	virtual ~OrblitJoint3D();
};
