/**************************************************************************/
/*  test_samplers.h                                                       */

#pragma once

#include "../device_sampler.h"
#include "../first_person_controller.h"
#include "../screen_sampler.h"
#include "controller_double.h"

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/button.h"
#include "tests/display_system_mock.h"
#include "tests/test_macros.h"

namespace TestSamplers {

using TestBodyController::TestController;

// A holder with a body and its controller. The test adds a sampler and then enters the stage.
struct Rig {
	Entity *holder = memnew(Entity);
	CharacterBody3D *body = memnew(CharacterBody3D);
	TestController *controller = memnew(TestController);

	Rig() {
		body->set_name("Body");
		controller->set_name("Controller");
		body->add_child(controller);
		holder->add_child(body);
	}

	~Rig() { memdelete(holder); }

	void enter() { Stage::get_singleton()->get_root()->add_child(holder); }
	void step() { Stage::get_singleton()->physics_process(1.0 / 60.0); }
	void frame(double p_delta) { Stage::get_singleton()->process(p_delta); }
};

// The input state outlives an erased action, so every rig adds fresh names.
struct DeviceActions {
	StringName left, right, forward, back, jump, sprint, lean_left, lean_right;

	DeviceActions() {
		static int serial = 0;
		const String prefix = "sampler_test_" + itos(serial++) + "_";
		left = add(prefix + "left");
		right = add(prefix + "right");
		forward = add(prefix + "forward");
		back = add(prefix + "back");
		jump = add(prefix + "jump");
		sprint = add(prefix + "sprint");
		lean_left = add(prefix + "lean_left");
		lean_right = add(prefix + "lean_right");
	}

	~DeviceActions() {
		for (const StringName &action : { left, right, forward, back, jump, sprint, lean_left, lean_right }) {
			InputMap::get_singleton()->erase_action(action);
		}
	}

	static StringName add(const String &p_name) {
		InputMap::get_singleton()->add_action(p_name);
		return p_name;
	}

	void apply_to(DeviceSampler *p_sampler) const {
		p_sampler->set_action_left(left);
		p_sampler->set_action_right(right);
		p_sampler->set_action_forward(forward);
		p_sampler->set_action_back(back);
		p_sampler->set_action_jump(jump);
		p_sampler->set_action_sprint(sprint);
		p_sampler->set_action_lean_left(lean_left);
		p_sampler->set_action_lean_right(lean_right);
	}
};

static DeviceSampler *add_device_sampler(Rig &p_rig, const DeviceActions &p_actions) {
	DeviceSampler *sampler = memnew(DeviceSampler);
	p_actions.apply_to(sampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	p_rig.holder->add_child(sampler);
	return sampler;
}

TEST_CASE("[Stage][DeviceSampler] A held action reaches the controller in the same step") {
	Rig rig;
	DeviceActions actions;
	add_device_sampler(rig, actions);
	rig.enter();
	Input *input = Input::get_singleton();

	// The sampler runs first, so the controller sees this tick's move and not the last one.
	input->action_press(actions.forward);
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(0, -1)));

	input->action_release(actions.forward);
	rig.step();
	CHECK(rig.controller->last_input.get_move() == Vector2());
}

TEST_CASE("[Stage][DeviceSampler] Jump and sprint reach the controller") {
	Rig rig;
	DeviceActions actions;
	add_device_sampler(rig, actions);
	rig.enter();
	Input *input = Input::get_singleton();

	input->action_press(actions.jump);
	input->action_press(actions.sprint);
	rig.step();
	CHECK(rig.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));

	input->action_release(actions.jump);
	input->action_release(actions.sprint);
	rig.step();
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));
}

TEST_CASE("[Stage][DeviceSampler] A held crouch action reaches the controller") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	static int serial = 0;
	const StringName crouch = DeviceActions::add("sampler_test_crouch_" + itos(serial++));
	sampler->set_action_crouch(crouch);
	rig.enter();
	Input *input = Input::get_singleton();

	input->action_press(crouch);
	rig.step();
	CHECK(rig.controller->last_input.is_held(ControlInput::BUTTON_CROUCH));
	CHECK(rig.controller->last_input.was_pressed(ControlInput::BUTTON_CROUCH));

	input->action_release(crouch);
	rig.step();
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_CROUCH));
	InputMap::get_singleton()->erase_action(crouch);
}

TEST_CASE("[Stage][DeviceSampler] A project with no crouch action still walks") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_action_crouch("sampler_test_no_such_crouch");
	rig.enter();

	Input::get_singleton()->action_press(actions.forward);
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(0, -1)));
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_CROUCH));
	CHECK(sampler->get_configuration_warnings().is_empty());
	Input::get_singleton()->action_release(actions.forward);
}

// A first person controller beside the test controller, for the actions only a head can take.
static FirstPersonController3D *add_head(Rig &p_rig) {
	FirstPersonController3D *head = memnew(FirstPersonController3D);
	head->set_name("Head");
	p_rig.body->add_child(head);
	return head;
}

