/**************************************************************************/
/*  os_macos_version.h                                                    */

#pragma once

#include "core/string/ustring.h"

// The marketing name of a macOS release, such as "Sonoma", or "Unknown".
String macos_release_name(int64_t in_major, int64_t in_minor);
