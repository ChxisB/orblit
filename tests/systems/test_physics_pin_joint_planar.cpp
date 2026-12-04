/**************************************************************************/
/*  test_physics_pin_joint_planar.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_pin_joint_planar)

#include "modules/modules_enabled.gen.h" // For physics 2D.

#ifdef MODULE_PHYSICS_PLANAR_ENABLED

#include "systems/physics_planar/physics_system_planar.h"

namespace TestPhysicsPinJoint2D {

TEST_CASE("[Stage][PhysicsSystem2D] A body pinned to the world hangs from the pin") {
	PhysicsSystem2D *system = PhysicsSystem2D::get_singleton();

	RID space = system->space_create();
	system->space_set_active(space, true);
	system->area_set_param(space, PS2DE::AREA_PARAM_GRAVITY, 200.0);
	system->area_set_param(space, PS2DE::AREA_PARAM_GRAVITY_VECTOR, Vector2(0, 1));

	RID circle = system->circle_shape_create();
	system->shape_set_data(circle, 4.0);
	RID body = system->body_create();
	system->body_set_space(body, space);
	system->body_add_shape(body, circle);

	// The pin is ten units left of the body and there is no second body.
	RID joint = system->joint_create();
	system->joint_make_pin(joint, Vector2(-10, 0), body);

	for (int i = 0; i < 60; i++) {
		system->step(1.0 / 60.0);
		system->flush_queries();
	}

	const Transform2D at = system->body_get_state(body, PS2DE::BODY_STATE_TRANSFORM);
	CHECK(at.get_origin().y > 1);
	CHECK(at.get_origin().distance_to(Vector2(-10, 0)) == doctest::Approx(10).epsilon(0.05));

	system->free_rid(joint);
	system->free_rid(body);
	system->free_rid(circle);
	system->free_rid(space);
}

} // namespace TestPhysicsPinJoint2D

#endif // MODULE_PHYSICS_PLANAR_ENABLED
