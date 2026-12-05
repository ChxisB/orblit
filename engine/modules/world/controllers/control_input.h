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
	ControlInput(const Vector2 &p_move, uint8_t p_held, uint8_t p_previous_held) :
			move(p_move.limit_length(1.0f)),
			held(p_held),
			pressed(uint8_t(p_held & ~p_previous_held)),
			released(uint8_t(p_previous_held & ~p_held)) {}

	[[nodiscard]] Vector2 get_move() const { return move; }
	[[nodiscard]] bool is_held(Button p_button) const { return (held & p_button) != 0; }
	[[nodiscard]] bool was_pressed(Button p_button) const { return (pressed & p_button) != 0; }
	[[nodiscard]] bool was_released(Button p_button) const { return (released & p_button) != 0; }
};
