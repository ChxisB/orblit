/**************************************************************************/
/*  physics_setting_override.h                                            */

#pragma once

#include "core/config/project_settings.h"

// A space and a shape read their settings when they are made, so a test sets one before them and puts it back after.
struct PhysicsSettingOverride {
	String name;
	Variant original;

	PhysicsSettingOverride(const String &p_name, const Variant &p_value) :
			name(p_name), original(ProjectSettings::get_singleton()->get_setting(p_name)) {
		ProjectSettings::get_singleton()->set_setting(p_name, p_value);
	}

	~PhysicsSettingOverride() {
		ProjectSettings::get_singleton()->set_setting(name, original);
	}
};
