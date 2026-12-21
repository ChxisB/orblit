/**************************************************************************/
/*  dir_access_unix_fstype.h                                              */

#pragma once

#ifdef UNIX_ENABLED

#include <cstdint>

// Names the file system that statfs reports with this magic number, in capitals
// such as "TMPFS". Returns an empty string for a number it does not know.
const char *unix_filesystem_name(uint32_t in_magic);

#endif // UNIX_ENABLED
