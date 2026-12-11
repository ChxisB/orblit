/**************************************************************************/
/*  test_physics_mass_spatial.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_mass_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsMassSpatial {

TEST_CASE("[Stage][PhysicsSystem3D] An impulse after a mass change uses the new mass") {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();

	RID space = system->space_create();
	system->space_set_active(space, true);
	RID sphere = system->sphere_shape_create();
	system->shape_set_data(sphere, 0.5);

	RID body = system->body_create();
	system->body_set_mode(body, PS3DE::BODY_MODE_RIGID);
	system->body_set_space(body, space);
	system->body_add_shape(body, sphere);
	system->body_set_param(body, PS3DE::BODY_PARAM_GRAVITY_SCALE, 0.0);
	system->body_set_param(body, PS3DE::BODY_PARAM_MASS, 10.0);
	system->body_apply_central_impulse(body, Vector3(20, 0, 0));

	const Vector3 velocity = system->body_get_state(body, PS3DE::BODY_STATE_LINEAR_VELOCITY);
	CHECK(velocity.x == doctest::Approx(2));

	system->free_rid(body);
	system->free_rid(sphere);
	system->free_rid(space);
}

} // namespace TestPhysicsMassSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