TEST_CASE("[Stage][DeviceSampler] Lean actions lean a first person controller and both together cancel") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_controller(EntityPath("../Body/Head"));
	FirstPersonController3D *head = add_head(rig);
	rig.enter();
	Input *input = Input::get_singleton();

	input->action_press(actions.lean_right);
	rig.step();
	CHECK(head->get_lean() == 1.0f);

	input->action_press(actions.lean_left);
	rig.step();
	CHECK(head->get_lean() == 0.0f);

	input->action_release(actions.lean_right);
	rig.step();
	CHECK(head->get_lean() == -1.0f);

	input->action_release(actions.lean_left);
	rig.step();
	CHECK(head->get_lean() == 0.0f);
}

TEST_CASE("[Stage][DeviceSampler] An idle lean pair leaves a lean the game set") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_controller(EntityPath("../Body/Head"));
	FirstPersonController3D *head = add_head(rig);
	head->set_lean(1.0f);
	rig.enter();

	rig.step();
	rig.step();
	CHECK(head->get_lean() == 1.0f);
}

TEST_CASE("[Stage][DeviceSampler] A project with no lean actions does not lean and raises no warning") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_controller(EntityPath("../Body/Head"));
	sampler->set_action_lean_left("sampler_test_no_such_lean_left");
	sampler->set_action_lean_right("sampler_test_no_such_lean_right");
	FirstPersonController3D *head = add_head(rig);
	rig.enter();

	Input::get_singleton()->action_press(actions.forward);
	rig.step();
	CHECK(head->get_lean() == 0.0f);
	CHECK(sampler->get_configuration_warnings().is_empty());
	Input::get_singleton()->action_release(actions.forward);
}

TEST_CASE("[Stage][DeviceSampler] A lean action on a controller that cannot lean does nothing") {
	Rig rig;
	DeviceActions actions;
	add_device_sampler(rig, actions);
	rig.enter();

	Input::get_singleton()->action_press(actions.lean_left);
	rig.step();
	CHECK(rig.controller->last_input.get_move() == Vector2());
	Input::get_singleton()->action_release(actions.lean_left);
}

TEST_CASE("[Stage][DeviceSampler] Mouse motion turns the view by the sensitivity") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_sensitivity(0.01f);
	rig.enter();

	sampler->turn(Vector2(10, -5));
	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(-0.1f));
	CHECK(rig.controller->get_view().get_pitch() == doctest::Approx(0.05f));
}

TEST_CASE("[DeviceSampler] A resting stick does not look and a pushed stick does") {
	DeviceSampler *sampler = memnew(DeviceSampler);
	sampler->set_stick_look_speed(2.0f);

	CHECK(sampler->get_stick_look(Vector2(0.1f, 0.1f), 0.5) == Vector2());
	CHECK(sampler->get_stick_look(Vector2(1, 0), 0.5).is_equal_approx(Vector2(-1, 0)));
	memdelete(sampler);
}

TEST_CASE("[Stage][DeviceSampler] A missing action reads nothing and does not crash") {
	Rig rig;
	DeviceSampler *sampler = memnew(DeviceSampler);
	sampler->set_action_left("sampler_test_missing");
	sampler->set_controller(EntityPath("../Body/Controller"));
	rig.holder->add_child(sampler);

	ERR_PRINT_OFF;
	rig.enter();
	rig.step();
	ERR_PRINT_ON;
	CHECK(rig.controller->last_input.get_move() == Vector2());
	CHECK_FALSE(sampler->get_configuration_warnings().is_empty());
}

TEST_CASE("[Stage][DeviceSampler] An action added after the start is read from then on") {
	Rig rig;
	DeviceActions actions;
	DeviceSampler *sampler = add_device_sampler(rig, actions);
	sampler->set_action_left("sampler_test_late");

	ERR_PRINT_OFF;
	rig.enter();
	rig.step();
	ERR_PRINT_ON;
	CHECK(rig.controller->last_input.get_move() == Vector2());

	InputMap::get_singleton()->add_action("sampler_test_late");
	Input::get_singleton()->action_press("sampler_test_late");
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(-1, 0)));
	Input::get_singleton()->action_release("sampler_test_late");
	InputMap::get_singleton()->erase_action("sampler_test_late");
}

// The base sits at (100, 100) with a radius of 50.
static VirtualJoystick *add_stick(Rig &p_rig, const String &p_name) {
	VirtualJoystick *stick = memnew(VirtualJoystick);
	stick->set_name(p_name);
	p_rig.holder->add_child(stick);
	stick->set_size(Size2(200, 200));
	stick->set_position(Point2());
	stick->set_joystick_size(100);
	return stick;
}

static void push_stick(const Vector2 &p_offset) {
	SEND_GUI_TOUCH_EVENT(Point2(100, 100), true, false);
	Ref<InputEventScreenDrag> event;
	event.instantiate();
	event->set_position(Point2(100, 100) + p_offset);
	_SEND_DISPLAYSYSTEM_EVENT(event);
	MessageQueue::get_singleton()->flush();
}

