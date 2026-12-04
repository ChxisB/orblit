/**************************************************************************/
/*  os_unix_text.h                                                        */

#pragma once

#ifdef UNIX_ENABLED

#include "core/string/ustring.h"

// Text from the C library has no declared encoding. Valid UTF-8 is decoded as
// UTF-8. Anything else is read as Latin-1, which keeps every byte.
String unix_text_from_bytes(const char *in_bytes);

// Reads the working directory. Returns false when the system cannot tell.
[[nodiscard]] bool unix_read_working_directory(String &out_path);

#endif // UNIX_ENABLED
