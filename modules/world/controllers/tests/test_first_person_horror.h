/**************************************************************************/
/*  test_first_person_horror.h                                            */

#pragma once

#include "../first_person_controller.h"

#include "core/object/callable_mp.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestFirstPersonHorror {

constexpr float EYE_HEIGHT = 1.62f;
constexpr double DELTA = 1.0 / 60.0;

class FootstepCounter final : public Object {
public:
	int count = 0;
	float last_ratio = 0.0f;

	void on_footstep(float in_speed_ratio) {
		count++;
		last_ratio = in_speed_ratio;
	}
};

// A body only moves when the stage reports a frame time, and a test has no loop to report one.
struct FrameClock {
	FrameClock() { Stage::get_singleton()->process(DELTA); }
	~FrameClock() { Stage::get_singleton()->process(0.0); }
};

// A capsule body on a floor, with a camera and a controller. A step runs the tick and then a frame, as the loop does.
struct HorrorRig {
	FrameClock clock;
	CharacterBody3D *body = heap_new(CharacterBody3D);
	CollisionShape3D *holder = heap_new(CollisionShape3D);
	Camera3D *eye = heap_new(Camera3D);
	FirstPersonController3D *controller = heap_new(FirstPersonController3D);
	StaticBody3D *floor = heap_new(StaticBody3D);
	FootstepCounter counter;

	explicit HorrorRig(float in_start_height = 0.0f) {
		Ref<CapsuleShape3D> capsule;
		capsule.instantiate();
		capsule->set_radius(0.4f);
		capsule->set_height(1.8f);
		holder->set_shape(capsule);
		holder->set_position(Vector3(0, 0.9f, 0));
		body->add_child(holder);
		eye->set_name("Eye");
		body->add_child(eye);
		body->add_child(controller);
		controller->set_camera(EntityPath("../Eye"));
		body->set_position(Vector3(0, in_start_height, 0));

		CollisionShape3D *slab = heap_new(CollisionShape3D);
		Ref<BoxShape3D> box;
		box.instantiate();
		box->set_size(Vector3(40, 1, 40));
		slab->set_shape(box);
		floor->add_child(slab);
		floor->set_position(Vector3(0, -0.5f, 0));

		controller->connect("footstep", member_callable(&counter, &FootstepCounter::on_footstep));
	}

	~HorrorRig() {
		heap_delete(body);
		heap_delete(floor);
	}

	void enter() {
		Stage::get_singleton()->get_root()->add_child(floor);
		Stage::get_singleton()->get_root()->add_child(body);
	}

	void step(int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
			controller->tick(DELTA);
			Stage::get_singleton()->process(DELTA);
		}
	}

	void walk() { controller->set_input(Vector2(0, -1), false, false); }
	void stand() { controller->set_input(Vector2(), false, false); }
};

TEST_CASE("[Stage][FirstPersonHorror] Default amounts leave the eye where the view puts it") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.controller->set_lean(1.0f);
	rig.controller->add_trauma(1.0f);
	rig.step(120);

	CHECK(rig.eye->get_position().is_equal_approx(Vector3(0, EYE_HEIGHT, 0)));
	CHECK(rig.eye->get_rotation().is_zero_approx());
}

TEST_CASE("[Stage][FirstPersonHorror] A bob sinks the eye below its rest height and each footfall is announced") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_bob_amount(0.05f);
	rig.walk();

	float lowest = EYE_HEIGHT;
	float highest = 0.0f;
	for (int i = 0; i < 120; i++) {
		rig.step();
		lowest = MIN(lowest, rig.eye->get_position().y);
		highest = MAX(highest, rig.eye->get_position().y);
	}
	CHECK(lowest < EYE_HEIGHT - 0.03f);
	CHECK(highest <= EYE_HEIGHT + 0.0001f);
	CHECK(rig.counter.count >= 3);
	CHECK(rig.counter.last_ratio > 0.5f);

	rig.stand();
	rig.step(120);
	rig.counter.count = 0;
	rig.step(120);
	CHECK(rig.counter.count == 0);
	CHECK(rig.eye->get_position().y == doctest::Approx(EYE_HEIGHT).epsilon(0.001));
}

