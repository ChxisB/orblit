/**************************************************************************/
/*  physics_setting_override.h                                            */

#pragma once

#include "core/config/project_settings.h"

// A space and a shape read their settings when they are made, so a test sets one before them and puts it back after.
struct PhysicsSettingOverride {
	String name;
	Variant original;

	PhysicsSettingOverride(const String &in_name_arg, const Variant &in_value) :
			name(in_name_arg), original(ProjectSettings::get_singleton()->get_setting(in_name_arg)) {
		ProjectSettings::get_singleton()->set_setting(in_name_arg, in_value);
	}

	~PhysicsSettingOverride() {
		ProjectSettings::get_singleton()->set_setting(name, original);
	}
};
