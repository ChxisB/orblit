/**************************************************************************/
/*  test_physics_soft_body_spatial.cpp                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_soft_body_spatial)

#include "modules/modules_enabled.gen.h" // IWYU pragma: keep. Needed for the module enabled macros.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "tests/systems/physics_setting_override.h"

#include "modules/physics/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsSoftBodySpatial {

constexpr int SIDE = 24;
constexpr real_t SIZE = 1.5;
constexpr real_t BOX_TOP = 0.5;

struct Landing {
	int through_box = 0;
	double lowest = 0.0;
	double stretch = 0.0;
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

// A system with one space, and what the tests put in it. Soft bodies go first, then bodies, then shapes, then the space.
struct Scene {
	OrblitPhysicsSystem3D *system = heap_new(OrblitPhysicsSystem3D(false));
	RID space;
	Vector<RID> soft_bodies;
	Vector<RID> owned;

	Scene() {
		system->init();
		system->set_active(true);
		space = system->space_create();
		system->space_set_active(space, true);
	}

	RID add_sheet(const Transform3D &in_transform) {
		Vector<int> indices;
		Vector<Vector3> vertices;
		make_sheet(indices, vertices);
		const RID cloth = system->soft_body_create();
		system->soft_body_set_space(cloth, space);
		system->soft_body_set_trimesh(cloth, indices, vertices);
		system->soft_body_set_transform(cloth, in_transform);
		soft_bodies.push_back(cloth);
		return cloth;
	}

	RID add_ball(real_t in_radius, real_t in_mass, const Vector3 &in_at) {
		const RID shape = system->sphere_shape_create();
		system->shape_set_data(shape, in_radius);
		const RID body = system->body_create();
		system->body_set_mode(body, PS3DE::BODY_MODE_RIGID);
		system->body_set_space(body, space);
		system->body_add_shape(body, shape);
		system->body_set_param(body, PS3DE::BODY_PARAM_MASS, in_mass);
		system->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_at));
		owned.push_back(body);
		owned.push_back(shape);
		return body;
	}

	void run(int in_steps) {
		for (int i = 0; i < in_steps; i++) {
			system->end_sync();
			system->step(1.0 / 60.0);
			system->sync();
			system->flush_queries();
		}
	}

	Vector3 point(RID in_cloth, int in_index) const { return system->soft_body_get_point_global_position(in_cloth, in_index); }

	~Scene() {
		for (const RID &rid : soft_bodies) {
			system->free_rid(rid);
		}
		for (const RID &rid : owned) {
			system->free_rid(rid);
		}
		system->free_rid(space);
		system->finish();
		heap_delete(system);
	}
};

// The longest edge of the sheet against its rest length, as a ratio above one.
static double worst_stretch(const Scene &in_scene_arg, RID in_cloth) {
	double worst = 0.0;
	for (int row = 0; row < SIDE; row++) {
		for (int col = 0; col < SIDE; col++) {
			const Vector3 here = in_scene_arg.point(in_cloth, row * SIDE + col);
			if (col + 1 < SIDE) {
				worst = MAX(worst, here.distance_to(in_scene_arg.point(in_cloth, row * SIDE + col + 1)) / (SIZE / (SIDE - 1)) - 1.0);
			}
			if (row + 1 < SIDE) {
				worst = MAX(worst, here.distance_to(in_scene_arg.point(in_cloth, (row + 1) * SIDE + col)) / (SIZE / (SIDE - 1)) - 1.0);
			}
		}
	}
	return worst;
}

// Lays a flat sheet over a box at in_box_at and steps for three seconds.
static Landing drop_on_box(const Vector3 &in_box_at) {
	Scene scene;
	add_static_box(scene.system, scene.space, Vector3(40, 0.5, 40), Vector3(0, -0.5, 0), scene.owned);
	add_static_box(scene.system, scene.space, Vector3(0.5, BOX_TOP / 2, 0.5), in_box_at + Vector3(0, BOX_TOP / 2, 0), scene.owned);
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	const RID cloth = scene.add_sheet(Transform3D(lay_flat, in_box_at + Vector3(-SIZE / 2, 1.5, -SIZE / 2)));
	scene.run(180);

	Landing landing;
	landing.lowest = 1e9;
	for (int i = 0; i < SIDE * SIDE; i++) {
		const Vector3 point = scene.point(cloth, i) - in_box_at;
		landing.lowest = MIN(landing.lowest, (double)point.y);
		landing.through_box += (Math::abs(point.x) < 0.45 && Math::abs(point.z) < 0.45 && point.y < BOX_TOP - 0.02) ? 1 : 0;
	}
	landing.stretch = worst_stretch(scene, cloth);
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

// Short substeps and a push out of the surface in each of them keep a sheet from stretching over a box edge.
TEST_CASE("[Stage][PhysicsSystem3D] A sheet over a box edge keeps its length") {
	const Landing landing = drop_on_box(Vector3());
	CHECK(landing.stretch < 0.15);
}

TEST_CASE("[Stage][PhysicsSystem3D] A hanging sheet keeps its length") {
	Scene scene;
	const RID cloth = scene.add_sheet(Transform3D(Basis(), Vector3(0, 3, 0)));
	for (int col = 0; col < SIDE; col++) {
		scene.system->soft_body_pin_point(cloth, col, true);
	}
	scene.run(240);
	CHECK(worst_stretch(scene, cloth) < 0.1);
}

TEST_CASE("[Stage][PhysicsSystem3D] A sheet on a box comes to rest") {
	Scene scene;
	add_static_box(scene.system, scene.space, Vector3(40, 0.5, 40), Vector3(0, -0.5, 0), scene.owned);
	add_static_box(scene.system, scene.space, Vector3(0.5, BOX_TOP / 2, 0.5), Vector3(0, BOX_TOP / 2, 0), scene.owned);
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	const RID cloth = scene.add_sheet(Transform3D(lay_flat, Vector3(-SIZE / 2, 1.5, -SIZE / 2)));
	scene.run(360);

	LocalVector<Vector3> before;
	for (int i = 0; i < SIDE * SIDE; i++) {
		before.push_back(scene.point(cloth, i));
	}
	scene.run(1);
	double fastest = 0.0;
	for (int i = 0; i < SIDE * SIDE; i++) {
		fastest = MAX(fastest, (double)before[i].distance_to(scene.point(cloth, i)) * 60.0);
	}
	CHECK(fastest < 0.25);
}

// The height of the middle of a sheet that has settled on a box, for a point radius.
static double resting_height(real_t in_point_radius) {
	const PhysicsSettingOverride radius("physics/spatial/soft_body/point_radius", in_point_radius);
	Scene scene;
	add_static_box(scene.system, scene.space, Vector3(40, 0.5, 40), Vector3(0, -0.5, 0), scene.owned);
	add_static_box(scene.system, scene.space, Vector3(0.5, BOX_TOP / 2, 0.5), Vector3(0, BOX_TOP / 2, 0), scene.owned);
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	const RID cloth = scene.add_sheet(Transform3D(lay_flat, Vector3(-SIZE / 2, 1.5, -SIZE / 2)));
	scene.run(360);
	return scene.point(cloth, (SIDE / 2) * SIDE + SIDE / 2).y;
}

TEST_CASE("[Stage][PhysicsSystem3D] A sheet rests a point radius above the box under it") {
	const double thin = resting_height(0.02);
	const double thick = resting_height(0.12);

	CHECK(thin == doctest::Approx(BOX_TOP + 0.02).epsilon(0.1));
	CHECK(thick - thin == doctest::Approx(0.1).epsilon(0.3));
}

// The sheet is pinned all round, like a drum skin. A body that moves gets the impulse contact, which only holds a ball
// that is light against the sheet.
TEST_CASE("[Stage][PhysicsSystem3D] A light ball stays on a pinned sheet") {
	Scene scene;
	const Basis lay_flat(Vector3(1, 0, 0), -Math::PI / 2);
	const RID cloth = scene.add_sheet(Transform3D(lay_flat, Vector3(-SIZE / 2, 1.0, -SIZE / 2)));
	for (int i = 0; i < SIDE; i++) {
		for (const int index : { i, (SIDE - 1) * SIDE + i, i * SIDE, i * SIDE + SIDE - 1 }) {
			scene.system->soft_body_pin_point(cloth, index, true);
		}
	}
	const RID ball = scene.add_ball(0.15, 0.05, Vector3(0, 1.6, 0));
	scene.run(300);

	double lowest = 1e9;
	for (int i = 0; i < SIDE * SIDE; i++) {
		lowest = MIN(lowest, (double)scene.point(cloth, i).y);
	}
	const real_t ball_y = scene.system->body_get_state(ball, PS3DE::BODY_STATE_TRANSFORM).operator Transform3D().origin.y;
	CHECK_MESSAGE(ball_y > lowest, vformat("The ball is at %s and the sheet's lowest point is %s.", ball_y, lowest));
}

} // namespace TestPhysicsSoftBodySpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
