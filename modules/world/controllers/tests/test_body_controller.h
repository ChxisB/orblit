/**************************************************************************/
/*  test_body_controller.h                                                */

#pragma once

#include "../body_controller.h"
#include "../noise_model.h"
#include "controller_double.h"

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestBodyController {

struct Fixture {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	TestController *controller = heap_new(TestController);

	Fixture() {
		body->add_child(controller);
		Stage::get_singleton()->get_root()->add_child(body);
	}

	~Fixture() { heap_delete(body); }

	void tick(int in_count = 1) {
		for (int i = 0; i < in_count; i++) {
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

// A body holding a capsule that stands on its origin, with a controller beside it.
struct HeightRig {
	CharacterBody3D *body = heap_new(CharacterBody3D);
	CollisionShape3D *holder = heap_new(CollisionShape3D);
	Ref<CapsuleShape3D> capsule;
	TestController *controller = heap_new(TestController);

	HeightRig() {
		capsule.instantiate();
		capsule->set_radius(0.4f);
		capsule->set_height(1.8f);
		holder->set_shape(capsule);
		holder->set_position(Vector3(0.25f, 0.9f, 0));
		body->add_child(holder);
		body->add_child(controller);
	}

	~HeightRig() { heap_delete(body); }

	void enter() { Stage::get_singleton()->get_root()->add_child(body); }

	Ref<CapsuleShape3D> held() const { return holder->get_shape(); }
};

TEST_CASE("[Stage][BodyController] A height resizes the capsule and keeps its proportion and its offset") {
	HeightRig rig;
	rig.enter();
	rig.controller->set_height(0.9f);

	CHECK(rig.held()->get_height() == doctest::Approx(0.9f));
	CHECK(rig.held()->get_radius() == doctest::Approx(0.2f));
	CHECK(rig.holder->get_position().is_equal_approx(Vector3(0.25f, 0.45f, 0)));

	rig.controller->set_height(2.7f);
	CHECK(rig.held()->get_radius() == doctest::Approx(0.6f));
}

TEST_CASE("[Stage][BodyController] The capsule takes the height when the body enters the stage") {
	HeightRig rig;
	rig.controller->set_height(1.2f);
	CHECK(rig.capsule->get_height() == doctest::Approx(1.8f));

	rig.enter();
	CHECK(rig.held()->get_height() == doctest::Approx(1.2f));
}

TEST_CASE("[Stage][BodyController] A shared capsule is copied, so another body keeps its height") {
	HeightRig rig;
	rig.enter();
	rig.controller->set_height(1.2f);

	CHECK(rig.held() != rig.capsule);
	CHECK(rig.capsule->get_height() == doctest::Approx(1.8f));
}

TEST_CASE("[Stage][BodyController] An inactive controller leaves the shared body alone until it is activated") {
	HeightRig rig;
	rig.enter();
	rig.controller->deactivate();
	rig.controller->set_height(1.2f);
	CHECK(rig.held()->get_height() == doctest::Approx(1.8f));

	rig.controller->activate();
	CHECK(rig.held()->get_height() == doctest::Approx(1.2f));
}

TEST_CASE("[Stage][BodyController] A body without a capsule still takes a height") {
	Fixture fixture;
	fixture.controller->set_height(1.2f);
	CHECK(fixture.controller->get_height() == doctest::Approx(1.2f));
	CHECK(fixture.controller->views_applied == 1);
}

TEST_CASE("[Stage][BodyController] Each preset is its height in feet and reads back") {
	Fixture fixture;
	const float expected[] = { 0.9144f, 1.2192f, 1.524f, 1.8288f, 2.1336f };
	for (int i = 0; i < 5; i++) {
		const BodyController3D::HeightPreset preset = BodyController3D::HeightPreset(BodyController3D::HEIGHT_THREE_FEET + i);
		fixture.controller->set_height_preset(preset);
		CHECK(fixture.controller->get_height() == doctest::Approx(expected[i]));
		CHECK(fixture.controller->get_height_preset() == preset);
	}
}

TEST_CASE("[Stage][BodyController] A height that matches no preset reads as custom and the custom preset changes nothing") {
	Fixture fixture;
	CHECK(fixture.controller->get_height() == doctest::Approx(1.8f));
	CHECK(fixture.controller->get_height_preset() == BodyController3D::HEIGHT_CUSTOM);

	fixture.controller->set_height_preset(BodyController3D::HEIGHT_CUSTOM);
	CHECK(fixture.controller->get_height() == doctest::Approx(1.8f));
}

TEST_CASE("[Stage][BodyController] A height below the smallest is held at the smallest") {
	Fixture fixture;
	fixture.controller->set_height(0.0f);
	CHECK(fixture.controller->get_height() == doctest::Approx(0.3f));
	fixture.controller->set_height(-2.0f);
	CHECK(fixture.controller->get_height() == doctest::Approx(0.3f));
}

// A crouch lasts crouch_time seconds, so this many ticks reach either end with room to spare.
static constexpr int CROUCH_TICKS = 30;

TEST_CASE("[Stage][BodyController] A held crouch lowers the capsule and the eye, and letting go stands again") {
	HeightRig rig;
	rig.enter();
	rig.controller->set_crouch_height_scale(0.5f);
	const float standing_eye = rig.controller->get_current_height() * 0.9f;

	rig.controller->set_input(Vector2(), false, false, true);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.controller->get_crouch_amount() == 1.0f);
	CHECK(rig.controller->is_crouching());
	CHECK(rig.held()->get_height() == doctest::Approx(0.9f));
	CHECK(rig.holder->get_position().y == doctest::Approx(0.45f));
	CHECK(rig.controller->get_current_height() * 0.9f < standing_eye);

	rig.controller->set_input(Vector2(), false, false, false);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.controller->get_crouch_amount() == 0.0f);
	CHECK_FALSE(rig.controller->is_crouching());
	CHECK(rig.held()->get_height() == doctest::Approx(1.8f));
}

TEST_CASE("[Stage][BodyController] A crouch keeps the radius and a deep crouch never stretches the capsule") {
	HeightRig rig;
	rig.enter();
	const float radius = rig.held()->get_radius();
	rig.controller->set_crouch_time(0.0f);

	rig.controller->set_crouch_height_scale(0.6f);
	rig.controller->set_input(Vector2(), false, false, true);
	rig.controller->tick(1.0 / 60.0);
	CHECK(rig.held()->get_radius() == doctest::Approx(radius));

	rig.controller->set_crouch_height_scale(0.2f);
	rig.controller->set_input(Vector2(), false, false, false);
	rig.controller->tick(1.0 / 60.0);
	rig.controller->set_input(Vector2(), false, false, true);
	rig.controller->tick(1.0 / 60.0);
	CHECK(rig.held()->get_height() == doctest::Approx(0.36f));
	CHECK(rig.held()->get_radius() == doctest::Approx(0.18f));

	rig.controller->set_input(Vector2(), false, false, false);
	rig.controller->tick(1.0 / 60.0);
	CHECK(rig.held()->get_height() == doctest::Approx(1.8f));
	CHECK(rig.held()->get_radius() == doctest::Approx(radius));
}

TEST_CASE("[Stage][BodyController] A crouch slows the walk and the view follows the eye while it moves") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(0, -1), false, false, true);
	const int before = fixture.controller->views_applied;
	fixture.tick(CROUCH_TICKS);
	CHECK(fixture.controller->views_applied > before);
	CHECK(fixture.body->get_velocity().z > -fixture.controller->get_walk_speed());
	CHECK(fixture.body->get_velocity().z == doctest::Approx(-fixture.controller->get_walk_speed() * fixture.controller->get_crouch_speed_scale()));

	// A crouch at rest changes nothing, so the view is not applied again.
	const int settled = fixture.controller->views_applied;
	fixture.tick(5);
	CHECK(fixture.controller->views_applied == settled);
}

