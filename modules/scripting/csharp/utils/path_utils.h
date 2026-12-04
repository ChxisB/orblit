/**************************************************************************/
/*  path_utils.h                                                          */

#pragma once

#include "core/string/ustring.h"

namespace Path {

String find_executable(const String &in_name_arg);

String join(const String &in_a_arg, const String &in_b_arg);
String join(const String &in_a_arg, const String &in_b_arg, const String &in_c);
String join(const String &in_a_arg, const String &in_b_arg, const String &in_c, const String &in_d);

/// Returns a normalized absolute path to the current working directory
String cwd();

/**
 * Obtains a normalized absolute path to in_path. Symbolic links are
 * not resolved. The path in_path might not exist in the file system.
 */
String abspath(const String &in_path);

/**
 * Obtains a normalized path to in_path with symbolic links resolved.
 * The resulting path might be either a relative or an absolute path.
 */
String realpath(const String &in_path);

String relative_to(const String &in_path, const String &in_relative_to);

String get_csharp_project_name();
} // namespace Path
