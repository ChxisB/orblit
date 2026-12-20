/**************************************************************************/
/*  demo_block_island.h                                                   */

#pragma once

#include "core/config/project_settings.h"
#include "core/string/ustring.h"

class Entity;

// The Block island template: a small island of blocks to walk, break and build
// on. The rules are a graph script, so they can be read and changed in the editor.
namespace DemoBlockIsland {

// The caller owns the returned tree.
Entity *build();
void add_settings(ProjectSettings::CustomMap &out_settings);
// Writes `builder.ograph` into the folder and puts it on the scene's Builder.
Error add_scripts(Entity *in_root, const String &in_dir_arg);

} // namespace DemoBlockIsland