TEST_CASE("[Stage][BodyController] A toggled crouch stays down until the next press") {
	Fixture fixture;
	fixture.controller->set_crouch_toggle(true);
	CHECK(fixture.controller->is_crouch_toggle());

	fixture.controller->set_input(Vector2(), false, false, true);
	fixture.tick();
	fixture.controller->set_input(Vector2(), false, false, false);
	fixture.tick(CROUCH_TICKS);
	CHECK(fixture.controller->is_crouching());
	CHECK(fixture.controller->get_crouch_amount() == 1.0f);

	fixture.controller->set_input(Vector2(), false, false, true);
	fixture.tick();
	fixture.controller->set_input(Vector2(), false, false, false);
	fixture.tick(CROUCH_TICKS);
	CHECK_FALSE(fixture.controller->is_crouching());
	CHECK(fixture.controller->get_crouch_amount() == 0.0f);
}

TEST_CASE("[Stage][BodyController] A frozen body keeps its crouch") {
	Fixture fixture;
	fixture.controller->set_input(Vector2(), false, false, true);
	fixture.tick(CROUCH_TICKS);
	fixture.controller->set_frozen(true);
	fixture.tick(CROUCH_TICKS);
	CHECK(fixture.controller->get_crouch_amount() == 1.0f);
}

