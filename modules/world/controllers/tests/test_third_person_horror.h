/**************************************************************************/
/*  test_third_person_horror.h                                            */

#pragma once

#include "../boom_math.h"
#include "../camera_boom.h"
#include "test_third_person_controller.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestThirdPersonHorror {

constexpr float DELTA = 1.0f / 60.0f;

TEST_CASE("[ThirdPersonHorror] The shoulder side eases to the mirror and back, and a zero speed snaps") {
	CHECK(ease_side(1.0f, true, 0.0f, DELTA) == -1.0f);
	CHECK(ease_side(-1.0f, false, 0.0f, DELTA) == 1.0f);

	const float one_frame = ease_side(1.0f, true, 8.0f, DELTA);
	CHECK(one_frame < 1.0f);
	CHECK(one_frame > -1.0f);

	float side = 1.0f;
	for (int i = 0; i < 300; i++) {
		side = ease_side(side, true, 8.0f, DELTA);
		CHECK(side >= -1.0f);
	}
	CHECK(side == doctest::Approx(-1.0f));
}

TEST_CASE("[ThirdPersonHorror] A trailing pivot follows at once with no lag and drags behind with a lag") {
	const Vector3 here(0, 0, 0);
	const Vector3 there(10, 0, 0);
	CHECK(trail_pivot(here, there, 0.0f, DELTA) == there);

	const Vector3 one_frame = trail_pivot(here, there, 0.5f, DELTA);
	CHECK(one_frame.x > 0.0f);
	CHECK(one_frame.x < 5.0f);

	Vector3 slow = here;
	Vector3 fast = here;
	for (int i = 0; i < 30; i++) {
		slow = trail_pivot(slow, there, 0.5f, 1.0f / 30.0f);
	}
	for (int i = 0; i < 144; i++) {
		fast = trail_pivot(fast, there, 0.5f, 1.0f / 144.0f);
	}
	CHECK(slow.x == doctest::Approx(fast.x).epsilon(0.001));
}

#ifndef PHYSICS_SPATIAL_DISABLED
// A boom and a camera in the open, so a follow reaches the whole arm.
struct OpenBoom {
	CameraBoom3D *boom = heap_new(CameraBoom3D);
	Camera3D *camera = heap_new(Camera3D);

	OpenBoom() {
		boom->add_child(camera);
		Stage::get_singleton()->get_root()->add_child(boom);
		boom->set_length(4.0f);
	}

	~OpenBoom() { heap_delete(boom); }

	void follow(int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
			boom->follow(DELTA);
		}
	}
};

TEST_CASE("[Stage][ThirdPersonHorror] Swapping the shoulder mirrors the offset by easing across") {
	OpenBoom rig;
	rig.boom->set_shoulder_offset(Vector2(1.0f, 0.0f));
	rig.follow();
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(1, 0, 4)));

	rig.boom->set_swap_shoulder(true);
	rig.follow();
	CHECK(rig.camera->get_global_position().x < 1.0f);
	CHECK(rig.camera->get_global_position().x > -1.0f);

	rig.follow(240);
	CHECK(rig.camera->get_global_position().x == doctest::Approx(-1.0f).epsilon(0.01));
	CHECK(rig.camera->get_global_position().z == doctest::Approx(4.0f).epsilon(0.01));

	rig.boom->set_swap_shoulder(false);
	rig.follow(240);
	CHECK(rig.camera->get_global_position().x == doctest::Approx(1.0f).epsilon(0.01));
}

TEST_CASE("[Stage][ThirdPersonHorror] A boom that starts swapped does not slide in from the other side") {
	OpenBoom rig;
	rig.boom->set_shoulder_offset(Vector2(1.0f, 0.0f));
	rig.boom->set_swap_shoulder(true);
	rig.follow();
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(-1, 0, 4)));
}

TEST_CASE("[Stage][ThirdPersonHorror] A swap speed of zero mirrors the offset at once") {
	OpenBoom rig;
	rig.boom->set_shoulder_offset(Vector2(1.0f, 0.5f));
	rig.boom->set_shoulder_swap_speed(0.0f);
	rig.follow();
	rig.boom->set_swap_shoulder(true);
	rig.follow();
	CHECK(rig.camera->get_global_position().x == doctest::Approx(-1.0f).epsilon(0.01));
	CHECK(rig.camera->get_global_position().y == doctest::Approx(0.5f).epsilon(0.01));
}

TEST_CASE("[Stage][ThirdPersonHorror] Trauma shakes the held camera and the shake dies away") {
	OpenBoom rig;
	rig.boom->set_shake_angle(0.1f);
	rig.follow(30);
	CHECK(rig.camera->get_rotation().is_zero_approx());

	rig.boom->add_trauma(1.0f);
	rig.follow(2);
	CHECK(rig.camera->get_rotation().length() > 0.005f);

	rig.follow(90);
	CHECK(rig.camera->get_rotation().is_zero_approx());
}

TEST_CASE("[Stage][ThirdPersonHorror] The shake adds to the turn the camera already has") {
	OpenBoom rig;
	rig.camera->set_rotation(Vector3(0.3f, 0.0f, 0.0f));
	rig.boom->set_shake_angle(0.1f);
	rig.boom->add_trauma(1.0f);
	rig.follow(2);
	CHECK_FALSE(rig.camera->get_rotation().is_equal_approx(Vector3(0.3f, 0.0f, 0.0f)));

	rig.follow(90);
	CHECK(rig.camera->get_rotation().is_equal_approx(Vector3(0.3f, 0.0f, 0.0f)));
}

