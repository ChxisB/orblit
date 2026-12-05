/**************************************************************************/
/*  test_control_input.h                                                  */

#pragma once

#include "../control_input.h"

#include "tests/test_macros.h"

namespace TestControlInput {

TEST_CASE("[ControlInput] A diagonal move is clamped to length one") {
	const ControlInput input(Vector2(1, 1), 0, 0);
	CHECK(input.get_move().length() == doctest::Approx(1.0));
	CHECK(input.get_move().x == doctest::Approx(input.get_move().y));
}

TEST_CASE("[ControlInput] A move shorter than one is kept") {
	const ControlInput input(Vector2(0.25, -0.5), 0, 0);
	CHECK(input.get_move().is_equal_approx(Vector2(0.25, -0.5)));
}

TEST_CASE("[ControlInput] A button held on two ticks is pressed once") {
	const ControlInput first(Vector2(), ControlInput::BUTTON_JUMP, 0);
	CHECK(first.is_held(ControlInput::BUTTON_JUMP));
	CHECK(first.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK_FALSE(first.was_released(ControlInput::BUTTON_JUMP));

	const ControlInput second(Vector2(), ControlInput::BUTTON_JUMP, ControlInput::BUTTON_JUMP);
	CHECK(second.is_held(ControlInput::BUTTON_JUMP));
	CHECK_FALSE(second.was_pressed(ControlInput::BUTTON_JUMP));
	CHECK_FALSE(second.was_released(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[ControlInput] A dropped button is released once") {
	const ControlInput dropped(Vector2(), 0, ControlInput::BUTTON_JUMP);
	CHECK_FALSE(dropped.is_held(ControlInput::BUTTON_JUMP));
	CHECK(dropped.was_released(ControlInput::BUTTON_JUMP));

	const ControlInput after(Vector2(), 0, 0);
	CHECK_FALSE(after.was_released(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[ControlInput] Each button has its own bit") {
	const ControlInput input(Vector2(), ControlInput::BUTTON_SPRINT, 0);
	CHECK(input.is_held(ControlInput::BUTTON_SPRINT));
	CHECK_FALSE(input.is_held(ControlInput::BUTTON_JUMP));
	CHECK_FALSE(input.is_held(ControlInput::BUTTON_CROUCH));
	CHECK_FALSE(input.was_pressed(ControlInput::BUTTON_JUMP));
}

TEST_CASE("[ControlInput] A default input holds and presses nothing") {
	const ControlInput input{};
	CHECK(input.get_move() == Vector2());
	for (const ControlInput::Button button : { ControlInput::BUTTON_JUMP, ControlInput::BUTTON_SPRINT, ControlInput::BUTTON_CROUCH }) {
		CHECK_FALSE(input.is_held(button));
		CHECK_FALSE(input.was_pressed(button));
		CHECK_FALSE(input.was_released(button));
	}
}

} // namespace TestControlInput
