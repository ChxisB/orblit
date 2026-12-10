/**************************************************************************/
/*  test_physics_settings_spatial.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_settings_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/config/project_settings.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "tests/systems/physics_setting_override.h"

namespace TestPhysicsSettingsSpatial {

constexpr real_t STEP = 1.0 / 60.0;

TEST_CASE("[Stage][PhysicsSystem3D] Every solver and motion setting has its default") {
	const HashMap<String, Variant> defaults = {
		{ "physics/spatial/solver/contact_hertz", 30.0 },
		{ "physics/spatial/solver/contact_damping_ratio", 10.0 },
		{ "physics/spatial/solver/contact_push_speed", 3.0 },
		{ "physics/spatial/solver/joint_hertz", 60.0 },
		{ "physics/spatial/solver/joint_damping_ratio", 2.0 },
		{ "physics/spatial/solver/speculative_distance", 0.02 },
		{ "physics/spatial/solver/contact_cache_distance", 0.001 },
		{ "physics/spatial/solver/contact_cache_angle", Math::deg_to_rad(2.0) },
		{ "physics/spatial/motion_queries/recovery_iterations", 4 },
		{ "physics/spatial/motion_queries/recovery_amount", 0.4 },
		{ "physics/spatial/collisions/internal_edge_removal", true },
		{ "physics/spatial/collisions/active_edge_threshold", Math::deg_to_rad(5.0) },
		{ "physics/spatial/solver/bounce_threshold", 1.0 },
		{ "physics/spatial/continuous/movement_threshold", 0.3 },
		{ "physics/spatial/continuous/penetration", 0.01 },
		{ "physics/spatial/soft_body/point_radius", 0.05 },
	};
	for (const KeyValue<String, Variant> &setting : defaults) {
		CHECK_MESSAGE(ProjectSettings::get_singleton()->has_setting(setting.key), setting.key);
		CHECK_MESSAGE(ProjectSettings::get_singleton()->get_setting(setting.key) == setting.value, setting.key);
	}
}

// A box buried half its height in a floor, with no gravity. Only the push out of the floor moves it.
static real_t buried_box_rise(real_t in_push_speed) {
	const PhysicsSettingOverride push("physics/spatial/solver/contact_push_speed", in_push_speed);
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(10, 0.5, 10));
	const RID floor = system->body_create();
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(floor, space);
	system->body_add_shape(floor, floor_shape);
	system->body_set_state(floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));

	const RID box_shape = system->box_shape_create();
	system->shape_set_data(box_shape, Vector3(0.5, 0.5, 0.5));
	const RID box = system->body_create();
	system->body_set_mode(box, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(box, space);
	system->body_add_shape(box, box_shape);
	system->body_set_param(box, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);

	system->end_sync();
	system->step(STEP);
	system->sync();
	system->flush_queries();
	const real_t rise = system->body_get_state(box, PS3DE::BODY_STATE_TRANSFORM).operator Transform3D().origin.y;

	system->free_rid(box);
	system->free_rid(floor);
	system->free_rid(box_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return rise;
}

TEST_CASE("[Stage][PhysicsSystem3D] The contact push speed caps how fast a buried body leaves the floor") {
	const real_t slow = buried_box_rise(1.0);
	const real_t fast = buried_box_rise(3.0);

	CHECK(slow > 0.0);
	CHECK(slow <= 1.0 * STEP * 1.1);
	CHECK(fast <= 3.0 * STEP * 1.1);
	CHECK(fast > slow * 1.5);
}

// A capsule sunk a fifth of a meter into a floor, pushed out by one pass of the recovery.
static real_t recovered_distance(real_t in_amount) {
	const PhysicsSettingOverride iterations("physics/spatial/motion_queries/recovery_iterations", 1);
	const PhysicsSettingOverride amount("physics/spatial/motion_queries/recovery_amount", in_amount);
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(10, 0.5, 10));
	const RID floor = system->body_create();
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(floor, space);
	system->body_add_shape(floor, floor_shape);
	system->body_set_state(floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));

	const RID capsule_shape = system->capsule_shape_create();
	Dictionary data;
	data["radius"] = 0.4;
	data["height"] = 1.8;
	system->shape_set_data(capsule_shape, data);
	const RID capsule = system->body_create();
	system->body_set_mode(capsule, PS3DE::BODY_MODE_KINEMATIC);
	system->body_set_space(capsule, space);
	system->body_add_shape(capsule, capsule_shape);

	system->end_sync();
	system->step(STEP);
	system->sync();
	system->flush_queries();

	PS3DT::MotionResult result;
	system->body_test_motion(capsule, PS3DT::MotionParameters(Transform3D(Basis(), Vector3(0, 0.9 - 0.2, 0)), Vector3()), &result);

	system->free_rid(capsule);
	system->free_rid(floor);
	system->free_rid(capsule_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return result.travel.y;
}

TEST_CASE("[Stage][PhysicsSystem3D] The recovery amount sets how much of a sunk body one pass pushes out") {
	const real_t part = recovered_distance(0.4);
	const real_t whole = recovered_distance(1.0);

	CHECK(part == doctest::Approx(0.2 * 0.4).epsilon(0.15));
	CHECK(whole == doctest::Approx(0.2).epsilon(0.1));
}

// A ball with full bounce is fired at a floor with no gravity. Returns the fastest it moves up afterwards.
static real_t rebound_speed(real_t in_approach, real_t in_threshold) {
	const PhysicsSettingOverride threshold("physics/spatial/solver/bounce_threshold", in_threshold);
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(10, 0.5, 10));
	const RID floor = system->body_create();
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(floor, space);
	system->body_add_shape(floor, floor_shape);
	system->body_set_state(floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));

	const RID ball_shape = system->sphere_shape_create();
	system->shape_set_data(ball_shape, 0.5);
	const RID ball = system->body_create();
	system->body_set_mode(ball, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(ball, space);
	system->body_add_shape(ball, ball_shape);
	system->body_set_param(ball, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);
	system->body_set_param(ball, PS3DE::BODY_PARAM_BOUNCE, 1.0);
	system->body_set_state(ball, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, 0.7, 0)));
	system->body_set_state(ball, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(0, -in_approach, 0));

	real_t fastest_up = 0.0;
	for (int i = 0; i < 90; i++) {
		system->end_sync();
		system->step(STEP);
		system->sync();
		system->flush_queries();
		fastest_up = MAX(fastest_up, real_t(system->body_get_state(ball, PS3DE::BODY_STATE_LINEAR_VELOCITY).operator Vector3().y));
	}

	system->free_rid(ball);
	system->free_rid(floor);
	system->free_rid(ball_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return fastest_up;
}

TEST_CASE("[Stage][PhysicsSystem3D] A ball slower than the bounce threshold lands without a bounce") {
	CHECK(rebound_speed(0.5, 0.1) > 0.3);
	CHECK(rebound_speed(0.5, 1.0) < 0.05);
	CHECK(rebound_speed(3.0, 1.0) > 2.0);
}

// A small ball is fired at a thin wall at 150 m/s, which is 2.5 m a step. Returns the farthest it gets along its path.
static real_t bullet_reach(real_t in_movement_threshold, real_t in_penetration) {
	const PhysicsSettingOverride movement("physics/spatial/continuous/movement_threshold", in_movement_threshold);
	const PhysicsSettingOverride penetration("physics/spatial/continuous/penetration", in_penetration);
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID wall_shape = system->box_shape_create();
	system->shape_set_data(wall_shape, Vector3(20, 20, 0.05));
	const RID wall = system->body_create();
	system->body_set_mode(wall, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(wall, space);
	system->body_add_shape(wall, wall_shape);

	const RID ball_shape = system->sphere_shape_create();
	system->shape_set_data(ball_shape, 0.1);
	const RID ball = system->body_create();
	system->body_set_mode(ball, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(ball, space);
	system->body_add_shape(ball, ball_shape);
	system->body_set_param(ball, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);
	system->body_set_enable_continuous_collision_detection(ball, true);
	system->body_set_state(ball, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, 0, -6)));
	system->body_set_state(ball, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(0, 0, 150));

	real_t farthest = -1000.0;
	for (int i = 0; i < 30; i++) {
		system->end_sync();
		system->step(STEP);
		system->sync();
		system->flush_queries();
		farthest = MAX(farthest, real_t(system->body_get_state(ball, PS3DE::BODY_STATE_TRANSFORM).operator Transform3D().origin.z));
	}

	system->free_rid(ball);
	system->free_rid(wall);
	system->free_rid(ball_shape);
	system->free_rid(wall_shape);
	system->free_rid(space);
	return farthest;
}

TEST_CASE("[Stage][PhysicsSystem3D] The continuous movement threshold decides which fast bodies are checked") {
	CHECK(bullet_reach(0.3, 0.01) < 0.0);
	CHECK(bullet_reach(1000.0, 0.01) > 1.0);
}

TEST_CASE("[Stage][PhysicsSystem3D] The continuous penetration sets how far into a wall a fast body is stopped") {
	const real_t shallow = bullet_reach(0.3, 0.01);
	const real_t deep = bullet_reach(0.3, 0.5);

	CHECK(deep > shallow + 0.03);
}

} // namespace TestPhysicsSettingsSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
