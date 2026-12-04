/**************************************************************************/
/*  test_first_person_controller.h                                        */

#pragma once

#include "../first_person_controller.h"
#include "../virtual_camera.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestFirstPersonController {

// A body with a camera and a controller as its children. No floor, so the body falls.
struct Rig {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	Camera3D *eye = heap_new(Camera3D);
	FirstPersonController3D *controller = heap_new(FirstPersonController3D);

	Rig() {
		eye->set_name("Eye");
		body->add_child(eye);
		body->add_child(controller);
		controller->set_camera(EntityPath("../Eye"));
	}

	~Rig() { heap_delete(body); }

	void enter() { Stage::get_singleton()->get_root()->add_child(body); }

	void tick(int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
			controller->tick(1.0 / 60.0);
		}
	}
};

TEST_CASE("[Stage][FirstPerson] Forward is down the negative Z axis and a quarter turn left is down X") {
	Rig rig;
	rig.enter();

	rig.controller->set_input(Vector2(0, -1), false, false);
	rig.tick(5);
	CHECK(rig.body->get_velocity().z < 0.0f);
	CHECK(rig.body->get_velocity().x == doctest::Approx(0.0f));

	rig.controller->activate();
	rig.controller->set_input(Vector2(0, -1), false, false);
	rig.controller->look(Vector2(float(Math::PI) * 0.5f, 0));
	rig.tick(5);
	CHECK(rig.body->get_velocity().x < 0.0f);
	CHECK(rig.body->get_velocity().z == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("[Stage][FirstPerson] Look yaws the body and pitches the camera at the eye height") {
	Rig rig;
	rig.enter();

	rig.controller->look(Vector2(1.0f, 0.3f));
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(1.0f));
	CHECK(rig.eye->get_rotation().x == doctest::Approx(0.3f));
	CHECK(rig.eye->get_rotation().y == doctest::Approx(0.0f));
	CHECK(rig.eye->get_position().y == doctest::Approx(1.62f));
}

TEST_CASE("[Stage][FirstPerson] The camera follows the height") {
	Rig rig;
	rig.enter();

	rig.controller->set_height_preset(BodyController3D::HEIGHT_SEVEN_FEET);
	CHECK(rig.eye->get_position().y == doctest::Approx(2.1336f * 0.9f));

	rig.controller->set_height(1.0f);
	CHECK(rig.eye->get_position().y == doctest::Approx(0.9f));
}

TEST_CASE("[Stage][FirstPerson] A large upward look stops at the pitch limit") {
	Rig rig;
	rig.enter();

	rig.controller->look(Vector2(0, 5.0f));
	CHECK(rig.controller->get_view().get_pitch() == doctest::Approx(Math::deg_to_rad(85.0f)));
}

TEST_CASE("[Stage][FirstPerson] A body placed with a turn keeps it") {
	Rig rig;
	rig.body->set_rotation(Vector3(0, float(Math::PI) * 0.5f, 0));
	rig.enter();

	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(float(Math::PI) * 0.5f));
	rig.controller->set_input(Vector2(0, -1), false, false);
	rig.tick(5);
	CHECK(rig.body->get_velocity().x < 0.0f);
}

TEST_CASE("[Stage][FirstPerson] Adopted state shows on the body and the camera") {
	Rig rig;
	rig.enter();

	rig.controller->adopt_state({ Vector3(), Vector3(), ViewAngles(0.5f, 0.25f) });
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(0.5f));
	CHECK(rig.eye->get_rotation().x == doctest::Approx(0.25f));
}

TEST_CASE("[Stage][FirstPerson] Activation makes the camera current and takes it from another") {
	Rig first;
	Rig second;
	first.enter();
	second.enter();

	first.controller->activate();
	CHECK(first.eye->is_current());
	second.controller->activate();
	CHECK(second.eye->is_current());
	CHECK_FALSE(first.eye->is_current());
}

TEST_CASE("[Stage][FirstPerson] A camera that is not a child of the body warns") {
	Rig rig;
	rig.enter();
	CHECK(rig.controller->get_configuration_warnings().is_empty());

	Entity3D *head = heap_new(Entity3D);
	head->set_name("Head");
	Camera3D *far_camera = heap_new(Camera3D);
	far_camera->set_name("Far");
	head->add_child(far_camera);
	rig.body->add_child(head);
	rig.controller->set_camera(EntityPath("../Head/Far"));
	CHECK_FALSE(rig.controller->get_configuration_warnings().is_empty());
}

TEST_CASE("[Stage][FirstPerson] An entity that is not a camera or a shot is left alone") {
	Rig rig;
	Entity3D *head = heap_new(Entity3D);
	head->set_name("Head");
	head->set_position(Vector3(7, 8, 9));
	rig.body->add_child(head);
	rig.controller->set_camera(EntityPath("../Head"));
	rig.enter();

	rig.controller->look(Vector2(0.5f, 0.2f));
	CHECK(head->get_position().is_equal_approx(Vector3(7, 8, 9)));
}

TEST_CASE("[Stage][FirstPerson] A shot can be the eye and takes the pitch at the eye height") {
	Rig rig;
	VirtualCamera3D *shot = heap_new(VirtualCamera3D);
	shot->set_name("Shot");
	rig.body->add_child(shot);
	rig.controller->set_camera(EntityPath("../Shot"));
	rig.enter();

	rig.controller->set_height(1.0f);
	rig.controller->look(Vector2(0.0f, 0.3f));
	CHECK(shot->get_position().y == doctest::Approx(0.9f));
	CHECK(shot->get_rotation().x == doctest::Approx(0.3f));
}

TEST_CASE("[Stage][FirstPerson] No camera set still turns the body") {
	Rig rig;
	rig.controller->set_camera(EntityPath());
	rig.enter();

	rig.controller->look(Vector2(0.5f, 0.2f));
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(0.5f));
	CHECK(rig.controller->get_configuration_warnings().is_empty());
}

} // namespace TestFirstPersonController
