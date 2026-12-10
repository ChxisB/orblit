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

// Hangs the given number of short chains side by side, pushes the last link of each and steps them. Returns where the
// last link of the first chain ends up. The chains share no body, so the count must not change the answer.
static Vector3 first_chain_end(int in_chain_count) {
	constexpr int LINKS = 6;
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	const RID anchor_shape = system->box_shape_create();
	system->shape_set_data(anchor_shape, Vector3(0.2, 0.2, 0.2));
	const RID link_shape = system->box_shape_create();
	system->shape_set_data(link_shape, Vector3(0.1, LINK_HALF, 0.1));

	LocalVector<RID> bodies;
	LocalVector<RID> joints;
	auto add_body = [&](RID in_shape, const Vector3 &in_at, PS3DE::BodyMode in_mode) {
		const RID body = system->body_create();
		system->body_set_mode(body, in_mode);
		system->body_set_space(body, space);
		system->body_add_shape(body, in_shape);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_at));
		bodies.push_back(body);
		return body;
	};

	RID first_end;
	for (int chain = 0; chain < in_chain_count; chain++) {
		const real_t x = 3 * chain;
		RID above = add_body(anchor_shape, Vector3(x, 10, 0), PS3DE::BODY_MODE_STATIC);
		Vector3 hold;
		for (int i = 0; i < LINKS; i++) {
			const RID link = add_body(link_shape, Vector3(x, 9.75 - 2 * LINK_HALF * i, 0), PS3DE::BODY_MODE_RIGID);
			const RID joint = system->joint_create();
			system->joint_make_pin(joint, above, hold, link, Vector3(0, LINK_HALF, 0));
			joints.push_back(joint);
			hold = Vector3(0, -LINK_HALF, 0);
			above = link;
		}
		system->body_apply_central_impulse(above, Vector3(2, 0, 0));
		first_end = chain == 0 ? above : first_end;
	}

	for (int i = 0; i < 60; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}
	const Vector3 end = Transform3D(system->body_get_state(first_end, PS3DE::BODY_STATE_TRANSFORM)).origin;

	// A joint goes before the bodies it joins.
	for (const RID &joint : joints) {
		system->free_rid(joint);
	}
	for (const RID &body : bodies) {
		system->free_rid(body);
	}
	system->free_rid(link_shape);
	system->free_rid(anchor_shape);
	system->free_rid(space);
	return end;
}

TEST_CASE("[Stage][PhysicsSystem3D] Joints solved on many threads move a chain as a lone chain moves") {
	const Vector3 alone = first_chain_end(1);
	const Vector3 crowd = first_chain_end(120);
	CHECK(alone.distance_to(crowd) < 1e-5);
	// The swing is past its first turn by now, so which side the end is on depends on the platform's rounding. Hanging
	// straight down puts it at zero, so any other value shows the push moved the chain.
	CHECK(Math::abs(alone.x) > 0.01);
}

} // namespace TestPhysicsPinChainSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
