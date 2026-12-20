/**************************************************************************/
/*  demo_cellar.h                                                         */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Dark cellar template: a torch, three fuses to find and something that
// hears you. The rules are a graph script, so they can be read and changed.
namespace DemoCellar {

// The caller owns the returned tree.
Entity *build();
void add_settings(ProjectSettings::CustomMap &out_settings);
// Writes `cellar.ograph` into the folder and puts it on the scene's Rules.
Error add_scripts(Entity *in_root, const String &in_dir_arg);

} // namespace DemoCellar
