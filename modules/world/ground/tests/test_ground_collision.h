/**************************************************************************/
/*  test_ground_collision.h                                               */

#pragma once

#include "../cover_texel.h"
#include "../ground_spatial.h"

#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/rigid_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#include "tests/test_macros.h"

namespace TestGroundCollision {

static constexpr int TILE = 64;

static Ref<GroundTile> make_tile(float in_height_arg, float in_slope_x = 0.0f) {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(TILE);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, in_height_arg + in_slope_x * x);
		}
	}
	return tile;
}

static Ground3D *make_ground(float in_spacing = 1.0f) {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(TILE);
	ground->set_vertex_spacing(in_spacing);
	return ground;
}

static void enter(Ground3D *in_ground) {
	Stage::get_singleton()->get_root()->add_child(in_ground);
}

static void leave(Ground3D *in_ground) {
	Stage::get_singleton()->get_root()->remove_child(in_ground);
	heap_delete(in_ground);
}

struct Cast {
	bool hit = false;
	PS3DT::RayResult result;
};

// A ray straight down onto a position in the local space of the ground. The
// system steps first, as it does between two frames.
static Cast cast_down(const Ground3D *in_ground, const Vector2 &in_local_xz, uint32_t in_mask_arg = UINT32_MAX) {
	const Vector3 origin = in_ground->get_position() + Vector3(in_local_xz.x, 0.0f, in_local_xz.y);
	PS3DT::RayParameters params;
	params.from = origin + Vector3(0, 1000, 0);
	params.to = origin - Vector3(0, 1000, 0);
	params.collision_mask = in_mask_arg;

	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	system->step(1.0 / 60.0);
	system->flush_queries();
	Cast cast;
	const RID space = Stage::get_singleton()->get_root()->get_world_3d()->get_space();
	cast.hit = system->space_get_direct_state(space)->intersect_ray(params, cast.result);
	return cast;
}

// Drops a ball of radius 1 and returns where it is after four seconds. A body
// meets the shapes through the contact path, which a ray does not use.
static Vector3 drop_ball(const Vector3 &in_from) {
	RigidBody3D *body = heap_new(RigidBody3D);
	CollisionShape3D *collider = heap_new(CollisionShape3D);
	Ref<SphereShape3D> sphere;
	sphere.instantiate();
	sphere->set_radius(1.0f);
	collider->set_shape(sphere);
	body->add_child(collider);
	body->set_position(in_from);
	Stage::get_singleton()->get_root()->add_child(body);

	PhysicsSystem3D *system = PhysicsSystem3D::get_singleton();
	for (int i = 0; i < 240; i++) {
		system->step(1.0 / 60.0);
		system->flush_queries();
	}
	const Vector3 end = body->get_global_position();
	Stage::get_singleton()->get_root()->remove_child(body);
	heap_delete(body);
	return end;
}

