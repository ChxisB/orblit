/**************************************************************************/
/*  ai_path.h                                                             */

#pragma once

#include "core/string/ustring.h"

// A path an assistant names must stay inside the project.
namespace AiPath {

// An empty string for a path under res:// that cannot leave the project or reach a hidden file, else the words for why not.
String get_problem(const String &in_path);

} // namespace AiPath
