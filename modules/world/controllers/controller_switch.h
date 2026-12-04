/**************************************************************************/
/*  controller_switch.h                                                   */

#pragma once

#include "body_controller.h"

#include "core/containers/vector.h"
#include "scene/stage/entity.h"

class ControllerSwitch3D final : public Entity {
	ORBLIT_CLASS(ControllerSwitch3D, Entity);

	StringName default_controller;
	bool frozen = false;

	Vector<BodyController3D *> _get_controllers() const;
	BodyController3D *_find_controller(const StringName &in_name_arg) const;
	BodyController3D *_find_active() const;
	void _activate_only(BodyController3D *in_controller);
	void _pick_default();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Returns false and changes nothing when no child controller has the name.
	bool select(const StringName &in_name_arg);
	StringName get_active_name() const;

	void set_default_controller(const StringName &in_name_arg);
	StringName get_default_controller() const { return default_controller; }

	void set_frozen(bool in_frozen);
	bool is_frozen() const { return frozen; }

	PackedStringArray get_configuration_warnings() const override;
};
