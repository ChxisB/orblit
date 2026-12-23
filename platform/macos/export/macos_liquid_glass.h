/**************************************************************************/
/*  macos_liquid_glass.h                                                  */

#pragma once

#include "editor/export/editor_export_platform.h"

// Compiles an Icon Composer icon into the bundle's asset catalog with actool.
// Anything but OK means the bundle has no icon catalog to name.
[[nodiscard]] Error macos_export_liquid_glass_icon(EditorExportPlatform &in_platform, const String &in_app_path, const String &in_icon_path);
