/**************************************************************************/
/*  test_physics_pin_chain_spatial.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_pin_chain_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/containers/local_vector.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsPinChainSpatial {

constexpr int LINK_COUNT = 30;
constexpr real_t LINK_HALF = 0.25;

// Thirty links hang from a fixed box and a body twenty times heavier hangs from the last. A push sets it swinging.
// Returns how far apart the two ends of the worst joint are after 300 steps.
static double worst_gap(int in_iterations) {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	system->space_set_param(space, PS3DE::SPACE_PARAM_SOLVER_ITERATIONS, in_iterations);

	const RID anchor_shape = system->box_shape_create();
	system->shape_set_data(anchor_shape, Vector3(0.2, 0.2, 0.2));
	const RID link_shape = system->box_shape_create();
	system->shape_set_data(link_shape, Vector3(0.1, LINK_HALF, 0.1));
	const RID weight_shape = system->sphere_shape_create();
	system->shape_set_data(weight_shape, 0.5);

	LocalVector<RID> bodies;
	LocalVector<RID> joints;
	auto add_body = [&](RID in_shape, real_t in_y_arg, PS3DE::BodyMode in_mode, real_t in_mass) {
		const RID body = system->body_create();
		system->body_set_mode(body, in_mode);
		system->body_set_space(body, space);
		system->body_add_shape(body, in_shape);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, in_y_arg, 0)));
		if (in_mode == PS3DE::BODY_MODE_RIGID) {
			system->body_set_param(body, PS3DE::BODY_PARAM_MASS, in_mass);
		}
		bodies.push_back(body);
		return body;
	};
	auto add_pin = [&](RID in_a_arg, const Vector3 &in_in_a, RID in_b_arg, const Vector3 &in_in_b) {
		const RID joint = system->joint_create();
		system->joint_make_pin(joint, in_a_arg, in_in_a, in_b_arg, in_in_b);
		system->joint_disable_collisions_between_bodies(joint, true);
		joints.push_back(joint);
	};

	const RID anchor = add_body(anchor_shape, 20, PS3DE::BODY_MODE_STATIC, 0);
	LocalVector<RID> links;
	for (int i = 0; i < LINK_COUNT; i++) {
		links.push_back(add_body(link_shape, 19.75 - 2 * LINK_HALF * i, PS3DE::BODY_MODE_RIGID, 0.5));
	}
	const RID weight = add_body(weight_shape, 4.5, PS3DE::BODY_MODE_RIGID, 10);

	const Vector3 top(0, LINK_HALF, 0);
	const Vector3 bottom(0, -LINK_HALF, 0);
	add_pin(anchor, Vector3(), links[0], top);
	for (int i = 0; i + 1 < LINK_COUNT; i++) {
		add_pin(links[i], bottom, links[i + 1], top);
	}
	add_pin(links[LINK_COUNT - 1], bottom, weight, Vector3(0, 0.5, 0));
	system->body_apply_central_impulse(weight, Vector3(40, 0, 0));

	for (int i = 0; i < 300; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}

	double gap = 0;
	for (int i = 0; i + 1 < LINK_COUNT; i++) {
		const Transform3D upper = system->body_get_state(links[i], PS3DE::BODY_STATE_TRANSFORM);
		const Transform3D lower = system->body_get_state(links[i + 1], PS3DE::BODY_STATE_TRANSFORM);
		gap = MAX(gap, (double)upper.xform(bottom).distance_to(lower.xform(top)));
	}

	for (const RID &joint : joints) {
		system->free_rid(joint);
	}
	for (const RID &body : bodies) {
		system->free_rid(body);
	}
	system->free_rid(weight_shape);
	system->free_rid(link_shape);
	system->free_rid(anchor_shape);
	system->free_rid(space);
	return gap;
}

TEST_CASE("[Stage][PhysicsSystem3D] A heavy pendulum chain stays together") {
	CHECK(worst_gap(16) < 0.02);
}

TEST_CASE("[Stage][PhysicsSystem3D] More solver iterations do not widen a chain gap") {
	const double few = worst_gap(16);
	const double many = worst_gap(64);
	CHECK(many <= few + 0.002);
}

} // namespace TestPhysicsPinChainSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