TEST_CASE("[Stage][BodyController] A low ceiling keeps the body down after the button is released") {
	HeightRig rig;
	rig.enter();
	rig.controller->set_input(Vector2(), false, false, true);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}

	// The slab's underside is 1.2 m up, above the crouched head (1.08 m) and below the standing head (1.8 m).
	StaticBody3D *ceiling = heap_new(StaticBody3D);
	CollisionShape3D *slab = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(4, 1, 4));
	slab->set_shape(box);
	ceiling->add_child(slab);
	ceiling->set_position(Vector3(0, 1.7f, 0));
	Stage::get_singleton()->get_root()->add_child(ceiling);

	rig.controller->set_input(Vector2(), false, false, false);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.controller->is_crouching());
	CHECK(rig.controller->get_crouch_amount() == 1.0f);

	heap_delete(ceiling);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK_FALSE(rig.controller->is_crouching());
	CHECK(rig.controller->get_crouch_amount() == 0.0f);
}

TEST_CASE("[Stage][BodyController] A switch hands the next controller a standing capsule") {
	HeightRig rig;
	rig.enter();
	rig.controller->set_input(Vector2(), false, false, true);
	for (int i = 0; i < CROUCH_TICKS; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.held()->get_height() < 1.8f);

	rig.controller->deactivate();
	CHECK(rig.held()->get_height() == doctest::Approx(1.8f));
	CHECK(rig.controller->get_crouch_amount() == 0.0f);

	rig.controller->activate();
	CHECK_FALSE(rig.controller->is_crouching());
}

TEST_CASE("[Stage][BodyController] Crouch settings are held in range") {
	Fixture fixture;
	fixture.controller->set_crouch_height_scale(0.0f);
	CHECK(fixture.controller->get_crouch_height_scale() == doctest::Approx(BodyController3D::MIN_CROUCH_HEIGHT_SCALE));
	fixture.controller->set_crouch_height_scale(3.0f);
	CHECK(fixture.controller->get_crouch_height_scale() == 1.0f);
	fixture.controller->set_crouch_speed_scale(-1.0f);
	CHECK(fixture.controller->get_crouch_speed_scale() == 0.0f);
	fixture.controller->set_crouch_time(-1.0f);
	CHECK(fixture.controller->get_crouch_time() == 0.0f);
}

TEST_CASE("[Stage][BodyController] A controller with no body above it warns") {
	TestController *lonely = heap_new(TestController);
	CHECK(lonely->get_configuration_warnings().size() == 1);
	heap_delete(lonely);

	Fixture fixture;
	CHECK(fixture.controller->get_configuration_warnings().is_empty());
}

// A body that reaches full speed in one tick, so a test reads the speed the controller reports.
static void make_snappy(BodyController3D *in_controller) {
	in_controller->set_ground_acceleration(1000.0f);
	in_controller->set_air_acceleration(1000.0f);
}

