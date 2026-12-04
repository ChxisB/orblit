/**************************************************************************/
/*  test_virtual_camera.h                                                 */

#pragma once

#include "../camera_groups.h"
#include "../smoothing.h"
#include "../virtual_camera.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestVirtualCamera {

// A target and a shot under one parent, so the shot's paths read "../Target".
struct Rig {
	Entity3D *root = heap_new(Entity3D);
	Entity3D *target = heap_new(Entity3D);
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);

	Rig() {
		target->set_name("Target");
		root->add_child(target);
		root->add_child(shot);
	}

	~Rig() { heap_delete(root); }

	void enter() { Stage::get_singleton()->get_root()->add_child(root); }
};

TEST_CASE("[VirtualCamera] A new shot is on, at priority zero, with a half second blend") {
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);
	CHECK(shot->is_enabled());
	CHECK(shot->is_contending());
	CHECK(shot->get_priority() == 0);
	CHECK(shot->get_blend_time() == doctest::Approx(0.5f));
	heap_delete(shot);
}

TEST_CASE("[VirtualCamera] The setters keep the values valid") {
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);
	shot->set_fov(500.0f);
	CHECK(shot->get_fov() == 179.0f);
	shot->set_fov(-4.0f);
	CHECK(shot->get_fov() == 1.0f);
	shot->set_blend_time(-1.0f);
	CHECK(shot->get_blend_time() == 0.0f);
	shot->set_follow_speed(-1.0f);
	CHECK(shot->get_follow_speed() == 0.0f);
	shot->set_look_speed(-1.0f);
	CHECK(shot->get_look_speed() == 0.0f);
	heap_delete(shot);
}

TEST_CASE("[VirtualCamera] Turning a shot on takes a tie even when it was on already") {
	VirtualCamera3D *older = heap_new(VirtualCamera3D);
	VirtualCamera3D *newer = heap_new(VirtualCamera3D);
	CHECK(outranks(newer->get_rank(), older->get_rank()));

	older->set_enabled(true);
	CHECK(outranks(older->get_rank(), newer->get_rank()));

	older->set_priority(2);
	CHECK(outranks(older->get_rank(), newer->get_rank()));
	heap_delete(older);
	heap_delete(newer);
}

TEST_CASE("[VirtualCamera] A shot that is off does not contend") {
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);
	shot->set_enabled(false);
	CHECK_FALSE(shot->is_contending());
	shot->set_enabled(true);
	CHECK(shot->is_contending());
	heap_delete(shot);
}

TEST_CASE("[Stage][VirtualCamera] The first step lands on the follow target and later steps glide") {
	Rig rig;
	rig.target->set_position(Vector3(10, 0, 0));
	rig.shot->set_follow_target(EntityPath("../Target"));
	rig.shot->set_follow_offset(Vector3(0, 2, 0));
	rig.shot->set_follow_speed(8.0f);
	rig.enter();

	rig.shot->step(1.0f / 60.0f);
	CHECK(rig.shot->get_global_position().is_equal_approx(Vector3(10, 2, 0)));

	rig.target->set_position(Vector3(20, 0, 0));
	rig.shot->step(1.0f / 60.0f);
	const float weight = smooth_factor(8.0f, 1.0f / 60.0f);
	CHECK(rig.shot->get_global_position().x == doctest::Approx(10.0f + 10.0f * weight));
}

TEST_CASE("[Stage][VirtualCamera] A follow speed of zero keeps the shot on the target") {
	Rig rig;
	rig.shot->set_follow_target(EntityPath("../Target"));
	rig.shot->set_follow_speed(0.0f);
	rig.enter();

	rig.shot->step(1.0f / 60.0f);
	rig.target->set_position(Vector3(5, 0, 0));
	rig.shot->step(1.0f / 60.0f);
	CHECK(rig.shot->get_global_position().is_equal_approx(Vector3(5, 0, 0)));
}

TEST_CASE("[Stage][VirtualCamera] The look target turns the shot to face it") {
	Rig rig;
	rig.target->set_position(Vector3(0, 0, -10));
	rig.shot->set_position(Vector3(10, 0, -10));
	rig.shot->set_look_target(EntityPath("../Target"));
	rig.enter();

	rig.shot->step(1.0f / 60.0f);
	const Vector3 facing = rig.shot->get_global_basis().xform(Vector3(0, 0, -1));
	CHECK(facing.is_equal_approx(Vector3(-1, 0, 0)));
}

TEST_CASE("[Stage][VirtualCamera] A scaled shot still turns by a pure rotation") {
	Rig rig;
	rig.target->set_position(Vector3(0, 0, -10));
	rig.shot->set_position(Vector3(10, 0, -10));
	rig.shot->set_scale(Vector3(2, 2, 2));
	rig.shot->set_look_target(EntityPath("../Target"));
	rig.enter();

	rig.shot->step(1.0f / 60.0f);
	rig.shot->step(1.0f / 60.0f);
	CHECK(rig.shot->get_global_basis().is_rotation());
}

TEST_CASE("[VirtualCamera] A shot runs just before the director") {
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);
	CHECK(shot->get_run_priority() == CameraOrder::SHOT);
	CHECK(shot->get_run_priority() < CameraOrder::DIRECTOR);
	heap_delete(shot);
}

TEST_CASE("[Stage][VirtualCamera] A shot with no target stays where it is placed") {
	Rig rig;
	rig.shot->set_position(Vector3(1, 2, 3));
	rig.enter();

	rig.shot->step(1.0f);
	CHECK(rig.shot->get_global_position().is_equal_approx(Vector3(1, 2, 3)));
}

TEST_CASE("[Stage][VirtualCamera] A target that is freed leaves the shot where it was") {
	Rig rig;
	rig.target->set_position(Vector3(4, 0, 0));
	rig.shot->set_follow_target(EntityPath("../Target"));
	rig.enter();
	rig.shot->step(1.0f / 60.0f);

	heap_delete(rig.target);
	rig.shot->step(1.0f / 60.0f);
	CHECK(rig.shot->get_global_position().is_equal_approx(Vector3(4, 0, 0)));
	rig.target = nullptr;
}

} // namespace TestVirtualCamera
