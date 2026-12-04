/**************************************************************************/
/*  editor_filename_rules.h                                               */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// Rules for the short names shown on scene tabs. Nothing here reads the editor.
namespace EditorFilenameRules {

// Gives files that share a name enough parent folders to tell them apart. `io_names` holds the plain file names
// on entry, in the same order as `in_paths`. A name stays as it is when its path has no parent left to add.
void disambiguate(const Vector<String> &in_paths, Vector<String> &io_names);

} //namespace EditorFilenameRules
