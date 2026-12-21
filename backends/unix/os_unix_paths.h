/**************************************************************************/
/*  os_unix_paths.h                                                       */

#pragma once

#ifdef UNIX_ENABLED

#include "core/os/os.h"

// Asks the system for the path of the running binary. Returns false after
// logging why when it cannot, and the caller falls back to argv[0].
[[nodiscard]] bool unix_read_executable_path(String &out_path);

// Replaces a leading "~" and every "$NAME" that names a set environment
// variable. Names that are not set stay as written.
String unix_expand_path(const OS &in_os, const String &in_path);

#endif // UNIX_ENABLED
