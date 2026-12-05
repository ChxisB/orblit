/**************************************************************************/
/*  movement_motor.h                                                      */

#pragma once

#include "control_input.h"

#include "core/math/vector3.h"

// Plain data so the node can bind each field. The node setters keep every field at zero or more.
struct MotorSettings {
	float walk_speed = 5.0f;
	float sprint_scale = 1.6f;
	// Share of the walk speed at full crouch. A crouched body cannot sprint.
	float crouch_scale = 0.5f;
	float ground_acceleration = 40.0f;
	float air_acceleration = 12.0f;
	float gravity = 20.0f;
	float jump_speed = 7.0f;
	float coyote_time = 0.12f;
	float jump_buffer_time = 0.12f;
};

struct MotorState {
	Vector3 velocity;
	float coyote_left = 0.0f;
	float buffer_left = 0.0f;
};

struct MotorFrame {
	ControlInput input;
	// On the floor plane, with a length of at most one.
	Vector3 wish_direction;
	bool on_floor = false;
	float step_time = 0.0f;
	// From zero (standing) to one (fully crouched), as the crouch state reports it.
	float crouch_amount = 0.0f;
};

// Pure, so a test runs it with no scene and a tick allocates nothing.
namespace MovementMotor {
[[nodiscard]] MotorState step(const MotorSettings &in_settings, const MotorState &in_state_arg, const MotorFrame &in_frame_arg);
} // namespace MovementMotor
