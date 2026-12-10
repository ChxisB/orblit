/**************************************************************************/
/*  test_physics_ray_nearest_spatial.cpp                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_ray_nearest_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/math/random_pcg.h"
#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsRayNearestSpatial {

static real_t _between(RandomPCG &in_rng, real_t in_low, real_t in_high) {
	return in_rng.random(in_low, in_high);
}

// The fraction along from to to where the segment enters the box, or 2 for a miss.
static real_t _entry(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_centre, const Vector3 &in_half) {
	real_t t_min = 0;
	real_t t_max = 1;
	for (int axis = 0; axis < 3; axis++) {
		const real_t length = in_to[axis] - in_from[axis];
		const real_t lo = in_centre[axis] - in_half[axis] - in_from[axis];
		const real_t hi = in_centre[axis] + in_half[axis] - in_from[axis];
		if (length == 0) {
			if (lo > 0 || hi < 0) {
				return 2;
			}
			continue;
		}
		t_min = MAX(t_min, MIN(lo / length, hi / length));
		t_max = MIN(t_max, MAX(lo / length, hi / length));
	}
	return t_min <= t_max ? t_min : 2;
}

TEST_CASE("[Stage][PhysicsSystem3D] A ray finds the nearest box, the same one a scan of every box finds") {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	RID space = system->space_create();
	system->space_set_active(space, true);

	// Static and kinematic boxes sit in the two broad phase trees.
	constexpr int BOX_COUNT = 600;
	RandomPCG rng(7);
	LocalVector<RID> shapes;
	LocalVector<RID> bodies;
	LocalVector<Vector3> centers;
	LocalVector<Vector3> halves;
	for (int i = 0; i < BOX_COUNT; i++) {
		const Vector3 half(_between(rng, 0.2, 2), _between(rng, 0.2, 2), _between(rng, 0.2, 2));
		const Vector3 center(_between(rng, -20, 20), _between(rng, -20, 20), _between(rng, -20, 20));
		const RID shape = system->box_shape_create();
		system->shape_set_data(shape, half);
		const RID body = system->body_create();
		system->body_set_mode(body, i % 2 ? PS3DE::BODY_MODE_STATIC : PS3DE::BODY_MODE_KINEMATIC);
		system->body_set_space(body, space);
		system->body_add_shape(body, shape);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), center));
		shapes.push_back(shape);
		bodies.push_back(body);
		centers.push_back(center);
		halves.push_back(half);
	}
	system->step(1.0 / 60.0);
	system->flush_queries();

	PhysicsDirectSpaceState3D *state = system->space_get_direct_state(space);
	REQUIRE(state != nullptr);

	int hits = 0;
	int wrong = 0;
	for (int ray_index = 0; ray_index < 10000; ray_index++) {
		const Vector3 from = Vector3(_between(rng, -1, 1), _between(rng, -1, 1), _between(rng, -1, 1)).normalized() * 60;
		const Vector3 to = from + (Vector3(_between(rng, -25, 25), _between(rng, -25, 25), _between(rng, -25, 25)) - from) * 1.5;

		real_t nearest = 2;
		for (int i = 0; i < BOX_COUNT; i++) {
			nearest = MIN(nearest, _entry(from, to, centers[i], halves[i]));
		}

		PS3DT::RayParameters ray;
		ray.from = from;
		ray.to = to;
		PS3DT::RayResult result;
		const bool hit = state->intersect_ray(ray, result);
		hits += hit ? 1 : 0;
		if (hit != (nearest <= 1) || (hit && result.position.distance_to(from + (to - from) * nearest) > 1e-2)) {
			wrong++;
		}
	}
	CHECK_MESSAGE(hits > 1000, "Too few rays hit for the comparison to mean much.");
	CHECK(wrong == 0);

	for (const RID &body : bodies) {
		system->free_rid(body);
	}
	for (const RID &shape : shapes) {
		system->free_rid(shape);
	}
	system->free_rid(space);
}

} // namespace TestPhysicsRayNearestSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
