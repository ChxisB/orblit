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

	[[nodiscard]] Pose _pose(const Bodies &p_bodies) const;
	[[nodiscard]] Solve _begin(Bodies &r_bodies, const Step &p_step) const;
	[[nodiscard]] Row _row(const Vector3 &p_linear, const Vector3 &p_turn_A, const Vector3 &p_turn_B) const;
	[[nodiscard]] Row _turn_row(const Vector3 &p_axis) const { return _row(Vector3(), p_axis, p_axis); }
	// The row's opposite. A stop at the far end of a range pushes back along it.
	[[nodiscard]] static Row _reversed(const Row &p_row);
	[[nodiscard]] real_t _speed(const Row &p_row, const Bodies &p_bodies) const;
	// How hard pushing along one row pushes back along another.
	[[nodiscard]] real_t _coupling(const Row &p_a, const Row &p_b) const;
	void _push(const Row &p_row, real_t p_impulse, Bodies &r_bodies) const;

	// An axis of a joint frame, in the world.
	[[nodiscard]] static Vector3 _axis_of(const Quaternion &p_frame, uint32_t p_index);
	// The row of a point on body B along p_axis, which turns with body A.
	[[nodiscard]] Row _line_row(const Pose &p_pose, const Vector3 &p_axis) const;

	// The softness of a spring with p_stiffness and p_damping, on the row's own mass.
	[[nodiscard]] static Softness _spring_of(real_t p_stiffness, real_t p_damping, const Row &p_row, const Step &p_step);
	// A stop keeps the impulse from pulling. Before the stop is reached, the row only keeps the bodies from crossing it.
	[[nodiscard]] static Aim _stop_aim(const Step &p_step, real_t p_gap);
	// Pushes the row toward its aim and adds the push to the impulse it holds.
	void _solve_row(const Solve &p_solve, const Row &p_row, const Aim &p_aim, real_t &r_held) const;
	// Holds two rows at zero error together.
	void _solve_pair(const Solve &p_solve, const Row (&p_rows)[2], const Vector2 &p_error, Vector2 &r_held) const;

	// The turn rows that keep two frames from tilting apart. Twist about the free axis stays free.
	void _collinear_rows(const Pose &p_pose, uint32_t p_free, Row (&r_rows)[2]) const;
	void _solve_collinear(const Solve &p_solve, uint32_t p_free, Vector2 &r_held) const;
	void _warm_collinear(const Pose &p_pose, uint32_t p_free, const Vector2 &p_held, Bodies &r_bodies) const;

	[[nodiscard]] Vector3 _point_impulse(const Solve &p_solve, const Vector3 &p_held) const;
	void _push_point(const Pose &p_pose, const Vector3 &p_impulse, Bodies &r_bodies) const;
	// Holds the anchors together. The held impulse never grows past p_max_length.
	void _solve_point(const Solve &p_solve, Vector3 &r_held, real_t p_max_length = FLT_MAX) const;

	// The angle the frames of B has turned about frame axis p_axis relative to A.
	[[nodiscard]] static real_t _twist_of(const Quaternion &p_relative, uint32_t p_axis);

	OrblitJoint3D(OrblitBody3D *p_body_A, OrblitBody3D *p_body_B, const Transform3D &p_frame_A, const Transform3D &p_frame_B);

public:
	// An empty joint holds no bodies and never solves. The server fills one in later.
	OrblitJoint3D() :
			OrblitConstraint3D(body_pair, 0) {}

	// Fills the start state from the bodies' transforms. False when neither body can move.
	virtual bool setup(real_t p_step) override;
	virtual bool pre_solve(real_t p_step) override { return true; }
	// The contact solver solves joints.
	virtual void solve(real_t p_step) override {}
	virtual OrblitJoint3D *get_joint() override { return this; }

	virtual void warm_start(Bodies &r_bodies) override {}
	virtual void solve_substep(Bodies &r_bodies, const Step &p_step) override {}

	void copy_settings_from(OrblitJoint3D *p_joint) {
		set_self(p_joint->get_self());
		set_priority(p_joint->get_priority());
		disable_collisions_between_bodies(p_joint->is_disabled_collisions_between_bodies());
	}

	virtual PS3DE::JointType get_type() const { return PS3DE::JOINT_TYPE_MAX; }

	virtual ~OrblitJoint3D();
};
