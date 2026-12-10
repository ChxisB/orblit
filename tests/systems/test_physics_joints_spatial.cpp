/**************************************************************************/
/*  test_physics_joints_spatial.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_joints_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/containers/local_vector.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsJointsSpatial {

// A static anchor at the origin and one rigid arm that reaches one unit along X, so a joint at the origin is a
// shoulder. The rig frees what it made, so a failed check leaves nothing behind. It owns the RIDs, so it cannot be
// copied.
class Rig final {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	LocalVector<RID> owned;
	RID anchor;

public:
	RID space;
	RID arm;
	RID joint;

	explicit Rig(real_t in_gravity_scale) {
		space = system->space_create();
		system->space_set_active(space, true);
		owned.push_back(space);

		const RID anchor_shape = system->box_shape_create();
		system->shape_set_data(anchor_shape, Vector3(0.1, 0.1, 0.1));
		owned.push_back(anchor_shape);
		const RID arm_shape = system->box_shape_create();
		system->shape_set_data(arm_shape, Vector3(1, 0.1, 0.1));
		owned.push_back(arm_shape);

		anchor = _add_body(anchor_shape, PS3DE::BODY_MODE_STATIC, Vector3());
		arm = _add_body(arm_shape, PS3DE::BODY_MODE_RIGID, Vector3(1, 0, 0));
		system->body_set_param(arm, PS3DE::BODY_PARAM_GRAVITY_SCALE, in_gravity_scale);

		joint = system->joint_create();
		owned.push_back(joint);
	}

	Rig(const Rig &) = delete;
	Rig &operator=(const Rig &) = delete;

	~Rig() {
		for (uint32_t i = owned.size(); i > 0; i--) {
			system->free_rid(owned[i - 1]);
		}
	}

	[[nodiscard]] PhysicsSystem3D *get_system() const { return system; }
	[[nodiscard]] RID get_anchor() const { return anchor; }

	void step(int in_count) {
		system->joint_disable_collisions_between_bodies(joint, true);
		for (int i = 0; i < in_count; i++) {
			system->end_sync();
			system->step(1.0 / 60.0);
			system->sync();
			system->flush_queries();
		}
	}

	[[nodiscard]] Transform3D transform() const {
		return system->body_get_state(arm, PS3DE::BODY_STATE_TRANSFORM);
	}

	[[nodiscard]] Vector3 angular_velocity() const {
		return system->body_get_state(arm, PS3DE::BODY_STATE_ANGULAR_VELOCITY);
	}

	[[nodiscard]] Vector3 linear_velocity() const {
		return system->body_get_state(arm, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	}

	// How far the arm's shoulder end has come off the origin.
	[[nodiscard]] real_t shoulder_gap() const {
		return transform().xform(Vector3(-1, 0, 0)).length();
	}

private:
	RID _add_body(RID in_shape, PS3DE::BodyMode in_mode, const Vector3 &in_at) {
		const RID body = system->body_create();
		owned.push_back(body);
		system->body_set_mode(body, in_mode);
		system->body_set_space(body, space);
		system->body_add_shape(body, in_shape);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_at));
		return body;
	}
};

// The shoulder end of the arm, in the arm's own frame.
static Transform3D shoulder_in_arm() {
	return Transform3D(Basis(), Vector3(-1, 0, 0));
}

// The angle the arm has swung about Z, from lying along +X.
static real_t swing_about_z(const Rig &in_rig) {
	const Vector3 center = in_rig.transform().origin;
	return Math::atan2(center.y, center.x);
}

TEST_CASE("[Stage][PhysicsSystem3D] A hinge keeps the arm on its pivot and in its plane") {
	Rig rig(1.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_hinge_simple(rig.joint, rig.get_anchor(), Vector3(), Vector3(0, 0, 1), rig.arm, Vector3(-1, 0, 0), Vector3(0, 0, 1));
	rig.step(240);

	CHECK(rig.shoulder_gap() < 0.01);
	CHECK(Math::abs(rig.transform().origin.z) < 0.01);
}

TEST_CASE("[Stage][PhysicsSystem3D] A hinge limit holds the arm against gravity") {
	Rig rig(1.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_hinge_simple(rig.joint, rig.get_anchor(), Vector3(), Vector3(0, 0, 1), rig.arm, Vector3(-1, 0, 0), Vector3(0, 0, 1));
	system->hinge_joint_set_param(rig.joint, PS3DE::HINGE_JOINT_LIMIT_LOWER, -0.5);
	system->hinge_joint_set_param(rig.joint, PS3DE::HINGE_JOINT_LIMIT_UPPER, 0.5);
	system->hinge_joint_set_flag(rig.joint, PS3DE::HINGE_JOINT_FLAG_USE_LIMIT, true);
	rig.step(300);

	const real_t swing = Math::abs(swing_about_z(rig));
	CHECK(swing > 0.45);
	CHECK(swing < 0.55);
	CHECK(rig.shoulder_gap() < 0.02);
}

TEST_CASE("[Stage][PhysicsSystem3D] A hinge motor reaches its target speed") {
	Rig rig(0.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_hinge_simple(rig.joint, rig.get_anchor(), Vector3(), Vector3(0, 0, 1), rig.arm, Vector3(-1, 0, 0), Vector3(0, 0, 1));
	system->hinge_joint_set_param(rig.joint, PS3DE::HINGE_JOINT_MOTOR_TARGET_VELOCITY, 2.0);
	system->hinge_joint_set_param(rig.joint, PS3DE::HINGE_JOINT_MOTOR_MAX_IMPULSE, 1000.0);
	system->hinge_joint_set_flag(rig.joint, PS3DE::HINGE_JOINT_FLAG_ENABLE_MOTOR, true);
	rig.step(60);

	CHECK(Math::abs(rig.angular_velocity().z) == doctest::Approx(2.0).epsilon(0.05));
}

TEST_CASE("[Stage][PhysicsSystem3D] A slider limit stops the arm and keeps it on its line") {
	Rig rig(0.0);
	PhysicsSystem3D *system = rig.get_system();
	system->body_set_state(rig.arm, PS3DE::BODY_STATE_TRANSFORM, Transform3D());
	system->joint_make_slider(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, Transform3D());
	system->slider_joint_set_param(rig.joint, PS3DE::SLIDER_JOINT_LINEAR_LIMIT_LOWER, 0.0);
	system->slider_joint_set_param(rig.joint, PS3DE::SLIDER_JOINT_LINEAR_LIMIT_UPPER, 1.0);
	system->body_apply_central_impulse(rig.arm, Vector3(10, 3, 0));
	rig.step(120);

	const Vector3 at = rig.transform().origin;
	CHECK(at.x < 1.05);
	CHECK(at.x > 0.9);
	CHECK(Math::abs(at.y) < 0.02);
	CHECK(Math::abs(at.z) < 0.02);
}

TEST_CASE("[Stage][PhysicsSystem3D] A cone twist keeps the swing inside its span") {
	Rig rig(1.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_cone_twist(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, shoulder_in_arm());
	system->cone_twist_joint_set_param(rig.joint, PS3DE::CONE_TWIST_JOINT_SWING_SPAN, 0.4);
	rig.step(300);

	const real_t swing = Math::abs(swing_about_z(rig));
	CHECK(swing > 0.35);
	CHECK(swing < 0.45);
	CHECK(rig.shoulder_gap() < 0.02);
}

TEST_CASE("[Stage][PhysicsSystem3D] A cone twist stops a spin about its axis at the twist span") {
	Rig rig(0.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_cone_twist(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, shoulder_in_arm());
	system->cone_twist_joint_set_param(rig.joint, PS3DE::CONE_TWIST_JOINT_TWIST_SPAN, 0.3);
	// The inertia is found on the first step, so a torque impulse before it turns nothing.
	rig.step(1);
	system->body_apply_torque_impulse(rig.arm, Vector3(0.02, 0, 0));
	rig.step(180);

	const Quaternion turn = rig.transform().basis.get_rotation_quaternion();
	const real_t twist = 2.0 * Math::atan2(turn.x, turn.w);
	CHECK(Math::abs(twist) < 0.35);
	CHECK(Math::abs(twist) > 0.25);
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom joint holds a linear limit") {
	Rig rig(0.0);
	PhysicsSystem3D *system = rig.get_system();
	system->body_set_state(rig.arm, PS3DE::BODY_STATE_TRANSFORM, Transform3D());
	system->joint_make_generic_6dof(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, Transform3D());
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_LINEAR_LOWER_LIMIT, -0.5);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_LINEAR_UPPER_LIMIT, 0.5);
	system->body_apply_central_impulse(rig.arm, Vector3(10, 0, 0));
	rig.step(120);

	const Vector3 at = rig.transform().origin;
	CHECK(at.x < 0.55);
	CHECK(at.x > 0.4);
	CHECK(at.y == doctest::Approx(0.0).epsilon(0.02));
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom linear motor reaches its target speed") {
	Rig rig(0.0);
	PhysicsSystem3D *system = rig.get_system();
	system->body_set_state(rig.arm, PS3DE::BODY_STATE_TRANSFORM, Transform3D());
	system->joint_make_generic_6dof(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, Transform3D());
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT, false);
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_MOTOR, true);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_LINEAR_MOTOR_TARGET_VELOCITY, 1.0);
	rig.step(60);

	CHECK(rig.linear_velocity().x == doctest::Approx(1.0).epsilon(0.05));
	CHECK(Math::abs(rig.linear_velocity().y) < 0.02);
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom angular limit holds the arm against gravity") {
	Rig rig(1.0);
	PhysicsSystem3D *system = rig.get_system();
	system->joint_make_generic_6dof(rig.joint, rig.get_anchor(), Transform3D(), rig.arm, shoulder_in_arm());
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_Z, PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT, true);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_Z, PS3DE::G6DOF_JOINT_ANGULAR_LOWER_LIMIT, -0.5);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_Z, PS3DE::G6DOF_JOINT_ANGULAR_UPPER_LIMIT, 0.5);
	rig.step(300);

	const real_t swing = Math::abs(swing_about_z(rig));
	CHECK(swing > 0.45);
	CHECK(swing < 0.55);
	CHECK(rig.shoulder_gap() < 0.02);
}

// Joins the arm to the anchor at the origin so it can only turn.
static void make_pivot(const Rig &in_rig, const Transform3D &in_frame_a, const Transform3D &in_frame_b) {
	in_rig.get_system()->body_set_state(in_rig.arm, PS3DE::BODY_STATE_TRANSFORM, Transform3D());
	in_rig.get_system()->joint_make_generic_6dof(in_rig.joint, in_rig.get_anchor(), in_frame_a, in_rig.arm, in_frame_b);
}

static void spring_every_turn(const Rig &in_rig, real_t in_stiffness, real_t in_damping) {
	PhysicsSystem3D *system = in_rig.get_system();
	for (const Vector3::Axis axis : { Vector3::AXIS_X, Vector3::AXIS_Y, Vector3::AXIS_Z }) {
		system->generic_6dof_joint_set_flag(in_rig.joint, axis, PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_SPRING, true);
		system->generic_6dof_joint_set_param(in_rig.joint, axis, PS3DE::G6DOF_JOINT_ANGULAR_SPRING_STIFFNESS, in_stiffness);
		system->generic_6dof_joint_set_param(in_rig.joint, axis, PS3DE::G6DOF_JOINT_ANGULAR_SPRING_DAMPING, in_damping);
	}
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom quaternion target turns the arm to that orientation") {
	const Quaternion target(Vector3(0.3, 1, -0.2).normalized(), 0.8);
	Transform3D frame_a;
	Transform3D frame_b;
	SUBCASE("Joint frames that match the bodies") {
	}
	SUBCASE("Joint frames turned away from the bodies") {
		frame_a = Transform3D(Basis(Vector3(0, 0, 1), 0.5));
		frame_b = Transform3D(Basis(Vector3(1, 0, 0), -0.4));
	}

	Rig rig(0.0);
	make_pivot(rig, frame_a, frame_b);
	spring_every_turn(rig, 20, 3);
	rig.get_system()->generic_6dof_joint_set_angular_target_rotation(rig.joint, target);
	rig.step(300);

	CHECK(rig.transform().basis.get_rotation_quaternion().angle_to(target) < 0.03);
	CHECK(rig.get_system()->generic_6dof_joint_get_angular_target_rotation(rig.joint).is_equal_approx(target));
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom equilibrium point takes the arm back from a quaternion target") {
	Rig rig(0.0);
	make_pivot(rig, Transform3D(), Transform3D());
	spring_every_turn(rig, 20, 3);
	rig.get_system()->generic_6dof_joint_set_angular_target_rotation(rig.joint, Quaternion(Vector3(0, 1, 0), 0.8));
	rig.get_system()->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_Y, PS3DE::G6DOF_JOINT_ANGULAR_SPRING_EQUILIBRIUM_POINT, 0.0);
	rig.step(300);

	CHECK(rig.transform().basis.get_rotation_quaternion().angle_to(Quaternion()) < 0.03);
	CHECK(rig.get_system()->generic_6dof_joint_get_angular_target_rotation(rig.joint).is_equal_approx(Quaternion()));
}

// The speed the arm has after a second of a motor that asks for eight turns a second.
static real_t motor_spin(real_t in_torque_limit) {
	Rig rig(0.0);
	make_pivot(rig, Transform3D(), Transform3D());
	PhysicsSystem3D *system = rig.get_system();
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_Y, PS3DE::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_MOTOR, true);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_Y, PS3DE::G6DOF_JOINT_ANGULAR_MOTOR_TARGET_VELOCITY, 8.0);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_Y, PS3DE::G6DOF_JOINT_ANGULAR_DRIVE_TORQUE_LIMIT, in_torque_limit);
	rig.step(60);
	return Math::abs(rig.angular_velocity().y);
}

// The speed the arm has after a second of a motor that asks for five meters a second.
static real_t motor_slide(real_t in_force_limit) {
	Rig rig(0.0);
	make_pivot(rig, Transform3D(), Transform3D());
	PhysicsSystem3D *system = rig.get_system();
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT, false);
	system->generic_6dof_joint_set_flag(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_FLAG_ENABLE_LINEAR_MOTOR, true);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_LINEAR_MOTOR_TARGET_VELOCITY, 5.0);
	system->generic_6dof_joint_set_param(rig.joint, Vector3::AXIS_X, PS3DE::G6DOF_JOINT_LINEAR_DRIVE_FORCE_LIMIT, in_force_limit);
	rig.step(60);
	return rig.linear_velocity().x;
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom torque limit caps the angular motor") {
	CHECK(motor_spin(1e9) > 6.0);
	CHECK(motor_spin(0.5) < 3.0);
}

TEST_CASE("[Stage][PhysicsSystem3D] A six degree of freedom force limit caps the linear motor") {
	CHECK(motor_slide(1e9) > 4.0);
	CHECK(motor_slide(2.0) < 3.0);
}

} // namespace TestPhysicsJointsSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
