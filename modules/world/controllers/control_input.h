/**************************************************************************/
/*  control_input.h                                                       */

#pragma once

#include "core/math/vector2.h"

// A value, not an Object, so a tick builds one on the stack and allocates nothing.
class ControlInput final {
public:
	enum Button : uint8_t {
		BUTTON_JUMP = 1 << 0,
		BUTTON_SPRINT = 1 << 1,
		BUTTON_CROUCH = 1 << 2,
	};

private:
	Vector2 move;
	uint8_t held = 0;
	uint8_t pressed = 0;
	uint8_t released = 0;

public:
	ControlInput() = default;
	ControlInput(const Vector2 &in_move, uint8_t in_held, uint8_t in_previous_held) :
			move(in_move.limit_length(1.0f)),
			held(in_held),
			pressed(uint8_t(in_held & ~in_previous_held)),
			released(uint8_t(in_previous_held & ~in_held)) {}

	[[nodiscard]] Vector2 get_move() const { return move; }
	[[nodiscard]] bool is_held(Button in_button) const { return (held & in_button) != 0; }
	[[nodiscard]] bool was_pressed(Button in_button) const { return (pressed & in_button) != 0; }
	[[nodiscard]] bool was_released(Button in_button) const { return (released & in_button) != 0; }
};