static void release_stick() {
	SEND_GUI_TOUCH_EVENT(Point2(100, 100), false, false);
}

TEST_CASE("[Stage][ScreenSampler] A half pushed stick pushes its value") {
	Rig rig;
	add_stick(rig, "MoveStick");
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	sampler->set_move_stick(EntityPath("../MoveStick"));
	rig.holder->add_child(sampler);
	rig.enter();

	push_stick(Vector2(25, 0));
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(0.5f, 0)));

	release_stick();
	rig.step();
	CHECK(rig.controller->last_input.get_move() == Vector2());
}

static ScreenSampler *add_screen_sampler(Rig &p_rig) {
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	sampler->set_move_stick(EntityPath("../MoveStick"));
	p_rig.holder->add_child(sampler);
	return sampler;
}

TEST_CASE("[Stage][ScreenSampler] An idle pad after a keyboard sampler leaves its move alone") {
	Rig rig;
	DeviceActions actions;
	add_device_sampler(rig, actions);
	add_stick(rig, "MoveStick");
	add_screen_sampler(rig);
	rig.enter();

	Input::get_singleton()->action_press(actions.forward);
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(0, -1)));

	Input::get_singleton()->action_release(actions.forward);
	rig.step();
	CHECK(rig.controller->last_input.get_move() == Vector2());
}

TEST_CASE("[Stage][ScreenSampler] An idle keyboard sampler after a pad leaves its move alone") {
	Rig rig;
	DeviceActions actions;
	add_stick(rig, "MoveStick");
	add_screen_sampler(rig);
	add_device_sampler(rig, actions);
	rig.enter();

	push_stick(Vector2(25, 0));
	rig.step();
	CHECK(rig.controller->last_input.get_move().is_equal_approx(Vector2(0.5f, 0)));

	release_stick();
	rig.step();
	CHECK(rig.controller->last_input.get_move() == Vector2());
}

TEST_CASE("[Stage][ScreenSampler] A held button reads as held") {
	Rig rig;
	Button *jump = memnew(Button);
	jump->set_name("Jump");
	jump->set_toggle_mode(true);
	rig.holder->add_child(jump);
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	sampler->set_jump_button(EntityPath("../Jump"));
	rig.holder->add_child(sampler);
	rig.enter();

	jump->set_pressed(true);
	rig.step();
	CHECK(rig.controller->last_input.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));
}

TEST_CASE("[Stage][ScreenSampler] A held crouch button reads as a crouch and no other button") {
	Rig rig;
	Button *crouch = memnew(Button);
	crouch->set_name("Crouch");
	crouch->set_toggle_mode(true);
	rig.holder->add_child(crouch);
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	sampler->set_crouch_button(EntityPath("../Crouch"));
	rig.holder->add_child(sampler);
	rig.enter();

	crouch->set_pressed(true);
	rig.step();
	CHECK(rig.controller->last_input.is_held(ControlInput::BUTTON_CROUCH));
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_JUMP));

	crouch->set_pressed(false);
	rig.step();
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_CROUCH));
}

TEST_CASE("[Stage][ScreenSampler] A stick past its threshold sprints only when asked to") {
	Rig rig;
	add_stick(rig, "MoveStick");
	ScreenSampler *sampler = add_screen_sampler(rig);
	rig.enter();
	CHECK_FALSE(sampler->is_sprint_past_threshold());

	push_stick(Vector2(50, 0));
	rig.step();
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));

	sampler->set_sprint_past_threshold(true);
	rig.step();
	CHECK(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));

	push_stick(Vector2(25, 0));
	rig.step();
	CHECK_FALSE(rig.controller->last_input.is_held(ControlInput::BUTTON_SPRINT));
	release_stick();
}

TEST_CASE("[Stage][ScreenSampler] The look stick turns the view by the frame time") {
	Rig rig;
	add_stick(rig, "LookStick");
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_look_speed(2.0f);
	sampler->set_controller(EntityPath("../Body/Controller"));
	sampler->set_look_stick(EntityPath("../LookStick"));
	rig.holder->add_child(sampler);
	rig.enter();

	push_stick(Vector2(25, 0));
	rig.frame(0.5);
	CHECK(rig.controller->get_view().get_yaw() == doctest::Approx(-0.5f));
	release_stick();
}

TEST_CASE("[Stage][ScreenSampler] An unset path pushes a zero move and does not crash") {
	Rig rig;
	ScreenSampler *sampler = memnew(ScreenSampler);
	sampler->set_controller(EntityPath("../Body/Controller"));
	rig.holder->add_child(sampler);
	rig.enter();

	rig.step();
	rig.frame(0.1);
	CHECK(rig.controller->last_input.get_move() == Vector2());
	CHECK(sampler->get_configuration_warnings().is_empty());

	ScreenSampler *lonely = memnew(ScreenSampler);
	CHECK_FALSE(lonely->get_configuration_warnings().is_empty());
	memdelete(lonely);
}

} // namespace TestSamplers
