/**************************************************************************/
/*  test_physics_stack_spatial.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_stack_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsStackSpatial {

struct Settled {
	double top_height = 0.0;
	bool asleep = true;
};

static RID add_box(PhysicsSystem3D *in_system, const RID &in_space, const RID &in_shape, const Transform3D &in_at) {
	const RID box = in_system->body_create();
	in_system->body_set_mode(box, PS3DE::BODY_MODE_RIGID);
	in_system->body_set_space(box, in_space);
	in_system->body_add_shape(box, in_shape);
	in_system->body_set_state(box, PS3DE::BODY_STATE_TRANSFORM, in_at);
	return box;
}

// Places cubes of the given half size over a floor, then steps them.
static Settled settle(real_t in_half, const LocalVector<Transform3D> &in_starts, int in_steps) {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(40, 0.5, 40));
	const RID box_shape = system->box_shape_create();
	system->shape_set_data(box_shape, Vector3(in_half, in_half, in_half));

	const RID floor = add_box(system, space, floor_shape, Transform3D(Basis(), Vector3(0, -0.5, 0)));
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	LocalVector<RID> boxes;
	for (const Transform3D &start : in_starts) {
		boxes.push_back(add_box(system, space, box_shape, start));
	}
	for (int i = 0; i < in_steps; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}

	Settled settled;
	for (const RID &box : boxes) {
		const Transform3D at = system->body_get_state(box, PS3DE::BODY_STATE_TRANSFORM);
		settled.top_height = MAX(settled.top_height, at.origin.y + in_half);
		settled.asleep = settled.asleep && bool(system->body_get_state(box, PS3DE::BODY_STATE_SLEEPING));
		system->free_rid(box);
	}
	system->free_rid(floor);
	system->free_rid(box_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return settled;
}

TEST_CASE("[Stage][PhysicsSystem3D] A tower of ten cubes keeps its height") {
	LocalVector<Transform3D> starts;
	for (int i = 0; i < 10; i++) {
		starts.push_back(Transform3D(Basis(), Vector3(0, 0.5 + i, 0)));
	}
	const real_t height = settle(0.5, starts, 600).top_height;
	CHECK(height > 10.0 - 0.014);
	CHECK(height < 10.0 + 0.001);
}

// Small boxes dropped from a loose lattice tumble into short columns. A spring stiff enough for every pair keeps those
// columns shaking, so the pile never sleeps.
TEST_CASE("[Stage][PhysicsSystem3D] A dropped pile of small cubes falls asleep") {
	LocalVector<Transform3D> starts;
	for (int i = 0; i < 500; i++) {
		// Each box sits a little off the lattice, so the layers do not land square on each other.
		const real_t nudge_x = 0.01 * ((i * 7) % 11 - 5);
		const real_t nudge_z = 0.01 * ((i * 5) % 11 - 5);
		starts.push_back(Transform3D(Basis(), Vector3(-3.6 + 0.8 * (i % 10) + nudge_x, 1.0 + 0.8 * (i / 100), -3.6 + 0.8 * ((i / 10) % 10) + nudge_z)));
	}
	CHECK(settle(0.25, starts, 480).asleep);
}

// A cube that starts a little way into the floor, and how far it has risen after a few steps. The floor shape
// carries the shape bias and the space carries its default.
static real_t rise_from_overlap(real_t in_space_bias, real_t in_floor_shape_bias) {
	constexpr real_t HALF = 0.5;
	constexpr real_t OVERLAP = 0.01;
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	const RID space = system->space_create();
	system->space_set_active(space, true);
	system->space_set_param(space, PS3DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS, in_space_bias);
	const RID floor_shape = system->box_shape_create();
	system->shape_set_data(floor_shape, Vector3(40, 0.5, 40));
	system->shape_set_custom_solver_bias(floor_shape, in_floor_shape_bias);
	const RID box_shape = system->box_shape_create();
	system->shape_set_data(box_shape, Vector3(HALF, HALF, HALF));

	const RID floor = add_box(system, space, floor_shape, Transform3D(Basis(), Vector3(0, -0.5, 0)));
	system->body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
	const RID box = add_box(system, space, box_shape, Transform3D(Basis(), Vector3(0, HALF - OVERLAP, 0)));
	for (int i = 0; i < 4; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}
	const real_t rise = Transform3D(system->body_get_state(box, PS3DE::BODY_STATE_TRANSFORM)).origin.y - (HALF - OVERLAP);

	system->free_rid(box);
	system->free_rid(floor);
	system->free_rid(box_shape);
	system->free_rid(floor_shape);
	system->free_rid(space);
	return rise;
}

TEST_CASE("[Stage][PhysicsSystem3D] A larger contact bias pushes a sunk cube out faster") {
	const real_t none = rise_from_overlap(0.0, 0.0);
	const real_t soft = rise_from_overlap(0.2, 0.0);
	const real_t tuned = rise_from_overlap(0.8, 0.0);
	CHECK(none < 0.001);
	CHECK(soft > none + 0.001);
	CHECK(tuned > soft + 0.001);

	SUBCASE("A shape that sets its own bias overrides the space") {
		CHECK(rise_from_overlap(0.0, 0.8) == doctest::Approx(tuned));
	}
}

} // namespace TestPhysicsStackSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
