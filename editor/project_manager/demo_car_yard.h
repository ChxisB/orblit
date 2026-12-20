/**************************************************************************/
/*  demo_car_yard.h                                                       */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Car yard template: a garage where cars are picked and turned about, and a
// test road to drive the picked one. The rules are a graph script.
namespace DemoCarYard {

// The caller owns the returned tree.
Entity *build();
void add_settings(ProjectSettings::CustomMap &out_settings);
// Writes `garage.ograph` into the folder and puts it on the scene's Rules.
Error add_scripts(Entity *in_root, const String &in_dir_arg);

} // namespace DemoCarYard
