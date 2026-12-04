/**************************************************************************/
/*  test_controller_switch.h                                              */

#pragma once

#include "../camera_director.h"
#include "../controller_switch.h"
#include "../first_person_controller.h"
#include "../third_person_controller.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestControllerSwitch {

// Counts activations, so a test can tell a reset from a hand-over.
class SwitchProbe final : public BodyController3D {
	ORBLIT_CLASS(SwitchProbe, BodyController3D);

public:
	int activations = 0;

protected:
	Vector3 get_wish_direction(const ControlInput &in_input) const override {
		return Vector3(in_input.get_move().x, 0, in_input.get_move().y);
	}

	void on_activate() override { activations++; }
};

// A body, two cameras and a switch holding a first person and a third person controller.
struct Rig {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	Camera3D *eye = heap_new(Camera3D);
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	Camera3D *boom_eye = heap_new(Camera3D);
	ControllerSwitch3D *selector = heap_new(ControllerSwitch3D);
	FirstPersonController3D *first = heap_new(FirstPersonController3D);
	ThirdPersonController3D *third = heap_new(ThirdPersonController3D);

	Rig() {
		eye->set_name("Eye");
		boom->set_name("Boom");
		first->set_name("FirstPerson");
		third->set_name("ThirdPerson");
		first->set_camera(EntityPath("../../Eye"));
		third->set_boom(EntityPath("../../Boom"));
		boom->add_child(boom_eye);
		selector->add_child(first);
		selector->add_child(third);
		body->add_child(eye);
		body->add_child(boom);
		body->add_child(selector);
	}

	~Rig() { heap_delete(body); }

	void enter() { Stage::get_singleton()->get_root()->add_child(body); }

	void tick(BodyController3D *in_controller, int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
			in_controller->tick(1.0 / 60.0);
		}
	}
};

TEST_CASE("[Stage][ControllerSwitch] The default is active and the other is not once the tree is ready") {
	Rig rig;
	rig.selector->set_default_controller("ThirdPerson");
	rig.enter();

	CHECK(rig.selector->get_active_name() == StringName("ThirdPerson"));
	CHECK(rig.third->is_active());
	CHECK_FALSE(rig.first->is_active());
	CHECK(rig.boom_eye->is_current());
	CHECK(rig.selector->get_configuration_warnings().is_empty());
}

TEST_CASE("[Stage][ControllerSwitch] With no default or an unknown one the first controller is active and the switch warns") {
	Rig rig;
	rig.enter();
	CHECK(rig.selector->get_active_name() == StringName("FirstPerson"));
	CHECK_FALSE(rig.third->is_active());
	CHECK(rig.selector->get_configuration_warnings().size() == 1);

	rig.selector->set_default_controller("Nobody");
	CHECK(rig.selector->get_configuration_warnings().size() == 1);
	rig.selector->set_default_controller("ThirdPerson");
	CHECK(rig.selector->get_configuration_warnings().is_empty());
}

TEST_CASE("[Stage][ControllerSwitch] Select keeps the position, the velocity and the view") {
	Rig rig;
	rig.enter();
	rig.first->look(Vector2(0.5f, 0.2f));
	rig.first->set_input(Vector2(1, 0), false, false);
	rig.tick(rig.first, 5);
	rig.body->set_global_position(Vector3(3, 4, 5));
	const ControllerState before = rig.first->capture_state();
	REQUIRE(before.velocity.x > 0.0f);

	CHECK(rig.selector->select("ThirdPerson"));
	const ControllerState after = rig.third->capture_state();
	CHECK(after.position.is_equal_approx(before.position));
	CHECK(after.velocity == before.velocity);
	CHECK(after.view.get_yaw() == doctest::Approx(0.5f));
	CHECK(after.view.get_pitch() == doctest::Approx(0.2f));
	CHECK(rig.boom->get_global_basis().is_equal_approx(after.view.get_basis()));

	CHECK(rig.selector->select("FirstPerson"));
	CHECK(rig.first->get_view().get_yaw() == doctest::Approx(0.5f));
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(0.5f));
}

TEST_CASE("[Stage][ControllerSwitch] Select hands the camera to the incoming controller") {
	Rig rig;
	rig.enter();
	CHECK(rig.eye->is_current());

	rig.selector->select("ThirdPerson");
	CHECK(rig.boom_eye->is_current());
	CHECK_FALSE(rig.eye->is_current());
	CHECK_FALSE(rig.first->is_active());

	rig.selector->select("FirstPerson");
	CHECK(rig.eye->is_current());
}

