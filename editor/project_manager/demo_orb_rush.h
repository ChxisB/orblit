/**************************************************************************/
/*  demo_orb_rush.h                                                       */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Orb rush template: up to four players host or join a match and race for
// orbs. The host keeps the score. The rules are a graph script.
namespace DemoOrbRush {

// The caller owns the returned tree.
Entity *build();
void add_settings(ProjectSettings::CustomMap &out_settings);
// Writes `orbs.ograph` into the folder and puts it on the scene's Rules.
Error add_scripts(Entity *in_root, const String &in_dir_arg);

} // namespace DemoOrbRush