TEST_CASE("[Stage][FirstPersonHorror] A hard landing dips the eye and it recovers") {
	HorrorRig rig(3.0f);
	rig.enter();
	rig.controller->set_landing_dip(0.2f);

	float lowest = EYE_HEIGHT;
	for (int i = 0; i < 90; i++) {
		rig.step();
		lowest = MIN(lowest, rig.eye->get_position().y);
	}
	CHECK(rig.body->is_on_floor());
	CHECK(lowest < EYE_HEIGHT - 0.1f);
	CHECK(lowest >= EYE_HEIGHT - 0.2f - 0.0001f);

	rig.step(180);
	CHECK(rig.eye->get_position().y == doctest::Approx(EYE_HEIGHT).epsilon(0.002));
}

TEST_CASE("[Stage][FirstPersonHorror] Trauma shakes the camera and the shake dies away") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_shake_angle(0.1f);
	rig.step(60);
	CHECK(rig.eye->get_rotation().is_zero_approx());

	rig.controller->add_trauma(1.0f);
	rig.step(2);
	CHECK(rig.eye->get_rotation().length() > 0.005f);

	rig.step(90);
	CHECK(rig.eye->get_rotation().is_zero_approx());
}

TEST_CASE("[Stage][FirstPersonHorror] A lean shifts the eye to the side and rolls it that way") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_lean_angle(0.2f);
	rig.controller->set_lean_distance(0.3f);

	rig.controller->set_lean(1.0f);
	rig.step(90);
	CHECK(rig.eye->get_position().x == doctest::Approx(0.3f).epsilon(0.01));
	CHECK(rig.eye->get_rotation().z == doctest::Approx(-0.2f).epsilon(0.01));

	rig.controller->set_lean(-1.0f);
	rig.step(90);
	CHECK(rig.eye->get_position().x == doctest::Approx(-0.3f).epsilon(0.01));
	CHECK(rig.eye->get_rotation().z == doctest::Approx(0.2f).epsilon(0.01));

	rig.controller->set_lean(3.0f);
	CHECK(rig.controller->get_lean() == 1.0f);
}

TEST_CASE("[Stage][FirstPersonHorror] A sprint widens the view, and letting go or switching away puts it back") {
	HorrorRig rig;
	rig.enter();
	rig.eye->set_fov(75.0f);
	rig.controller->set_sprint_fov(10.0f);

	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.step(180);
	CHECK(rig.eye->get_fov() == doctest::Approx(85.0f).epsilon(0.005));

	rig.walk();
	rig.step(180);
	CHECK(rig.eye->get_fov() == doctest::Approx(75.0f).epsilon(0.002));

	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.step(180);
	rig.controller->deactivate();
	rig.step();
	CHECK(rig.eye->get_fov() == doctest::Approx(75.0f).epsilon(0.0001));
}

TEST_CASE("[Stage][FirstPersonHorror] Leaving the stage mid sprint puts the view back") {
	HorrorRig rig;
	rig.enter();
	rig.eye->set_fov(75.0f);
	rig.controller->set_sprint_fov(10.0f);
	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.step(180);
	REQUIRE(rig.eye->get_fov() == doctest::Approx(85.0f).epsilon(0.005));

	rig.body->remove_child(rig.controller);
	CHECK(rig.eye->get_fov() == doctest::Approx(75.0f).epsilon(0.0001));
	rig.body->add_child(rig.controller);
}

TEST_CASE("[Stage][FirstPersonHorror] A view held at its limit comes back to where it started") {
	HorrorRig rig;
	rig.enter();
	rig.eye->set_fov(175.0f);
	rig.controller->set_sprint_fov(10.0f);
	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.step(180);
	CHECK(rig.eye->get_fov() == doctest::Approx(179.0f));

	rig.walk();
	rig.step(180);
	CHECK(rig.eye->get_fov() == doctest::Approx(175.0f).epsilon(0.0005));
}