TEST_CASE("[Stage][BodyController] Without a sprint limit the pool never empties") {
	Fixture fixture;
	SIGNAL_WATCH(fixture.controller, "exhausted");
	fixture.controller->set_input(Vector2(0, -1), false, true);
	fixture.tick(600);
	CHECK(fixture.controller->is_sprinting());
	CHECK(fixture.controller->get_stamina_ratio() == 1.0f);
	SIGNAL_CHECK_FALSE("exhausted");
	SIGNAL_UNWATCH(fixture.controller, "exhausted");
}

TEST_CASE("[Stage][BodyController] A held sprint drains the pool, empties it and drops to a walk") {
	Fixture fixture;
	make_snappy(fixture.controller);
	fixture.controller->set_sprint_seconds(1.0f);
	SIGNAL_WATCH(fixture.controller, "exhausted");
	fixture.controller->set_input(Vector2(0, -1), false, true);

	fixture.tick(30);
	CHECK(fixture.controller->get_stamina_ratio() == doctest::Approx(0.5f).epsilon(0.05));
	const float sprint_speed = Vector2(fixture.body->get_velocity().x, fixture.body->get_velocity().z).length();
	CHECK(sprint_speed == doctest::Approx(fixture.controller->get_walk_speed() * fixture.controller->get_sprint_scale()));

	fixture.tick(40);
	SIGNAL_CHECK("exhausted", { {} });
	CHECK_FALSE(fixture.controller->is_sprinting());
	const float tired_speed = Vector2(fixture.body->get_velocity().x, fixture.body->get_velocity().z).length();
	CHECK(tired_speed == doctest::Approx(fixture.controller->get_walk_speed()));
	SIGNAL_UNWATCH(fixture.controller, "exhausted");
}

TEST_CASE("[Stage][BodyController] Sprint comes back once the pool refills past the recovery level") {
	Fixture fixture;
	fixture.controller->set_sprint_seconds(0.5f);
	fixture.controller->set_sprint_refill_seconds(1.0f);
	fixture.controller->set_input(Vector2(0, -1), false, true);
	fixture.tick(35);
	REQUIRE_FALSE(fixture.controller->is_sprinting());

	SIGNAL_WATCH(fixture.controller, "recovered");
	fixture.controller->set_input(Vector2(0, -1), false, false);
	fixture.tick(40);
	SIGNAL_CHECK_FALSE("recovered");
	fixture.tick(60);
	SIGNAL_CHECK("recovered", { {} });

	fixture.controller->set_input(Vector2(0, -1), false, true);
	fixture.tick();
	CHECK(fixture.controller->is_sprinting());
	SIGNAL_UNWATCH(fixture.controller, "recovered");
}

TEST_CASE("[Stage][BodyController] Holding sprint without moving, or while crouched, does not drain") {
	Fixture fixture;
	fixture.controller->set_sprint_seconds(1.0f);

	fixture.controller->set_input(Vector2(), false, true);
	fixture.tick(60);
	CHECK_FALSE(fixture.controller->is_sprinting());
	CHECK(fixture.controller->get_stamina_ratio() == 1.0f);

	fixture.controller->set_input(Vector2(), false, false, true);
	fixture.tick(CROUCH_TICKS);
	fixture.controller->set_input(Vector2(0, -1), false, true, true);
	fixture.tick(CROUCH_TICKS);
	CHECK_FALSE(fixture.controller->is_sprinting());
	CHECK(fixture.controller->get_stamina_ratio() == 1.0f);
}

TEST_CASE("[Stage][BodyController] Sprint settings are held in range") {
	Fixture fixture;
	fixture.controller->set_sprint_seconds(-3.0f);
	CHECK(fixture.controller->get_sprint_seconds() == 0.0f);
	fixture.controller->set_sprint_refill_seconds(-3.0f);
	CHECK(fixture.controller->get_sprint_refill_seconds() == 0.0f);
	fixture.controller->set_walk_noise_radius(-3.0f);
	CHECK(fixture.controller->get_walk_noise_radius() == 0.0f);
}

