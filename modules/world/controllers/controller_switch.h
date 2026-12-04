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
	BodyController3D *_find_controller(const StringName &p_name) const;
	BodyController3D *_find_active() const;
	void _activate_only(BodyController3D *p_controller);
	void _pick_default();

protected:
	void _notification(int p_what);
	static void register_members();

public:
	// Returns false and changes nothing when no child controller has the name.
	bool select(const StringName &p_name);
	StringName get_active_name() const;

	void set_default_controller(const StringName &p_name);
	StringName get_default_controller() const { return default_controller; }

	void set_frozen(bool p_frozen);
	bool is_frozen() const { return frozen; }

	PackedStringArray get_configuration_warnings() const override;
};
