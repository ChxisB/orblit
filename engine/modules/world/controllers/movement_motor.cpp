/**************************************************************************/
/*  movement_motor.cpp                                                    */

#include "movement_motor.h"

namespace MovementMotor {

// A window opens at its full length while the trigger holds, then runs down.
static float _window_left(bool p_open, float p_length, float p_left, float p_step_time) {
	return p_open ? p_length : MAX(p_left - p_step_time, 0.0f);
}

static float _target_speed(const MotorSettings &p_settings, const MotorFrame &p_frame) {
	const float upright = p_frame.input.is_held(ControlInput::BUTTON_SPRINT) ? p_settings.sprint_scale : 1.0f;
	return p_settings.walk_speed * Math::lerp(upright, p_settings.crouch_scale, p_frame.crouch_amount);
}

static float _fall(const MotorSettings &p_settings, float p_vertical, bool p_on_floor, float p_step_time) {
	if (p_on_floor && p_vertical <= 0.0f) {
		return 0.0f;
	}
	return p_vertical - p_settings.gravity * p_step_time;
}

MotorState step(const MotorSettings &p_settings, const MotorState &p_state, const MotorFrame &p_frame) {
	const bool pressed = p_frame.input.was_pressed(ControlInput::BUTTON_JUMP);
	MotorState next;
	next.coyote_left = _window_left(p_frame.on_floor, p_settings.coyote_time, p_state.coyote_left, p_frame.step_time);
	next.buffer_left = _window_left(pressed, p_settings.jump_buffer_time, p_state.buffer_left, p_frame.step_time);

	const Vector3 flat = Vector3(p_state.velocity.x, 0.0f, p_state.velocity.z);
	const Vector3 target = p_frame.wish_direction * _target_speed(p_settings, p_frame);
	const float rate = p_frame.on_floor ? p_settings.ground_acceleration : p_settings.air_acceleration;
	next.velocity = flat.move_toward(target, rate * p_frame.step_time);
	next.velocity.y = _fall(p_settings, p_state.velocity.y, p_frame.on_floor, p_frame.step_time);

	// A zero length window still allows a jump on the tick that asked for it.
	const bool wants_jump = pressed || next.buffer_left > 0.0f;
	const bool can_jump = p_frame.on_floor || next.coyote_left > 0.0f;
	if (wants_jump && can_jump) {
		next.velocity.y = p_settings.jump_speed;
		next.coyote_left = 0.0f;
		next.buffer_left = 0.0f;
	}
	return next;
}

} // namespace MovementMotor
