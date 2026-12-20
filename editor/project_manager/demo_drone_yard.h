/**************************************************************************/
/*  demo_drone_yard.h                                                     */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Drone yard templates: a shooting yard with first and third person views,
// for keys and mouse or for touch. The rules are a graph script.
class DemoDroneYard {
public:
	// The caller owns the returned tree.
	static Entity *build();
	static Entity *build_touch();
	static void add_settings(ProjectSettings::CustomMap &out_settings);
	static void add_touch_settings(ProjectSettings::CustomMap &out_settings);
	// Writes `yard.ograph` into the folder and puts it on the scene's Rules.
	static Error add_scripts(Entity *in_root, const String &in_dir_arg);
	static Error add_touch_scripts(Entity *in_root, const String &in_dir_arg);
};
