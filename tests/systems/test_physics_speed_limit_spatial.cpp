/**************************************************************************/
/*  test_physics_speed_limit_spatial.cpp                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_speed_limit_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsSpeedLimitSpatial {

static RID make_body(PhysicsSystem3D *in_system, const RID &in_space, const RID &in_shape, PS3DE::BodyMode in_mode) {
	const RID body = in_system->body_create();
	in_system->body_set_mode(body, in_mode);
	in_system->body_set_space(body, in_space);
	in_system->body_add_shape(body, in_shape);
	in_system->body_set_param(body, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);
	return body;
}

static void step_once(PhysicsSystem3D *in_system) {
	in_system->end_sync();
	in_system->step(1.0 / 60.0);
	in_system->sync();
	in_system->flush_queries();
}

TEST_CASE("[Stage][PhysicsSystem3D] A rigid body thrown too fast is cut to the speed limit") {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	const RID sphere = system->sphere_shape_create();
	system->shape_set_data(sphere, 0.5);
	const RID body = make_body(system, space, sphere, PS3DE::BODY_MODE_RIGID);
	system->body_set_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(20000, 0, 0));
	system->body_set_state(body, PS3DE::BODY_STATE_ANGULAR_VELOCITY, Vector3(0, 2000, 0));

	step_once(system);

	const Vector3 linear = system->body_get_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	const Vector3 angular = system->body_get_state(body, PS3DE::BODY_STATE_ANGULAR_VELOCITY);
	CHECK(linear.length() == doctest::Approx(500.0));
	CHECK(angular.length() == doctest::Approx(15.0 * Math::PI));

	system->free_rid(body);
	system->free_rid(sphere);
	system->free_rid(space);
}

TEST_CASE("[Stage][PhysicsSystem3D] A kinematic body keeps the speed it moves at") {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	const RID sphere = system->sphere_shape_create();
	system->shape_set_data(sphere, 0.5);
	const RID body = make_body(system, space, sphere, PS3DE::BODY_MODE_KINEMATIC);
	system->body_set_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(2000, 0, 0));

	step_once(system);

	const Vector3 linear = system->body_get_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	CHECK(linear.x == doctest::Approx(2000));

	system->free_rid(body);
	system->free_rid(sphere);
	system->free_rid(space);
}

} // namespace TestPhysicsSpeedLimitSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
