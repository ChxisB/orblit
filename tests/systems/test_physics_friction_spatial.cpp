/**************************************************************************/
/*  test_physics_friction_spatial.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_friction_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsFrictionSpatial {

constexpr real_t START_SPEED = 4.0;
constexpr int STEPS = 30;

// A box slides across a floor from the given heading. Returns its speed after half a second.
static double speed_after_sliding(const Vector3 &in_heading) {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);

	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(40, 0.5, 40));
	const RID box_shape = system->box_shape_create();
	system->shape_set_data(box_shape, Vector3(0.5, 0.5, 0.5));

	const RID floor = system->body_create();
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	system->body_set_space(floor, space);
	system->body_add_shape(floor, floor_shape);
	system->body_set_state(floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));
	system->body_set_param(floor, PS3DE::BODY_PARAM_FRICTION, 0.5);

	const RID box = system->body_create();
	system->body_set_mode(box, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(box, space);
	system->body_add_shape(box, box_shape);
	system->body_set_state(box, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, 0.5, 0)));
	system->body_set_param(box, PS3DE::BODY_PARAM_FRICTION, 0.5);
	// The space's damping would slow the box as well, so friction alone is measured.
	system->body_set_param(box, PS3DE::BODY_PARAM_LINEAR_DAMP_MODE, PS3DE::BODY_DAMP_MODE_REPLACE);
	system->body_set_param(box, PS3DE::BODY_PARAM_LINEAR_DAMP, 0.0);
	system->body_set_state(box, PS3DE::BODY_STATE_LINEAR_VELOCITY, in_heading.normalized() * START_SPEED);

	for (int i = 0; i < STEPS; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}

	const Vector3 velocity = system->body_get_state(box, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	const double speed = Vector2(velocity.x, velocity.z).length();

	system->free_rid(box);
	system->free_rid(floor);
	system->free_rid(box_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return speed;
}

TEST_CASE("[Stage][PhysicsSystem3D] Friction slows a sliding box by about the coefficient times gravity") {
	const double speed = speed_after_sliding(Vector3(1, 0, 0));
	const double expected = START_SPEED - 0.5 * 9.8 * STEPS / 60.0;
	CHECK(speed == doctest::Approx(expected).epsilon(0.01));
}

TEST_CASE("[Stage][PhysicsSystem3D] Friction does not depend on the sliding direction") {
	const double along_x = speed_after_sliding(Vector3(1, 0, 0));
	const double along_diagonal = speed_after_sliding(Vector3(1, 0, 1));
	const double along_z = speed_after_sliding(Vector3(0, 0, 1));
	CHECK(along_diagonal == doctest::Approx(along_x).epsilon(0.02));
	CHECK(along_z == doctest::Approx(along_x).epsilon(0.02));
}

} // namespace TestPhysicsFrictionSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
