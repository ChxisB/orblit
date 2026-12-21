/**************************************************************************/
/*  os_unix_stdio.h                                                       */

#pragma once

#ifdef UNIX_ENABLED

#include "core/os/os.h"

#include <cstdio>

// Tells what a C stream is attached to: a terminal, a pipe or a file.
OS::StdHandleType unix_std_handle_type(FILE *in_stream);

#endif // UNIX_ENABLED
