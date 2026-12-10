/**************************************************************************/
/*  test_physics_soft_body_spatial.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_soft_body_spatial)

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. Needed for the module enabled macros.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "modules/physics/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsSoftBodySpatial {

constexpr int SIDE = 24;
constexpr real_t SIZE = 1.5;
constexpr real_t BOX_TOP = 0.5;

struct Landing {
	int through_box = 0;
	double lowest = 0.0;
};

// Two triangles a cell over a flat grid in the x and y plane. Index is row times SIDE plus column.
static void make_sheet(Vector<int> &out_indices, Vector<Vector3> &out_vertices) {
	for (int row = 0; row < SIDE; row++) {
		for (int col = 0; col < SIDE; col++) {
			out_vertices.push_back(Vector3(col, -row, 0) * (SIZE / (SIDE - 1)));
		}
	}
	for (int row = 0; row + 1 < SIDE; row++) {
		for (int col = 0; col + 1 < SIDE; col++) {
			const int top_left = row * SIDE + col;
			const int bottom_left = top_left + SIDE;
			for (const int corner : { top_left, bottom_left, top_left + 1, top_left + 1, bottom_left, bottom_left + 1 }) {
				out_indices.push_back(corner);
			}
		}
	}
}

static RID add_static_box(OrblitPhysicsSystem3D *in_system, RID in_space, const Vector3 &in_half, const Vector3 &in_at, Vector<RID> &out_owned) {
	const RID shape = in_system->box_shape_create();
	in_system->shape_set_data(shape, in_half);
	const RID body = in_system->body_create();
	in_system->body_set_mode(body, PS3DE::BODY_MODE_STATIC);
	in_system->body_set_space(body, in_space);
	in_system->body_add_shape(body, shape);
	in_system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_at));
	out_owned.push_back(body);
	out_owned.push_back(shape);
	return body;
}

// Lays a flat sheet over a box at in_box_at and steps for three seconds.
static Landing drop_on_box(const Vector3 &in_box_at) {
	OrblitPhysicsSystem3D *system = heap_new(OrblitPhysicsSystem3D(false));
	system->init();
	system->set_active(true);
	const RID space = system->space_create();
	system->space_set_active(space, true);

	Vector<RID> owned;
	add_static_box(system, space, Vector3(40, 0.5, 40), Vector3(0, -0.5, 0), owned);
	add_static_box(system, space, Vector3(0.5, BOX_TOP / 2, 0.5), in_box_at + Vector3(0, BOX_TOP / 2, 0), owned);

	Vector<int> indices;
	Vector<Vector3> vertices;
	make_sheet(indices, vertices);
	const RID cloth = system->soft_body_create();
	system->soft_body_set_space(cloth, space);
	system->soft_body_set_trimesh(cloth, indices, vertices);
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	system->soft_body_set_transform(cloth, Transform3D(lay_flat, in_box_at + Vector3(-SIZE / 2, 1.5, -SIZE / 2)));

	for (int i = 0; i < 180; i++) {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}

	Landing landing;
	landing.lowest = 1e9;
	for (int i = 0; i < SIDE * SIDE; i++) {
		const Vector3 point = system->soft_body_get_point_global_position(cloth, i) - in_box_at;
		landing.lowest = MIN(landing.lowest, (double)point.y);
		landing.through_box += (Math::abs(point.x) < 0.45 && Math::abs(point.z) < 0.45 && point.y < BOX_TOP - 0.02) ? 1 : 0;
	}

	system->free_rid(cloth);
	for (const RID &rid : owned) {
		system->free_rid(rid);
	}
	system->free_rid(space);
	system->finish();
	heap_delete(system);
	return landing;
}

// The nodes are in world space. A box that moved them again once more put the sheet in the wrong place in the broad
// phase, so it fell through everything that was not at the origin.
TEST_CASE("[Stage][PhysicsSystem3D] A sheet lands on a box wherever the box is") {
	for (const Vector3 &box_at : { Vector3(), Vector3(7, 0, -4) }) {
		const Landing landing = drop_on_box(box_at);
		CHECK_MESSAGE(landing.through_box == 0, vformat("Box at %s.", box_at));
		CHECK_MESSAGE(landing.lowest > -0.05, vformat("Box at %s.", box_at));
	}
}

} // namespace TestPhysicsSoftBodySpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