TEST_CASE("[Stage][ControllerSwitch] Select hands the view to the incoming controller's shot") {
	Entity3D *world = heap_new(Entity3D);
	CameraDirector3D *director = heap_new(CameraDirector3D);
	CharacterBody3D *body = heap_new(CharacterBody3D);
	VirtualCamera3D *eye_shot = heap_new(VirtualCamera3D);
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	VirtualCamera3D *boom_shot = heap_new(VirtualCamera3D);
	ControllerSwitch3D *selector = heap_new(ControllerSwitch3D);
	FirstPersonController3D *first = heap_new(FirstPersonController3D);
	ThirdPersonController3D *third = heap_new(ThirdPersonController3D);
	eye_shot->set_name("Eye");
	boom->set_name("Boom");
	first->set_name("FirstPerson");
	third->set_name("ThirdPerson");
	first->set_camera(EntityPath("../../Eye"));
	third->set_boom(EntityPath("../../Boom"));
	boom->add_child(boom_shot);
	selector->add_child(first);
	selector->add_child(third);
	body->add_child(eye_shot);
	body->add_child(boom);
	body->add_child(selector);
	world->add_child(director);
	world->add_child(body);
	Stage::get_singleton()->get_root()->add_child(world);

	CHECK(director->get_active_shot() == eye_shot);
	selector->select("ThirdPerson");
	CHECK(director->get_active_shot() == boom_shot);
	selector->select("FirstPerson");
	CHECK(director->get_active_shot() == eye_shot);
	heap_delete(world);
}

TEST_CASE("[Stage][ControllerSwitch] The incoming motor resets once and the state lands after it") {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	ControllerSwitch3D *selector = heap_new(ControllerSwitch3D);
	SwitchProbe *one = heap_new(SwitchProbe);
	SwitchProbe *two = heap_new(SwitchProbe);
	one->set_name("One");
	two->set_name("Two");
	selector->add_child(one);
	selector->add_child(two);
	body->add_child(selector);
	Stage::get_singleton()->get_root()->add_child(body);

	one->set_input(Vector2(1, 0), false, false);
	one->tick(1.0 / 60.0);
	REQUIRE(one->capture_state().velocity.x > 0.0f);
	const int resets_before = two->activations;

	CHECK(selector->select("Two"));
	CHECK(two->activations == resets_before + 1);
	CHECK(two->capture_state().velocity == one->capture_state().velocity);
	CHECK(two->capture_state().velocity != Vector3());

	// Choosing the active one again resets nothing.
	CHECK(selector->select("Two"));
	CHECK(two->activations == resets_before + 1);
	heap_delete(body);
}

TEST_CASE("[Stage][ControllerSwitch] A name that matches no child changes nothing") {
	Rig rig;
	rig.enter();
	rig.first->set_input(Vector2(1, 0), false, false);
	rig.tick(rig.first, 3);
	const ControllerState before = rig.first->capture_state();

	SIGNAL_WATCH(rig.selector, "switched");
	CHECK_FALSE(rig.selector->select("Nobody"));
	SIGNAL_CHECK_FALSE("switched");
	SIGNAL_UNWATCH(rig.selector, "switched");

	CHECK(rig.selector->get_active_name() == StringName("FirstPerson"));
	CHECK(rig.first->capture_state().velocity == before.velocity);
}

TEST_CASE("[Stage][ControllerSwitch] A switch tells where the player went from and to") {
	Rig rig;
	rig.enter();

	SIGNAL_WATCH(rig.selector, "switched");
	rig.selector->select("ThirdPerson");
	Array pair;
	pair.push_back(StringName("FirstPerson"));
	pair.push_back(StringName("ThirdPerson"));
	Array fired;
	fired.push_back(pair);
	SIGNAL_CHECK("switched", fired);
	SIGNAL_UNWATCH(rig.selector, "switched");
}

TEST_CASE("[Stage][ControllerSwitch] A frozen switch freezes every controller and the body still falls") {
	Rig rig;
	rig.selector->set_frozen(true);
	rig.enter();
	CHECK(rig.first->is_frozen());
	CHECK(rig.third->is_frozen());

	rig.first->set_input(Vector2(1, 0), true, false);
	rig.tick(rig.first);
	CHECK(rig.body->get_velocity().x == 0.0f);
	CHECK(rig.body->get_velocity().y < 0.0f);

	rig.selector->set_frozen(false);
	CHECK_FALSE(rig.first->is_frozen());
	CHECK_FALSE(rig.third->is_frozen());
}

TEST_CASE("[Stage][ControllerSwitch] A switch with no controller warns and selects nothing") {
	ControllerSwitch3D *selector = heap_new(ControllerSwitch3D);
	CHECK(selector->get_configuration_warnings().size() == 1);
	CHECK_FALSE(selector->select("Any"));
	CHECK(selector->get_active_name() == StringName());
	heap_delete(selector);
}

} // namespace TestControllerSwitch
