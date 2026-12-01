/**************************************************************************/
/*  test_body_controller.h                                                */

#pragma once

#include "../body_controller.h"
#include "controller_double.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestBodyController {

struct Fixture {
	CharacterBody3D *body = memnew(CharacterBody3D);
	TestController *controller = memnew(TestController);

	Fixture() {
		body->add_child(controller);
		Stage::get_singleton()->get_root()->add_child(body);
	}

	~Fixture() { memdelete(body); }

	void tick(int p_count = 1) {
		for (int i = 0; i < p_count; i++) {
			controller->tick(1.0 / 60.0);
		}
	}
};

TEST_CASE("[Stage][BodyController] Input moves the body") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(1, 0), false, false);
	fixture.tick();
	CHECK(fixture.body->get_velocity().x > 0.0f);
}

TEST_CASE("[Stage][BodyController] A frozen controller ignores input and still falls") {
	Fixture fixture;
	fixture.controller->set_frozen(true);
	fixture.controller->set_input(Vector2(1, 0), true, false);
	fixture.tick();
	CHECK(fixture.body->get_velocity().x == 0.0f);
	CHECK(fixture.body->get_velocity().y < 0.0f);
	CHECK(fixture.controller->is_frozen());
}

TEST_CASE("[Stage][BodyController] A press that ends before the tick still counts") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(), true, false);
	fixture.controller->set_input(Vector2(), false, false);
	fixture.tick();
	CHECK(fixture.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK(fixture.controller->last_input.is_held(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[Stage][BodyController] A held button is pressed once over two ticks") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(), true, false);
	fixture.tick();
	CHECK(fixture.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
	fixture.tick();
	CHECK_FALSE(fixture.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK(fixture.controller->last_input.is_held(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[Stage][BodyController] An inactive controller does not tick and activation resets the motor") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(1, 0), false, false);
	fixture.tick(5);
	CHECK(fixture.controller->capture_state().velocity.x > 0.0f);

	fixture.controller->deactivate();
	CHECK_FALSE(fixture.controller->is_active());
	const Vector3 before = fixture.controller->capture_state().velocity;
	fixture.tick(5);
	CHECK(fixture.controller->capture_state().velocity == before);

	fixture.controller->activate();
	CHECK(fixture.controller->is_active());
	CHECK(fixture.controller->capture_state().velocity == Vector3());
}

TEST_CASE("[Stage][BodyController] An inactive controller ignores input and look") {
	Fixture fixture;
	fixture.controller->deactivate();
	fixture.controller->look(Vector2(0.5f, 0.2f));
	fixture.controller->set_input(Vector2(1, 0), true, false);
	CHECK(fixture.controller->views_applied == 0);
	CHECK(fixture.controller->get_view().get_yaw() == 0.0f);

	fixture.controller->activate();
	fixture.tick();
	CHECK(fixture.body->get_velocity().x == 0.0f);
	CHECK_FALSE(fixture.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[Stage][BodyController] Activation drops intent left from before") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(1, 0), true, false);
	fixture.controller->deactivate();
	fixture.controller->activate();
	fixture.tick();
	CHECK(fixture.body->get_velocity().x == 0.0f);
	CHECK_FALSE(fixture.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[Stage][BodyController] State adopted after activation survives and before it is cleared") {
	Fixture fixture;
	const ControllerState incoming{ Vector3(1, 2, 3), Vector3(0, 0, -4), ViewAngles(0.5f, 0.25f) };

	fixture.controller->activate();
	fixture.controller->adopt_state(incoming);
	const ControllerState kept = fixture.controller->capture_state();
	CHECK(kept.position.is_equal_approx(incoming.position));
	CHECK(kept.velocity == incoming.velocity);
	CHECK(kept.view.get_yaw() == doctest::Approx(0.5f));
	CHECK(kept.view.get_pitch() == doctest::Approx(0.25f));

	fixture.controller->activate();
	CHECK(fixture.controller->capture_state().velocity == Vector3());
}

TEST_CASE("[Stage][BodyController] A handed view is held inside this controller's pitch limit") {
	Fixture fixture;
	fixture.controller->set_pitch_limit(0.5f);
	fixture.controller->adopt_state({ Vector3(), Vector3(), ViewAngles(0.0f, 1.2f) });
	CHECK(fixture.controller->get_view().get_pitch() == doctest::Approx(0.5f));
}

TEST_CASE("[Stage][BodyController] Look turns the view at once and the pitch limit clamps it") {
	Fixture fixture;
	fixture.controller->set_pitch_limit(0.5f);
	fixture.controller->look(Vector2(0.25f, 2.0f));
	CHECK(fixture.controller->views_applied == 1);
	CHECK(fixture.controller->get_view().get_yaw() == doctest::Approx(0.25f));
	CHECK(fixture.controller->get_view().get_pitch() == doctest::Approx(0.5f));

	fixture.controller->look(Vector2());
	CHECK(fixture.controller->views_applied == 1);
}

TEST_CASE("[Stage][BodyController] A negative setting is held at zero") {
	Fixture fixture;
	fixture.controller->set_walk_speed(-3.0f);
	fixture.controller->set_coyote_time(-1.0f);
	CHECK(fixture.controller->get_walk_speed() == 0.0f);
	CHECK(fixture.controller->get_coyote_time() == 0.0f);
}

TEST_CASE("[Stage][BodyController] A controller with no body above it warns") {
	TestController *lonely = memnew(TestController);
	CHECK(lonely->get_configuration_warnings().size() == 1);
	memdelete(lonely);

	Fixture fixture;
	CHECK(fixture.controller->get_configuration_warnings().is_empty());
}

} // namespace TestBodyController