TEST_CASE("[Stage][BodyController] The noise radius follows the pace and is zero until a radius is set") {
	Fixture fixture;
	make_snappy(fixture.controller);
	fixture.controller->set_input(Vector2(0, -1), false, false);
	fixture.tick();
	CHECK(fixture.controller->get_current_noise_radius() == 0.0f);

	fixture.controller->set_walk_noise_radius(10.0f);
	CHECK(fixture.controller->get_current_noise_radius() == doctest::Approx(10.0f));

	fixture.controller->set_input(Vector2(0, -1), false, true);
	fixture.tick();
	const float sprint_ratio = fixture.controller->get_sprint_scale();
	CHECK(fixture.controller->get_current_noise_radius() == doctest::Approx(10.0f * sprint_ratio * NoiseModel::SPRINT_SCALE));

	fixture.controller->set_input(Vector2(), false, false);
	fixture.tick();
	CHECK(fixture.controller->get_current_noise_radius() == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("[Stage][BodyController] A crouched body is quieter than a walking one") {
	Fixture fixture;
	make_snappy(fixture.controller);
	fixture.controller->set_walk_noise_radius(10.0f);
	fixture.controller->set_input(Vector2(0, -1), false, false);
	fixture.tick(CROUCH_TICKS);
	const float walking = fixture.controller->get_current_noise_radius();

	fixture.controller->set_input(Vector2(0, -1), false, false, true);
	fixture.tick(CROUCH_TICKS);
	CHECK(fixture.controller->get_current_noise_radius() < 0.5f * walking);
}

// A body only moves when the stage reports a frame time, and a test has no loop to report one.
struct FrameClock {
	FrameClock() { Stage::get_singleton()->process(1.0 / 60.0); }
	~FrameClock() { Stage::get_singleton()->process(0.0); }
};

// A slab whose top face is at the given height, under the body.
static StaticBody3D *add_floor(float in_top) {
	StaticBody3D *floor = heap_new(StaticBody3D);
	CollisionShape3D *slab = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box;
	box.instantiate();
	box->set_size(Vector3(8, 1, 8));
	slab->set_shape(box);
	floor->add_child(slab);
	floor->set_position(Vector3(0, in_top - 0.5f, 0));
	Stage::get_singleton()->get_root()->add_child(floor);
	return floor;
}

TEST_CASE("[Stage][BodyController] A fall that ends on the floor reports the landing speed once") {
	FrameClock clock;
	HeightRig rig;
	rig.enter();
	StaticBody3D *floor = add_floor(-2.5f);
	SIGNAL_WATCH(rig.controller, "landed");

	for (int i = 0; i < 90; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.body->is_on_floor());
	// Gravity over a 2.5 m drop is about ten meters a second.
	CHECK(rig.controller->landing_seen > 8.0f);
	CHECK(rig.controller->landing_seen < 12.0f);

	SIGNAL_CHECK("landed", { { rig.controller->landing_seen } });

	SIGNAL_DISCARD("landed");
	for (int i = 0; i < 30; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	SIGNAL_CHECK_FALSE("landed");
	SIGNAL_UNWATCH(rig.controller, "landed");
	heap_delete(floor);
}

TEST_CASE("[Stage][BodyController] A step down too small to hurt does not report a landing") {
	FrameClock clock;
	HeightRig rig;
	rig.enter();
	StaticBody3D *floor = add_floor(-0.05f);
	SIGNAL_WATCH(rig.controller, "landed");

	for (int i = 0; i < 30; i++) {
		rig.controller->tick(1.0 / 60.0);
	}
	CHECK(rig.body->is_on_floor());
	CHECK(rig.controller->landing_seen == 0.0f);
	SIGNAL_CHECK_FALSE("landed");
	SIGNAL_UNWATCH(rig.controller, "landed");
	heap_delete(floor);
}

} // namespace TestBodyController
