/**************************************************************************/
/*  device_sampler.h                                                      */

#pragma once

#include "body_controller.h"
#include "entity_ref.h"

class DeviceSampler final : public Entity {
	ORBLIT_CLASS(DeviceSampler, Entity);

	EntityPath controller_path;
	EntityRef<BodyController3D> controller;
	StringName action_left = "move_left";
	StringName action_right = "move_right";
	StringName action_forward = "move_forward";
	StringName action_back = "move_back";
	StringName action_jump = "jump";
	StringName action_sprint = "sprint";
	// Optional, so a project made before the crouch keeps working without the action.
	StringName action_crouch = "crouch";
	// Optional like the crouch. Only a first person controller leans.
	StringName action_lean_left = "lean_left";
	StringName action_lean_right = "lean_right";
	float sensitivity = 0.003f;
	float stick_look_speed = 3.0f;
	bool capture_mouse = false;
	// Reading a missing action prints an error on every tick, so a sampler with a gap reads nothing.
	bool actions_ready = false;
	bool was_driving = false;
	bool was_leaning = false;

	bool _has_all_actions() const;
	// True when the action exists and is held. A missing action reads as not held, without an error.
	static bool _is_optional_held(const StringName &in_action_arg);
	void _push_input();
	void _push_lean();
	void _resolve();
	void _follow_capture(const Ref<InputEvent> &in_event);

protected:
	void _notification(int in_what);
	static void register_members();
	void input(const Ref<InputEvent> &in_event) override;

public:
	DeviceSampler();

	// Positive mouse x turns right and positive y looks down.
	void turn(const Vector2 &in_relative);
	[[nodiscard]] Vector2 get_stick_look(const Vector2 &in_stick, double in_delta_arg) const;

	void set_controller(const EntityPath &in_path);
	EntityPath get_controller() const { return controller_path; }

	void set_action_left(const StringName &in_action_arg) { action_left = in_action_arg; }
	StringName get_action_left() const { return action_left; }
	void set_action_right(const StringName &in_action_arg) { action_right = in_action_arg; }
	StringName get_action_right() const { return action_right; }
	void set_action_forward(const StringName &in_action_arg) { action_forward = in_action_arg; }
	StringName get_action_forward() const { return action_forward; }
	void set_action_back(const StringName &in_action_arg) { action_back = in_action_arg; }
	StringName get_action_back() const { return action_back; }
	void set_action_jump(const StringName &in_action_arg) { action_jump = in_action_arg; }
	StringName get_action_jump() const { return action_jump; }
	void set_action_sprint(const StringName &in_action_arg) { action_sprint = in_action_arg; }
	StringName get_action_sprint() const { return action_sprint; }
	void set_action_crouch(const StringName &in_action_arg) { action_crouch = in_action_arg; }
	StringName get_action_crouch() const { return action_crouch; }
	void set_action_lean_left(const StringName &in_action_arg) { action_lean_left = in_action_arg; }
	StringName get_action_lean_left() const { return action_lean_left; }
	void set_action_lean_right(const StringName &in_action_arg) { action_lean_right = in_action_arg; }
	StringName get_action_lean_right() const { return action_lean_right; }

	void set_sensitivity(float in_sensitivity) { sensitivity = MAX(in_sensitivity, 0.0f); }
	float get_sensitivity() const { return sensitivity; }
	void set_stick_look_speed(float in_speed) { stick_look_speed = MAX(in_speed, 0.0f); }
	float get_stick_look_speed() const { return stick_look_speed; }
	void set_capture_mouse(bool in_capture) { capture_mouse = in_capture; }
	bool is_capturing_mouse() const { return capture_mouse; }

	PackedStringArray get_configuration_warnings() const override;
};