TEST_CASE("[Stage][ThirdPersonHorror] Trauma does nothing while the shake angle is zero") {
	OpenBoom rig;
	rig.camera->set_rotation(Vector3(0.3f, 0.0f, 0.0f));
	rig.boom->add_trauma(1.0f);
	rig.follow(5);
	CHECK(rig.camera->get_rotation().is_equal_approx(Vector3(0.3f, 0.0f, 0.0f)));
}

TEST_CASE("[Stage][ThirdPersonHorror] A lag leaves the camera behind a jump of the pivot and it catches up") {
	OpenBoom rig;
	rig.boom->set_camera_lag(0.5f);
	rig.follow();

	rig.boom->set_global_position(Vector3(10, 0, 0));
	rig.follow();
	CHECK(rig.camera->get_global_position().x < 9.0f);

	rig.follow(600);
	CHECK(rig.camera->get_global_position().is_equal_approx(Vector3(10, 0, 4)));
}

TEST_CASE("[Stage][ThirdPersonHorror] With no lag the camera moves with the pivot in one frame") {
	OpenBoom rig;
	rig.follow();
	rig.boom->set_global_position(Vector3(10, 0, 0));
	rig.follow();
	CHECK(rig.camera->get_global_position().x == doctest::Approx(10.0f));
}

TEST_CASE("[Stage][ThirdPersonHorror] Boom settings are held in range") {
	OpenBoom rig;
	rig.boom->set_shoulder_swap_speed(-1.0f);
	CHECK(rig.boom->get_shoulder_swap_speed() == 0.0f);
	rig.boom->set_camera_lag(-1.0f);
	CHECK(rig.boom->get_camera_lag() == 0.0f);
	rig.boom->set_shake_angle(-1.0f);
	CHECK(rig.boom->get_shake_angle() == 0.0f);
}

using Rig = TestThirdPersonController::Rig;

TEST_CASE("[Stage][ThirdPersonHorror] The default style is camera relative") {
	Rig rig;
	CHECK(rig.controller->get_control_style() == ThirdPersonController3D::STYLE_CAMERA_RELATIVE);
}

TEST_CASE("[Stage][ThirdPersonHorror] Tank forward goes along the body facing and not the camera") {
	Rig rig;
	rig.body->set_rotation(Vector3(0, float(Math::PI) * 0.5f, 0));
	rig.enter();
	rig.controller->set_control_style(ThirdPersonController3D::STYLE_TANK);
	rig.controller->look(Vector2(1.0f, 0.0f));
	rig.controller->set_input(Vector2(0, -1), false, false);
	rig.tick(5);

	CHECK(rig.body->get_velocity().x < 0.0f);
	CHECK(rig.body->get_velocity().z == doctest::Approx(0.0f).epsilon(0.001));
	CHECK(rig.get_body_yaw() == doctest::Approx(float(Math::PI) * 0.5f));
}

TEST_CASE("[Stage][ThirdPersonHorror] Tank back goes the other way along the facing") {
	Rig rig;
	rig.enter();
	rig.controller->set_control_style(ThirdPersonController3D::STYLE_TANK);
	rig.controller->set_input(Vector2(0, 1), false, false);
	rig.tick(5);

	CHECK(rig.body->get_velocity().z > 0.0f);
	CHECK(rig.body->get_velocity().x == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("[Stage][ThirdPersonHorror] Tank sideways turns the body on the spot and the camera turns with it") {
	Rig rig;
	rig.enter();
	rig.controller->set_control_style(ThirdPersonController3D::STYLE_TANK);
	rig.controller->set_tank_turn_speed(1.0f);

	rig.controller->set_input(Vector2(-1, 0), false, false);
	rig.tick(60);
	CHECK(rig.get_body_yaw() == doctest::Approx(1.0f).epsilon(0.01));
	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(1.0f).epsilon(0.01));
	CHECK(rig.body->get_velocity().x == doctest::Approx(0.0f).epsilon(0.001));
	CHECK(rig.body->get_velocity().z == doctest::Approx(0.0f).epsilon(0.001));
	CHECK(rig.boom->get_global_basis().is_equal_approx(rig.controller->get_view().get_basis()));

	rig.controller->set_input(Vector2(1, 0), false, false);
	rig.tick(120);
	CHECK(rig.get_body_yaw() == doctest::Approx(-1.0f).epsilon(0.01));
}

TEST_CASE("[Stage][ThirdPersonHorror] A tank body that is frozen does not turn") {
	Rig rig;
	rig.enter();
	rig.controller->set_control_style(ThirdPersonController3D::STYLE_TANK);
	rig.controller->set_frozen(true);
	rig.controller->set_input(Vector2(-1, 0), false, false);
	rig.tick(30);
	CHECK(rig.get_body_yaw() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][ThirdPersonHorror] Tank turn speed is held in range") {
	Rig rig;
	rig.controller->set_tank_turn_speed(-1.0f);
	CHECK(rig.controller->get_tank_turn_speed() == 0.0f);
}
#endif // PHYSICS_SPATIAL_DISABLED

} // namespace TestThirdPersonHorror
