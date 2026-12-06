/**************************************************************************/
/*  movement_motor.cpp                                                    */

#include "movement_motor.h"

namespace MovementMotor {

// A window opens at its full length while the trigger holds, then runs down.
static float _window_left(bool in_open, float in_length_arg, float in_left_arg, float in_step_time) {
	return in_open ? in_length_arg : MAX(in_left_arg - in_step_time, 0.0f);
}

static float _target_speed(const MotorSettings &in_settings, const MotorFrame &in_frame_arg) {
	const float upright = in_frame_arg.input.is_held(ControlInput::BUTTON_SPRINT) ? in_settings.sprint_scale : 1.0f;
	return in_settings.walk_speed * Math::lerp(upright, in_settings.crouch_scale, in_frame_arg.crouch_amount);
}

static float _fall(const MotorSettings &in_settings, float in_vertical, bool in_on_floor, float in_step_time) {
	if (in_on_floor && in_vertical <= 0.0f) {
		return 0.0f;
	}
	return in_vertical - in_settings.gravity * in_step_time;
}

MotorState step(const MotorSettings &in_settings, const MotorState &in_state_arg, const MotorFrame &in_frame_arg) {
	const bool pressed = in_frame_arg.input.was_pressed(ControlInput::BUTTON_JUMP);
	MotorState next;
	next.coyote_left = _window_left(in_frame_arg.on_floor, in_settings.coyote_time, in_state_arg.coyote_left, in_frame_arg.step_time);
	next.buffer_left = _window_left(pressed, in_settings.jump_buffer_time, in_state_arg.buffer_left, in_frame_arg.step_time);

	const Vector3 flat = Vector3(in_state_arg.velocity.x, 0.0f, in_state_arg.velocity.z);
	const Vector3 target = in_frame_arg.wish_direction * _target_speed(in_settings, in_frame_arg);
	const float rate = in_frame_arg.on_floor ? in_settings.ground_acceleration : in_settings.air_acceleration;
	next.velocity = flat.move_toward(target, rate * in_frame_arg.step_time);
	next.velocity.y = _fall(in_settings, in_state_arg.velocity.y, in_frame_arg.on_floor, in_frame_arg.step_time);

	// A zero length window still allows a jump on the tick that asked for it.
	const bool wants_jump = pressed || next.buffer_left > 0.0f;
	const bool can_jump = in_frame_arg.on_floor || next.coyote_left > 0.0f;
	if (wants_jump && can_jump) {
		next.velocity.y = in_settings.jump_speed;
		next.coyote_left = 0.0f;
		next.buffer_left = 0.0f;
	}
	return next;
}

} // namespace MovementMotor
