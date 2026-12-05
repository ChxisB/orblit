/**************************************************************************/
/*  test_movement_motor.h                                                 */

#pragma once

#include "../movement_motor.h"

#include "core/os/memory.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestMovementMotor {

static constexpr float STEP = 1.0f / 60.0f;

static MotorFrame make_frame(const Vector3 &in_wish, bool in_on_floor, const ControlInput &in_input = ControlInput(), float in_crouch_amount = 0.0f) {
	return MotorFrame{ in_input, in_wish, in_on_floor, STEP, in_crouch_amount };
}

static MotorState run(const MotorSettings &in_settings, MotorState in_state_arg, const MotorFrame &in_frame_arg, int in_steps) {
	for (int i = 0; i < in_steps; i++) {
		in_state_arg = MovementMotor::step(in_settings, in_state_arg, in_frame_arg);
	}
	return in_state_arg;
}

TEST_CASE("[MovementMotor] Walking reaches the walk speed and never passes it") {
	const MotorSettings settings;
	MotorState state;
	const MotorFrame frame = make_frame(Vector3(0, 0, -1), true);
	for (int i = 0; i < 60; i++) {
		state = MovementMotor::step(settings, state, frame);
		CHECK(Vector2(state.velocity.x, state.velocity.z).length() <= settings.walk_speed + 0.0001f);
	}
	CHECK(state.velocity.z == doctest::Approx(-settings.walk_speed));
}

TEST_CASE("[MovementMotor] Sprint scales the target speed") {
	const MotorSettings settings;
	const ControlInput input(Vector2(0, -1), ControlInput::BUTTON_SPRINT, ControlInput::BUTTON_SPRINT);
	const MotorState state = run(settings, MotorState(), make_frame(Vector3(0, 0, -1), true, input), 60);
	CHECK(state.velocity.z == doctest::Approx(-settings.walk_speed * settings.sprint_scale));
}

TEST_CASE("[MovementMotor] A full crouch walks at the crouch share of the walk speed") {
	const MotorSettings settings;
	const MotorState state = run(settings, MotorState(), make_frame(Vector3(0, 0, -1), true, ControlInput(), 1.0f), 60);
	CHECK(state.velocity.z == doctest::Approx(-settings.walk_speed * settings.crouch_scale));
}

TEST_CASE("[MovementMotor] A full crouch cannot sprint") {
	const MotorSettings settings;
	const ControlInput input(Vector2(0, -1), ControlInput::BUTTON_SPRINT, ControlInput::BUTTON_SPRINT);
	const MotorState state = run(settings, MotorState(), make_frame(Vector3(0, 0, -1), true, input, 1.0f), 60);
	CHECK(state.velocity.z == doctest::Approx(-settings.walk_speed * settings.crouch_scale));
}

TEST_CASE("[MovementMotor] Half a crouch is half way between the walk and the crouch") {
	const MotorSettings settings;
	const MotorState state = run(settings, MotorState(), make_frame(Vector3(0, 0, -1), true, ControlInput(), 0.5f), 60);
	CHECK(state.velocity.z == doctest::Approx(-settings.walk_speed * (1.0f + settings.crouch_scale) * 0.5f));
}

TEST_CASE("[MovementMotor] The air accelerates more slowly than the ground") {
	const MotorSettings settings;
	const Vector3 wish(1, 0, 0);
	const MotorState on_ground = MovementMotor::step(settings, MotorState(), make_frame(wish, true));
	const MotorState in_air = MovementMotor::step(settings, MotorState(), make_frame(wish, false));
	CHECK(on_ground.velocity.x == doctest::Approx(settings.ground_acceleration * STEP));
	CHECK(in_air.velocity.x == doctest::Approx(settings.air_acceleration * STEP));
}

