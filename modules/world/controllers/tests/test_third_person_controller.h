/**************************************************************************/
/*  test_third_person_controller.h                                        */

#pragma once

#include "../third_person_controller.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestThirdPersonController {

// A body with a boom and a controller as its children. No floor, so the body falls.
struct Rig {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	Camera3D *eye = heap_new(Camera3D);
	ThirdPersonController3D *controller = heap_new(ThirdPersonController3D);

	Rig() {
		boom->set_name("Boom");
		boom->add_child(eye);
		body->add_child(boom);
		body->add_child(controller);
		controller->set_boom(EntityPath("../Boom"));
	}

	~Rig() { heap_delete(body); }

	void enter() { Stage::get_singleton()->get_root()->add_child(body); }

	void tick(int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
			controller->tick(1.0 / 60.0);
		}
	}

	float get_body_yaw() const { return body->get_global_rotation().y; }
};

TEST_CASE("[Stage][ThirdPerson] A forward move goes the way the camera faces") {
	Rig rig;
	rig.enter();
	rig.controller->look(Vector2(float(Math::PI) * 0.5f, 0));
	rig.controller->set_input(Vector2(0, -1), false, false);
	rig.tick(5);

	CHECK(rig.body->get_velocity().x < 0.0f);
	CHECK(rig.body->get_velocity().z == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("[Stage][ThirdPerson] Look turns the boom and leaves the body alone") {
	Rig rig;
	rig.enter();
	rig.controller->look(Vector2(1.0f, 0.3f));

	CHECK(rig.boom->get_global_basis().is_equal_approx(rig.controller->get_view().get_basis()));
	CHECK(rig.get_body_yaw() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][ThirdPerson] Moving sideways turns the body toward that side and ends facing it") {
	Rig rig;
	rig.enter();
	rig.controller->set_input(Vector2(1, 0), false, false);

	rig.tick();
	CHECK(rig.get_body_yaw() < 0.0f);
	CHECK(rig.get_body_yaw() > -float(Math::PI) * 0.5f);

	rig.tick(60);
	CHECK(rig.get_body_yaw() == doctest::Approx(-float(Math::PI) * 0.5f));
}

TEST_CASE("[Stage][ThirdPerson] With face camera the body faces the camera while moving sideways") {
	Rig rig;
	rig.enter();
	rig.controller->set_face_camera(true);
	rig.controller->look(Vector2(0.5f, 0));
	rig.controller->set_input(Vector2(1, 0), false, false);
	rig.tick(60);

	CHECK(rig.get_body_yaw() == doctest::Approx(0.5f));
}

TEST_CASE("[Stage][ThirdPerson] A still body does not turn") {
	Rig rig;
	rig.enter();
	rig.controller->set_face_camera(true);
	rig.controller->look(Vector2(0.5f, 0));
	rig.tick(10);

	CHECK(rig.get_body_yaw() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][ThirdPerson] A frame holds the camera behind the pivot") {
	Rig rig;
	rig.enter();
	rig.controller->look(Vector2(float(Math::PI) * 0.5f, 0));
	Stage::get_singleton()->process(1.0 / 60.0);

	CHECK(rig.eye->get_global_position().is_equal_approx(Vector3(4, 1.62f, 0)));
}

TEST_CASE("[Stage][ThirdPerson] The boom sits at eye height and follows a new height") {
	Rig rig;
	rig.boom->set_position(Vector3(0.5f, 0, 0.25f));
	rig.enter();
	CHECK(rig.boom->get_position().is_equal_approx(Vector3(0.5f, 1.62f, 0.25f)));

	rig.controller->set_height_preset(BodyController3D::HEIGHT_FOUR_FEET);
	CHECK(rig.boom->get_position().is_equal_approx(Vector3(0.5f, 1.2192f * 0.9f, 0.25f)));
}

TEST_CASE("[Stage][ThirdPerson] Activation takes the current camera for the boom's camera") {
	Camera3D *other = heap_new(Camera3D);
	Stage::get_singleton()->get_root()->add_child(other);
	other->make_current();

	Rig rig;
	rig.enter();
	CHECK_FALSE(rig.eye->is_current());

	rig.controller->activate();
	CHECK(rig.eye->is_current());
	CHECK_FALSE(other->is_current());
	heap_delete(other);
}

TEST_CASE("[Stage][ThirdPerson] A body placed with a turn starts with the camera behind it") {
	Rig rig;
	rig.body->set_rotation(Vector3(0, float(Math::PI) * 0.5f, 0));
	rig.enter();

	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(float(Math::PI) * 0.5f));
	CHECK(rig.boom->get_global_basis().is_equal_approx(rig.controller->get_view().get_basis()));
}

TEST_CASE("[Stage][ThirdPerson] With no boom the controller still moves and warns") {
	Rig rig;
	rig.enter();
	CHECK(rig.controller->get_configuration_warnings().is_empty());

	rig.controller->set_boom(EntityPath());
	CHECK(rig.controller->get_configuration_warnings().size() == 1);
	rig.controller->set_input(Vector2(1, 0), false, false);
	rig.tick();
	CHECK(rig.body->get_velocity().x > 0.0f);
}

TEST_CASE("[Stage][ThirdPerson] A negative turn speed is held at zero") {
	ThirdPersonController3D *controller = heap_new(ThirdPersonController3D);
	controller->set_turn_speed(-1.0f);
	CHECK(controller->get_turn_speed() == 0.0f);
	heap_delete(controller);
}

} // namespace TestThirdPersonController
