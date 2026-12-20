/**************************************************************************/
/*  demo_projects.h                                                       */

#pragma once

#include "core/config/project_settings.h"
#include "core/error/error_list.h"
#include "core/string/ustring.h"

// The playable projects in `demos/`, packed into the editor at build time.
namespace DemoProjects {

// Writes the files of `demos/<id>` into the folder. Its project settings are
// added to the map, under the ones the map already holds.
[[nodiscard]] Error write(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings);

} // namespace DemoProjects