TEST_CASE("[MovementMotor] Without input the body falls by gravity and stops on the floor") {
	const MotorSettings settings;
	const MotorState falling = MovementMotor::step(settings, MotorState(), make_frame(Vector3(), false));
	CHECK(falling.velocity.y == doctest::Approx(-settings.gravity * STEP));

	const MotorState landed = MovementMotor::step(settings, falling, make_frame(Vector3(), true));
	CHECK(landed.velocity.y == 0.0f);
}

TEST_CASE("[MovementMotor] A jump on the floor sets the jump speed and closes both windows") {
	const MotorSettings settings;
	const ControlInput press(Vector2(), ControlInput::BUTTON_JUMP, 0);
	const MotorState state = MovementMotor::step(settings, MotorState(), make_frame(Vector3(), true, press));
	CHECK(state.velocity.y == doctest::Approx(settings.jump_speed));
	CHECK(state.coyote_left == 0.0f);
	CHECK(state.buffer_left == 0.0f);
}

TEST_CASE("[MovementMotor] A held jump button does not jump again") {
	const MotorSettings settings;
	const ControlInput held(Vector2(), ControlInput::BUTTON_JUMP, ControlInput::BUTTON_JUMP);
	const MotorState state = MovementMotor::step(settings, MotorState(), make_frame(Vector3(), true, held));
	CHECK(state.velocity.y == 0.0f);
}

TEST_CASE("[MovementMotor] Coyote time allows a jump just after leaving a ledge") {
	MotorSettings settings;
	settings.coyote_time = 0.1f;
	const ControlInput press(Vector2(), ControlInput::BUTTON_JUMP, 0);

	const MotorState on_ledge = MovementMotor::step(settings, MotorState(), make_frame(Vector3(), true));
	const MotorState soon = run(settings, on_ledge, make_frame(Vector3(), false), 3);
	CHECK(MovementMotor::step(settings, soon, make_frame(Vector3(), false, press)).velocity.y == doctest::Approx(settings.jump_speed));

	const MotorState late = run(settings, on_ledge, make_frame(Vector3(), false), 10);
	CHECK(MovementMotor::step(settings, late, make_frame(Vector3(), false, press)).velocity.y < 0.0f);
}

TEST_CASE("[MovementMotor] A buffered jump fires on landing") {
	MotorSettings settings;
	settings.jump_buffer_time = 0.1f;
	const ControlInput press(Vector2(), ControlInput::BUTTON_JUMP, 0);
	const MotorFrame in_air = make_frame(Vector3(), false);

	const MotorState early_press = MovementMotor::step(settings, MotorState(), make_frame(Vector3(), false, press));
	const MotorState recent = run(settings, early_press, in_air, 2);
	CHECK(MovementMotor::step(settings, recent, make_frame(Vector3(), true)).velocity.y == doctest::Approx(settings.jump_speed));

	const MotorState stale = run(settings, early_press, in_air, 7);
	CHECK(MovementMotor::step(settings, stale, make_frame(Vector3(), true)).velocity.y == 0.0f);
}

TEST_CASE("[MovementMotor] A step allocates nothing") {
	const MotorSettings settings;
	const MotorFrame frame = make_frame(Vector3(1, 0, 0), true);
	MotorState state;
	// A build without the memory counter reads zero both times and the check is vacuous.
	const uint64_t before = Memory::get_mem_usage();
	state = run(settings, state, frame, 10000);
	CHECK(Memory::get_mem_usage() == before);
}

TEST_CASE("[MovementMotor] Step cost is measured") {
	const MotorSettings settings;
	const MotorFrame frame = make_frame(Vector3(1, 0, 0), true);
	const int steps = 1000000;
	MotorState state;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	state = run(settings, state, frame, steps);
	const uint64_t elapsed = OS::get_singleton()->get_ticks_usec() - start;
	// The numbers go in the completion note. The check only keeps the loop from being removed.
	print_line(vformat("MovementMotor: %d steps in %d us, %f ns per step.", steps, int64_t(elapsed), double(elapsed) * 1000.0 / steps));
	CHECK(Math::is_finite(state.velocity.x));
}

} // namespace TestMovementMotor