TEST_CASE("[Stage][Ground][Ground3D] A ball comes to rest on the ground and falls through a hole") {
	Ground3D *ground = make_ground();
	Ref<GroundTile> first = make_tile(2.0f);
	for (int y = 13; y < 19; y++) {
		for (int x = 18; x < 24; x++) {
			first->set_cover(x, y, CoverTexel::from_bits(0).with_hole(true).to_bits());
		}
	}
	ground->add_tile(Vector2i(0, 0), first);
	ground->add_tile(Vector2i(1, 0), make_tile(2.0f));
	enter(ground);

	CHECK(drop_ball(Vector3(40, 8, 40)).y == doctest::Approx(3.0f).epsilon(0.05));
	CHECK(drop_ball(Vector3(64, 8, 20)).y == doctest::Approx(3.0f).epsilon(0.05));
	CHECK(drop_ball(Vector3(100, 8, 20)).y == doctest::Approx(3.0f).epsilon(0.05));
	CHECK(drop_ball(Vector3(21, 8, 16)).y < -20.0f);
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A ray hits the drawn surface of a moved and scaled ground") {
	Ground3D *ground = make_ground(2.0f);
	ground->set_position(Vector3(10, 5, -20));
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f, 0.5f));
	enter(ground);

	const Cast at_texel = cast_down(ground, Vector2(40, 30));
	REQUIRE(at_texel.hit);
	CHECK(at_texel.result.position.y == doctest::Approx(15.0f));
	CHECK(at_texel.result.collider_id == ground->get_instance_id());
	const Cast between = cast_down(ground, Vector2(41, 30));
	REQUIRE(between.hit);
	CHECK(between.result.position.y == doctest::Approx(15.25f));
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] The shapes follow a move and a new vertex spacing") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f, 0.5f));
	enter(ground);
	CHECK(cast_down(ground, Vector2(40, 30)).result.position.y == doctest::Approx(20.0f));

	ground->set_position(Vector3(0, 7, 0));
	// A frame delivers the queued transform notifications before the physics step.
	Stage::get_singleton()->flush_transform_notifications();
	CHECK(cast_down(ground, Vector2(40, 30)).result.position.y == doctest::Approx(27.0f));

	ground->set_vertex_spacing(2.0f);
	CHECK(cast_down(ground, Vector2(40, 30)).result.position.y == doctest::Approx(17.0f));
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A hole texel and a missing tile are gaps") {
	Ground3D *ground = make_ground();
	Ref<GroundTile> tile = make_tile(0.0f);
	tile->set_cover(20, 15, CoverTexel::from_bits(0).with_hole(true).to_bits());
	ground->add_tile(Vector2i(0, 0), tile);
	enter(ground);

	// The six triangles around the hole corner are gaps. The others are solid.
	CHECK_FALSE(cast_down(ground, Vector2(19.8f, 14.8f)).hit);
	CHECK_FALSE(cast_down(ground, Vector2(20.2f, 15.2f)).hit);
	CHECK(cast_down(ground, Vector2(19.2f, 14.2f)).hit);
	CHECK(cast_down(ground, Vector2(20.8f, 15.8f)).hit);
	CHECK_FALSE(cast_down(ground, Vector2(200, 5)).hit);
	CHECK_FALSE(cast_down(ground, Vector2(-5, 5)).hit);
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A tile that is all holes has no surface") {
	Ground3D *ground = make_ground();
	Ref<GroundTile> tile = make_tile(0.0f);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_cover(x, y, CoverTexel::from_bits(0).with_hole(true).to_bits());
		}
	}
	ground->add_tile(Vector2i(0, 0), tile);
	enter(ground);

	CHECK_FALSE(cast_down(ground, Vector2(30, 30)).hit);
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] Two tiles meet with no gap and a removed tile leaves one") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	enter(ground);
	// The last cell of a tile borrows its samples from the tiles after it.
	CHECK_FALSE(cast_down(ground, Vector2(63.5f, 5)).hit);

	ground->add_tile(Vector2i(1, 0), make_tile(0.0f));
	CHECK(cast_down(ground, Vector2(63.5f, 5)).hit);
	CHECK(cast_down(ground, Vector2(64.5f, 5)).hit);

	ground->remove_tile(Vector2i(1, 0));
	CHECK_FALSE(cast_down(ground, Vector2(63.5f, 5)).hit);
	CHECK_FALSE(cast_down(ground, Vector2(64.5f, 5)).hit);
	CHECK(cast_down(ground, Vector2(30.5f, 5)).hit);
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] An edit on a tile also moves the edge of the tile before it") {
	Ground3D *ground = make_ground();
	const Ref<GroundTile> next = make_tile(0.0f);
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	ground->add_tile(Vector2i(1, 0), next);
	enter(ground);
	const Vector2 at(63.75f, 5.25f);
	CHECK(cast_down(ground, at).result.position.y == doctest::Approx(0.0f));

	next->set_height(0, 5, 10.0f);
	next->set_height(0, 6, 10.0f);
	next->emit_changed();

	const Cast raised = cast_down(ground, at);
	REQUIRE(raised.hit);
	CHECK(raised.result.position.y > 1.0f);
	CHECK(raised.result.position.y == doctest::Approx(ground->get_height_at(at)));
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A ray and get_height_at agree in a bent cell") {
	Ground3D *ground = make_ground();
	const Ref<GroundTile> tile = make_tile(0.0f);
	tile->set_height(11, 10, 10.0f);
	tile->set_height(10, 11, 20.0f);
	ground->add_tile(Vector2i(0, 0), tile);
	enter(ground);

	for (const Vector2 &at : { Vector2(10.25f, 10.25f), Vector2(10.75f, 10.75f) }) {
		const Cast cast = cast_down(ground, at);
		REQUIRE(cast.hit);
		CHECK(cast.result.position.y == doctest::Approx(7.5f));
		CHECK(ground->get_height_at(at) == doctest::Approx(7.5f));
	}
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] The collision layer and mask are kept") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	enter(ground);
	CHECK(cast_down(ground, Vector2(30, 30), 1).hit);

	ground->set_collision_layer(2);
	CHECK(ground->get_collision_layer() == 2);
	CHECK_FALSE(cast_down(ground, Vector2(30, 30), 1).hit);
	CHECK(cast_down(ground, Vector2(30, 30), 2).hit);
	leave(ground);
}

TEST_CASE("[Stage][Ground][Ground3D] A ground that leaves the world is not solid") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	enter(ground);
	CHECK(cast_down(ground, Vector2(30, 30)).hit);

	Stage::get_singleton()->get_root()->remove_child(ground);
	CHECK_FALSE(cast_down(ground, Vector2(30, 30)).hit);
	enter(ground);
	CHECK(cast_down(ground, Vector2(30, 30)).hit);
	leave(ground);
}

} // namespace TestGroundCollision
