/**************************************************************************/
/*  demo_drone_yard.h                                                     */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Drone yard templates: a shooting yard with first and third person views,
// for keys and mouse or for touch. The rules are a graph script.
namespace DemoDroneYard {

// The caller owns the returned tree.
Entity *build();
Entity *build_touch();
void add_settings(ProjectSettings::CustomMap &out_settings);
void add_touch_settings(ProjectSettings::CustomMap &out_settings);
// Writes `yard.ograph` into the folder and puts it on the scene's Rules.
Error add_scripts(Entity *in_root, const String &in_dir_arg);
Error add_touch_scripts(Entity *in_root, const String &in_dir_arg);

} // namespace DemoDroneYard
