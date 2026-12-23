/**************************************************************************/
/*  main_renderer.h                                                       */

#pragma once

#include "core/error/error_list.h"
#include "startup/main_cli.h"

// Settles the rendering method and driver from the command line, the build and the project settings.
// Declares the renderer project settings on the way. On a bad choice it prints why and returns an error.
// On success the choice is in io_options and the OS knows it.
[[nodiscard]] Error select_renderer(StartupOptions &io_options);
