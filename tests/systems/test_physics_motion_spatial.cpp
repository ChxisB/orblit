/**************************************************************************/
/*  test_physics_motion_spatial.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_motion_spatial)

#include "modules/modules_enabled.gen.h" // For physics 3D.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "systems/physics_spatial/physics_system_spatial.h"

namespace TestPhysicsMotionSpatial {

constexpr real_t CHARACTER_RADIUS = 0.4;
constexpr real_t CHARACTER_HEIGHT = 1.8;
constexpr real_t WALL_X = 5.0;

// A world with a floor whose top is at y = 0 and a wall whose face is at x = WALL_X, or a triangle grid instead of the floor.
struct World {
	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	RID space;
	RID character;
	RID character_shape;
	LocalVector<RID> shapes;
	LocalVector<RID> fixed_bodies;

	void add_static(const RID &in_shape) {
		const RID body = system->body_create();
		system->body_set_mode(body, PS3DE::BODY_MODE_STATIC);
		system->body_set_space(body, space);
		system->body_add_shape(body, in_shape);
		shapes.push_back(in_shape);
		fixed_bodies.push_back(body);
	}

	void add_box(const Vector3 &in_half, const Vector3 &in_center) {
		const RID shape = system->box_shape_create();
		system->shape_set_data(shape, in_half);
		add_static(shape);
		system->body_set_state(fixed_bodies[fixed_bodies.size() - 1], PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), in_center));
	}

	void add_grid(int in_cells) {
		PackedVector3Array faces;
		for (int row = 0; row < in_cells; row++) {
			for (int col = 0; col < in_cells; col++) {
				const Vector3 a(col, 0, row);
				const Vector3 b(col + 1, 0, row);
				const Vector3 c(col, 0, row + 1);
				const Vector3 d(col + 1, 0, row + 1);
				for (const Vector3 &corner : { a, b, c, b, d, c }) {
					faces.push_back(corner);
				}
			}
		}
		const RID shape = system->concave_polygon_shape_create();
		Dictionary data;
		data["faces"] = faces;
		data["backface_collision"] = true;
		system->shape_set_data(shape, data);
		add_static(shape);
	}

	World() {
		space = system->space_create();
		system->space_set_active(space, true);
		character_shape = system->capsule_shape_create();
		Dictionary data;
		data["radius"] = CHARACTER_RADIUS;
		data["height"] = CHARACTER_HEIGHT;
		system->shape_set_data(character_shape, data);
		character = system->body_create();
		system->body_set_mode(character, PS3DE::BODY_MODE_KINEMATIC);
		system->body_set_space(character, space);
		system->body_add_shape(character, character_shape);
	}

	void settle() {
		system->end_sync();
		system->step(1.0 / 60.0);
		system->sync();
		system->flush_queries();
	}

	PS3DT::MotionResult test_motion(const Vector3 &in_from, const Vector3 &in_motion, bool &out_hit) {
		PS3DT::MotionResult result;
		out_hit = system->body_test_motion(character, PS3DT::MotionParameters(Transform3D(Basis(), in_from), in_motion), &result);
		return result;
	}

	~World() {
		system->free_rid(character);
		for (const RID &body : fixed_bodies) {
			system->free_rid(body);
		}
		system->free_rid(character_shape);
		for (const RID &shape : shapes) {
			system->free_rid(shape);
		}
		system->free_rid(space);
	}
};

TEST_CASE("[Stage][PhysicsSystem3D] A character that drops onto a floor stops on its surface") {
	World world;
	world.add_box(Vector3(20, 0.5, 20), Vector3(0, -0.5, 0));
	world.settle();

	bool hit = false;
	const PS3DT::MotionResult result = world.test_motion(Vector3(0, 2.0, 0), Vector3(0, -3.0, 0), hit);

	REQUIRE(hit);
	REQUIRE(result.collision_count > 0);
	CHECK(result.travel.y == doctest::Approx(-(2.0 - CHARACTER_HEIGHT / 2)).epsilon(0.02));
	CHECK(result.collisions[0].normal.y == doctest::Approx(1.0).epsilon(0.001));
}

TEST_CASE("[Stage][PhysicsSystem3D] A character that walks at a wall stops against it") {
	World world;
	world.add_box(Vector3(20, 0.5, 20), Vector3(0, -0.5, 0));
	world.add_box(Vector3(0.5, 5, 20), Vector3(WALL_X + 0.5, 5, 0));
	world.settle();

	bool hit = false;
	const PS3DT::MotionResult result = world.test_motion(Vector3(0, CHARACTER_HEIGHT / 2 + 0.1, 0), Vector3(8, 0, 0), hit);

	REQUIRE(hit);
	REQUIRE(result.collision_count > 0);
	CHECK(result.travel.x == doctest::Approx(WALL_X - CHARACTER_RADIUS).epsilon(0.02));
	CHECK(result.collisions[0].normal.x == doctest::Approx(-1.0).epsilon(0.001));
}

TEST_CASE("[Stage][PhysicsSystem3D] A character inside a floor is pushed back out") {
	World world;
	world.add_box(Vector3(20, 0.5, 20), Vector3(0, -0.5, 0));
	world.settle();

	bool hit = false;
	const real_t sunk = 0.2;
	const PS3DT::MotionResult result = world.test_motion(Vector3(0, CHARACTER_HEIGHT / 2 - sunk, 0), Vector3(), hit);

	CHECK(result.travel.y == doctest::Approx(sunk).epsilon(0.1));
	CHECK(Math::abs(result.travel.x) < 0.001);
	CHECK(Math::abs(result.travel.z) < 0.001);
}

// Slides the way a character body does: after a hit the rest of the motion runs along the surface.
TEST_CASE("[Stage][PhysicsSystem3D] A character slides across a flat triangle grid without catching on its edges") {
	World world;
	world.add_grid(12);
	world.settle();

	Vector3 position(0.5, CHARACTER_HEIGHT / 2, 6.0);
	Vector3 motion(10.0, -0.05, 0.0);
	for (int i = 0; i < 4 && motion.length() > 0.001; i++) {
		bool hit = false;
		const PS3DT::MotionResult result = world.test_motion(position, motion, hit);
		position += result.travel;
		if (!hit) {
			break;
		}
		const Vector3 normal = result.collisions[0].normal;
		motion = result.remainder.slide(normal);
	}

	CHECK(position.x > 10.0);
	CHECK(position.y == doctest::Approx(CHARACTER_HEIGHT / 2).epsilon(0.02));
}

TEST_CASE("[Stage][PhysicsSystem3D] A shape cast stops where the shape meets a wall") {
	World world;
	world.add_box(Vector3(0.5, 5, 20), Vector3(WALL_X + 0.5, 5, 0));
	const RID sphere = world.system->sphere_shape_create();
	world.system->shape_set_data(sphere, 0.5);
	world.settle();

	PS3DT::ShapeParameters parameters;
	parameters.shape_rid = sphere;
	parameters.transform = Transform3D(Basis(), Vector3(0, 1, 0));
	parameters.motion = Vector3(10, 0, 0);
	real_t safe = 1.0;
	real_t unsafe = 1.0;
	const bool hit = world.system->space_get_direct_state(world.space)->cast_motion(parameters, safe, unsafe);

	CHECK(hit);
	CHECK(safe == doctest::Approx((WALL_X - 0.5) / 10.0).epsilon(0.02));
	CHECK(unsafe >= safe);
	CHECK(unsafe < 0.5);

	world.system->free_rid(sphere);
}

} // namespace TestPhysicsMotionSpatial

#endif // MODULE_PHYSICS_SPATIAL_ENABLED