TEST_CASE("[Stage][FirstPersonHorror] Changing the camera mid sprint puts the old one back and leaves the new one alone") {
	HorrorRig rig;
	rig.enter();
	Camera3D *other = heap_new(Camera3D);
	other->set_name("Other");
	rig.body->add_child(other);
	rig.eye->set_fov(75.0f);
	other->set_fov(60.0f);
	rig.controller->set_sprint_fov(10.0f);
	rig.controller->set_input(Vector2(0, -1), false, true);
	rig.step(180);
	REQUIRE(rig.eye->get_fov() == doctest::Approx(85.0f).epsilon(0.005));

	rig.controller->set_camera(EntityPath("../Other"));
	CHECK(rig.eye->get_fov() == doctest::Approx(75.0f).epsilon(0.0001));

	rig.walk();
	rig.step(180);
	CHECK(other->get_fov() == doctest::Approx(60.0f).epsilon(0.002));
	CHECK(rig.eye->get_fov() == doctest::Approx(75.0f).epsilon(0.0001));
}

TEST_CASE("[Stage][FirstPersonHorror] Look smoothing lags the shown turn and settles on the true view") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_look_smoothing(0.2f);

	rig.controller->look(Vector2(1.0f, 0.0f));
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(0.0f));
	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(1.0f));

	rig.step(3);
	CHECK(rig.body->get_global_rotation().y > 0.05f);
	CHECK(rig.body->get_global_rotation().y < 0.9f);

	rig.step(120);
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(1.0f).epsilon(0.005));
}

TEST_CASE("[Stage][FirstPersonHorror] Look smoothing turns the short way across the back of the view") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_look_smoothing(0.2f);
	rig.controller->look(Vector2(3.0f, 0.0f));
	rig.step(120);
	REQUIRE(rig.body->get_global_rotation().y == doctest::Approx(3.0f).epsilon(0.005));

	// The true yaw wraps to about minus 2.78. The short way crosses the wrap point, not zero.
	rig.controller->look(Vector2(0.5f, 0.0f));
	rig.step(2);
	CHECK(Math::abs(rig.body->get_global_rotation().y) > 2.5f);
	rig.step(120);
	CHECK(rig.body->get_global_rotation().y == doctest::Approx(rig.controller->get_view().get_yaw()).epsilon(0.005));
}

TEST_CASE("[Stage][FirstPersonHorror] The body still moves along the true view while the shown turn lags") {
	HorrorRig rig;
	rig.enter();
	rig.controller->set_look_smoothing(0.5f);
	rig.controller->look(Vector2(float(Math::PI) * 0.5f, 0.0f));
	rig.walk();
	rig.step(5);
	CHECK(rig.body->get_velocity().x < 0.0f);
	CHECK(rig.body->get_velocity().z == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("[Stage][FirstPersonHorror] Eye settings are held in range") {
	HorrorRig rig;
	rig.controller->set_bob_amount(-1.0f);
	CHECK(rig.controller->get_bob_amount() == 0.0f);
	rig.controller->set_bob_step_rate(-1.0f);
	CHECK(rig.controller->get_bob_step_rate() == 0.0f);
	rig.controller->set_landing_dip(-1.0f);
	CHECK(rig.controller->get_landing_dip() == 0.0f);
	rig.controller->set_tilt_angle(-1.0f);
	CHECK(rig.controller->get_tilt_angle() == 0.0f);
	rig.controller->set_lean_angle(-1.0f);
	CHECK(rig.controller->get_lean_angle() == 0.0f);
	rig.controller->set_lean_distance(-1.0f);
	CHECK(rig.controller->get_lean_distance() == 0.0f);
	rig.controller->set_sprint_fov(-1.0f);
	CHECK(rig.controller->get_sprint_fov() == 0.0f);
	rig.controller->set_shake_angle(-1.0f);
	CHECK(rig.controller->get_shake_angle() == 0.0f);
	rig.controller->set_look_smoothing(-1.0f);
	CHECK(rig.controller->get_look_smoothing() == 0.0f);
}

} // namespace TestFirstPersonHorror
