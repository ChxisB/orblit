/**************************************************************************/
/*  screen_sampler.h                                                      */

#pragma once

#include "body_controller.h"
#include "entity_ref.h"

#include "scene/ui/base_button.h"
#include "scene/ui/virtual_joystick.h"

class ScreenSampler final : public Entity {
	ORBLIT_CLASS(ScreenSampler, Entity);

	EntityPath controller_path;
	EntityPath move_stick_path;
	EntityPath look_stick_path;
	EntityPath jump_button_path;
	EntityPath sprint_button_path;
	EntityPath crouch_button_path;
	EntityRef<BodyController3D> controller;
	EntityRef<VirtualJoystick> move_stick;
	EntityRef<VirtualJoystick> look_stick;
	EntityRef<BaseButton> jump_button;
	EntityRef<BaseButton> sprint_button;
	EntityRef<BaseButton> crouch_button;
	float look_speed = 3.0f;
	bool sprint_past_threshold = false;
	bool was_driving = false;

	void _resolve();
	void _push_input();
	void _push_look();
	static bool _is_held(const EntityRef<BaseButton> &in_button);
	void _set_path(EntityPath &out_field, const EntityPath &in_path);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	ScreenSampler();

	void set_controller(const EntityPath &in_path) { _set_path(controller_path, in_path); }
	EntityPath get_controller() const { return controller_path; }
	void set_move_stick(const EntityPath &in_path) { _set_path(move_stick_path, in_path); }
	EntityPath get_move_stick() const { return move_stick_path; }
	void set_look_stick(const EntityPath &in_path) { _set_path(look_stick_path, in_path); }
	EntityPath get_look_stick() const { return look_stick_path; }
	void set_jump_button(const EntityPath &in_path) { _set_path(jump_button_path, in_path); }
	EntityPath get_jump_button() const { return jump_button_path; }
	void set_sprint_button(const EntityPath &in_path) { _set_path(sprint_button_path, in_path); }
	EntityPath get_sprint_button() const { return sprint_button_path; }
	void set_crouch_button(const EntityPath &in_path) { _set_path(crouch_button_path, in_path); }
	EntityPath get_crouch_button() const { return crouch_button_path; }

	void set_look_speed(float in_speed) { look_speed = MAX(in_speed, 0.0f); }
	float get_look_speed() const { return look_speed; }
	void set_sprint_past_threshold(bool in_sprint) { sprint_past_threshold = in_sprint; }
	bool is_sprint_past_threshold() const { return sprint_past_threshold; }

	PackedStringArray get_configuration_warnings() const override;
};
