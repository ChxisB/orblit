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
	// Reading a missing action prints an error on every tick, so a sampler with a gap reads nothing.
	bool actions_ready = false;
	bool was_driving = false;
	bool was_leaning = false;

	bool _has_all_actions() const;
	// True when the action exists and is held. A missing action reads as not held, without an error.
	static bool _is_optional_held(const StringName &p_action);
	void _push_input();
	void _push_lean();
	void _resolve();

protected:
	void _notification(int p_what);
	static void register_members();
	void input(const Ref<InputEvent> &p_event) override;

public:
	DeviceSampler();

	// Positive mouse x turns right and positive y looks down.
	void turn(const Vector2 &p_relative);
	[[nodiscard]] Vector2 get_stick_look(const Vector2 &p_stick, double p_delta) const;

	void set_controller(const EntityPath &p_path);
	EntityPath get_controller() const { return controller_path; }

	void set_action_left(const StringName &p_action) { action_left = p_action; }
	StringName get_action_left() const { return action_left; }
	void set_action_right(const StringName &p_action) { action_right = p_action; }
	StringName get_action_right() const { return action_right; }
	void set_action_forward(const StringName &p_action) { action_forward = p_action; }
	StringName get_action_forward() const { return action_forward; }
	void set_action_back(const StringName &p_action) { action_back = p_action; }
	StringName get_action_back() const { return action_back; }
	void set_action_jump(const StringName &p_action) { action_jump = p_action; }
	StringName get_action_jump() const { return action_jump; }
	void set_action_sprint(const StringName &p_action) { action_sprint = p_action; }
	StringName get_action_sprint() const { return action_sprint; }
	void set_action_crouch(const StringName &p_action) { action_crouch = p_action; }
	StringName get_action_crouch() const { return action_crouch; }
	void set_action_lean_left(const StringName &p_action) { action_lean_left = p_action; }
	StringName get_action_lean_left() const { return action_lean_left; }
	void set_action_lean_right(const StringName &p_action) { action_lean_right = p_action; }
	StringName get_action_lean_right() const { return action_lean_right; }

	void set_sensitivity(float p_sensitivity) { sensitivity = MAX(p_sensitivity, 0.0f); }
	float get_sensitivity() const { return sensitivity; }
	void set_stick_look_speed(float p_speed) { stick_look_speed = MAX(p_speed, 0.0f); }
	float get_stick_look_speed() const { return stick_look_speed; }

	PackedStringArray get_configuration_warnings() const override;
};
