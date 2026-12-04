/**************************************************************************/
/*  test_camera_boom.h                                                    */

#pragma once

#include "../boom_math.h"
#include "../camera_boom.h"

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/physics/character_body_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestCameraBoom {

TEST_CASE("[CameraBoom] The target is the shoulder offset and then the length behind") {
	CHECK(boom_target(Vector3(1, 2, 3), Basis(), Vector2(1, 0.5f), 4.0f).is_equal_approx(Vector3(2, 2.5f, 7)));

	// Turning left puts the camera behind the new facing, on the +X side.
	const Basis turned_left(Vector3(0, 1, 0), float(Math::PI) * 0.5f);
	CHECK(boom_target(Vector3(), turned_left, Vector2(1, 0), 4.0f).is_equal_approx(Vector3(4, 0, -1)));
}

TEST_CASE("[CameraBoom] The length pulls in at once and eases out without overshoot") {
	CHECK(ease_length(5.0f, 2.0f, 8.0f, 1.0f / 60.0f) == 2.0f);
	CHECK(ease_length(1.0f, 5.0f, 0.0f, 1.0f / 60.0f) == 5.0f);

	const float one_frame = ease_length(1.0f, 5.0f, 8.0f, 1.0f / 60.0f);
	CHECK(one_frame > 1.0f);
	CHECK(one_frame < 5.0f);

	float length = 1.0f;
	for (int i = 0; i < 600; i++) {
		length = ease_length(length, 5.0f, 8.0f, 1.0f / 60.0f);
		CHECK(length <= 5.0f);
	}
	CHECK(length == doctest::Approx(5.0f));
}

#ifndef PHYSICS_SPATIAL_DISABLED
// The test run uses the real physics system, so these cases sweep real shapes.

static CollisionShape3D *make_box(const Vector3 &in_size_arg) {
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box = heap_new(BoxShape3D);
	box->set_size(in_size_arg);
	shape->set_shape(box);
	return shape;
}

// The boom sits inside the player's own body at the origin, as the controller will place it.
struct Rig {
	CharacterBody3D *player = heap_new(CharacterBody3D);
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	Camera3D *camera = heap_new(Camera3D);
	StaticBody3D *wall = nullptr;

	Rig() {
		player->add_child(make_box(Vector3(2, 2, 2)));
		boom->add_child(camera);
		player->add_child(boom);
		Stage::get_singleton()->get_root()->add_child(player);
	}

	~Rig() {
		heap_delete(player);
		if (wall != nullptr) {
			heap_delete(wall);
		}
	}

	// The near face of the wall is at z = 5.
	void add_wall() {
		wall = heap_new(StaticBody3D);
		wall->add_child(make_box(Vector3(20, 20, 2)));
		wall->set_position(Vector3(0, 0, 6));
		Stage::get_singleton()->get_root()->add_child(wall);
	}

	real_t follow(float in_delta_arg = 1.0f / 60.0f) {
		boom->follow(in_delta_arg);
		return boom->get_hit_length();
	}
};

TEST_CASE("[Stage][CameraBoom] With nothing in the way the camera reaches the shoulder point") {
	Rig rig;
	rig.boom->set_length(4.0f);
	rig.boom->set_shoulder_offset(Vector2(1, 0));
	rig.follow();

	CHECK(rig.boom->get_hit_length() == doctest::Approx(Math::sqrt(17.0f)));
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(1, 0, 4)));
	CHECK(rig.boom->get_held() == rig.camera);
}

TEST_CASE("[Stage][CameraBoom] The arm follows the turn of its pivot") {
	Rig rig;
	rig.boom->set_length(4.0f);
	rig.boom->set_global_rotation(Vector3(0, float(Math::PI) * 0.5f, 0));
	rig.follow();

	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(4, 0, 0)));
}

TEST_CASE("[Stage][CameraBoom] A wall stops the camera in front of it by the margin") {
	Rig rig;
	rig.add_wall();
	rig.boom->set_length(10.0f);
	rig.boom->set_margin(0.0f);
	const real_t bare = rig.follow();
	CHECK(bare < 5.0);
	CHECK(bare > 3.0);
	CHECK(rig.camera->get_global_position().z == doctest::Approx(bare));

	rig.boom->set_margin(1.0f);
	CHECK(rig.follow() == doctest::Approx(bare - 1.0).epsilon(0.01));
}

TEST_CASE("[Stage][CameraBoom] The sweep checks the whole path to a shoulder point") {
	Rig rig;
	rig.add_wall();
	rig.boom->set_length(10.0f);
	rig.boom->set_shoulder_offset(Vector2(1, 0));
	rig.follow();

	const Vector3 position = rig.camera->get_global_position();
	CHECK(position.x > 0.0f);
	CHECK(position.z < 5.0f);
}

TEST_CASE("[Stage][CameraBoom] The player's own body does not stop the arm") {
	// The pivot is behind the body, so the arm runs through it.
	Rig rig;
	rig.boom->set_length(4.0f);
	rig.boom->set_position(Vector3(0, 0, -3));

	// The same arm outside the body stops at it, so the exclusion is what lets the first through.
	CameraBoom3D *outsider = heap_new(CameraBoom3D);
	outsider->set_length(4.0f);
	outsider->set_position(Vector3(0, 0, -3));
	Stage::get_singleton()->get_root()->add_child(outsider);
	outsider->follow(1.0f / 60.0f);

	CHECK(rig.follow() == doctest::Approx(4.0));
	CHECK(outsider->get_hit_length() < 3.0);
	heap_delete(outsider);
}

TEST_CASE("[Stage][CameraBoom] The camera eases out and settles") {
	Rig rig;
	rig.boom->set_length(2.0f);
	CHECK(rig.follow() == doctest::Approx(2.0));

	rig.boom->set_length(10.0f);
	const real_t one_frame = rig.follow();
	CHECK(one_frame > 2.0);
	CHECK(one_frame < 10.0);
	CHECK(rig.follow(10.0f) == doctest::Approx(10.0));

	rig.boom->set_length(2.0f);
	CHECK(rig.follow() == doctest::Approx(2.0));
}

TEST_CASE("[Stage][CameraBoom] A zero length puts the camera on the pivot") {
	Rig rig;
	rig.boom->set_length(0.0f);
	CHECK(rig.follow() == 0.0);
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3()));
}
#endif // PHYSICS_SPATIAL_DISABLED

TEST_CASE("[Stage][CameraBoom] A boom outside the stage leaves its camera alone") {
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	Camera3D *camera = heap_new(Camera3D);
	boom->add_child(camera);
	camera->set_position(Vector3(1, 2, 3));

	boom->follow(1.0f / 60.0f);
	CHECK(camera->get_position() == Vector3(1, 2, 3));
	CHECK(boom->get_hit_length() == 0.0f);
	heap_delete(boom);
}

TEST_CASE("[Stage][CameraBoom] A negative setting is held at zero") {
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	boom->set_length(-1.0f);
	boom->set_probe_radius(-1.0f);
	boom->set_margin(-1.0f);
	boom->set_ease_speed(-1.0f);
	CHECK(boom->get_length() == 0.0f);
	CHECK(boom->get_probe_radius() == 0.0f);
	CHECK(boom->get_margin() == 0.0f);
	CHECK(boom->get_ease_speed() == 0.0f);
	heap_delete(boom);
}

} // namespace TestCameraBoom
