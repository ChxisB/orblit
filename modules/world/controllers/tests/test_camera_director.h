/**************************************************************************/
/*  test_camera_director.h                                                */

#pragma once

#include "../camera_director.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestCameraDirector {

// A director and three shots a meter apart in a line. Every blend is linear and lasts a second.
struct Rig {
	Entity3D *root = heap_new(Entity3D);
	CameraDirector3D *director = heap_new(CameraDirector3D);
	VirtualCamera3D *a = make_shot(0.0f);
	VirtualCamera3D *b = make_shot(10.0f);
	VirtualCamera3D *c = make_shot(20.0f);

	static VirtualCamera3D *make_shot(float in_x_arg) {
		VirtualCamera3D *shot = heap_new(VirtualCamera3D);
		shot->set_position(Vector3(in_x_arg, 0, 0));
		shot->set_blend_time(1.0f);
		shot->set_blend_transition(Tween::TRANS_LINEAR);
		return shot;
	}

	Rig() {
		root->add_child(director);
		root->add_child(a);
		root->add_child(b);
		root->add_child(c);
	}

	~Rig() { heap_delete(root); }

	void enter() { Stage::get_singleton()->get_root()->add_child(root); }

	float shown_x() const { return director->get_global_position().x; }
};

TEST_CASE("[Stage][CameraDirector] The shot with the highest priority wins") {
	Rig rig;
	rig.b->set_priority(2);
	rig.a->set_priority(1);
	rig.enter();
	CHECK(rig.director->get_active_shot() == rig.b);

	rig.a->set_priority(5);
	CHECK(rig.director->get_active_shot() == rig.a);
}

TEST_CASE("[Stage][CameraDirector] A tie goes to the shot enabled last") {
	Rig rig;
	rig.enter();
	CHECK(rig.director->get_active_shot() == rig.c);

	rig.a->set_enabled(true);
	CHECK(rig.director->get_active_shot() == rig.a);
}

TEST_CASE("[Stage][CameraDirector] The first shot is shown at once with its field of view") {
	Rig rig;
	rig.c->set_fov(50.0f);
	rig.enter();

	rig.director->step(1.0f / 60.0f);
	CHECK(rig.shown_x() == doctest::Approx(20.0f));
	CHECK(rig.director->get_fov() == doctest::Approx(50.0f));
	CHECK_FALSE(rig.director->is_blending());
}

TEST_CASE("[Stage][CameraDirector] A new winner is blended in and passes through the midpoint") {
	Rig rig;
	rig.a->set_fov(60.0f);
	rig.b->set_fov(90.0f);
	rig.c->set_enabled(false);
	rig.a->set_enabled(true);
	rig.enter();
	rig.director->step(1.0f / 60.0f);
	REQUIRE(rig.shown_x() == doctest::Approx(0.0f));

	rig.b->set_enabled(true);
	CHECK(rig.director->get_active_shot() == rig.b);
	rig.director->step(0.5f);
	CHECK(rig.shown_x() == doctest::Approx(5.0f));
	CHECK(rig.director->get_fov() == doctest::Approx(75.0f));
	CHECK(rig.director->is_blending());

	rig.director->step(0.5f);
	CHECK(rig.shown_x() == doctest::Approx(10.0f));
	CHECK(rig.director->get_fov() == doctest::Approx(90.0f));
	CHECK_FALSE(rig.director->is_blending());
}

TEST_CASE("[Stage][CameraDirector] A blend takes the time and curve of the shot it goes to") {
	Rig rig;
	rig.c->set_enabled(false);
	rig.a->set_enabled(true);
	rig.b->set_blend_time(0.0f);
	rig.enter();
	rig.director->step(1.0f / 60.0f);

	rig.b->set_enabled(true);
	rig.director->step(1.0f / 60.0f);
	CHECK(rig.shown_x() == doctest::Approx(10.0f));
}

TEST_CASE("[Stage][CameraDirector] A cut in the middle of a blend starts from the pose on screen") {
	Rig rig;
	rig.c->set_enabled(false);
	rig.a->set_enabled(true);
	rig.enter();
	rig.director->step(1.0f / 60.0f);

	rig.b->set_enabled(true);
	rig.director->step(0.5f);
	REQUIRE(rig.shown_x() == doctest::Approx(5.0f));

	rig.c->set_enabled(true);
	CHECK(rig.shown_x() == doctest::Approx(5.0f));
	rig.director->step(0.5f);
	CHECK(rig.shown_x() == doctest::Approx(12.5f));
}

TEST_CASE("[Stage][CameraDirector] The shown pose follows a shot that moves") {
	Rig rig;
	rig.enter();
	rig.director->step(1.0f / 60.0f);

	rig.c->set_position(Vector3(30, 0, 0));
	rig.director->step(1.0f / 60.0f);
	CHECK(rig.shown_x() == doctest::Approx(30.0f));
}

TEST_CASE("[Stage][CameraDirector] A shot that is turned off or leaves hands the view to the next") {
	Rig rig;
	rig.enter();
	REQUIRE(rig.director->get_active_shot() == rig.c);

	rig.c->set_enabled(false);
	CHECK(rig.director->get_active_shot() == rig.b);

	VirtualCamera3D *b = rig.b;
	rig.b = nullptr;
	heap_delete(b);
	CHECK(rig.director->get_active_shot() == rig.a);
}

TEST_CASE("[Stage][CameraDirector] With no shot left the camera holds its last pose") {
	Rig rig;
	rig.b->set_enabled(false);
	rig.c->set_enabled(false);
	rig.enter();
	rig.director->step(1.0f / 60.0f);
	REQUIRE(rig.shown_x() == doctest::Approx(0.0f));

	rig.a->set_enabled(false);
	CHECK(rig.director->get_active_shot() == nullptr);
	rig.a->set_position(Vector3(99, 0, 0));
	rig.director->step(1.0f);
	CHECK(rig.shown_x() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][CameraDirector] A director with no shots does nothing") {
	Entity3D *root = heap_new(Entity3D);
	CameraDirector3D *director = heap_new(CameraDirector3D);
	root->add_child(director);
	Stage::get_singleton()->get_root()->add_child(root);

	director->step(1.0f);
	CHECK(director->get_active_shot() == nullptr);
	CHECK_FALSE(director->is_blending());
	heap_delete(root);
}

TEST_CASE("[Stage][CameraDirector] Leaving and re-entering the stage blends again from the last pose shown") {
	Rig rig;
	rig.enter();
	rig.director->step(1.0f / 60.0f);
	rig.c->set_enabled(false);
	rig.director->step(0.5f);
	REQUIRE(rig.shown_x() == doctest::Approx(15.0f));

	Stage::get_singleton()->get_root()->remove_child(rig.root);
	rig.enter();
	CHECK(rig.director->get_active_shot() == rig.b);
	CHECK(rig.director->is_blending());
	rig.director->step(0.5f);
	CHECK(rig.shown_x() == doctest::Approx(12.5f));
}

} // namespace TestCameraDirector
