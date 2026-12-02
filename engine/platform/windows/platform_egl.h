/**************************************************************************/
/*  platform_egl.h                                                        */

#pragma once

#if defined(ANGLE_ENABLED) && defined(EGL_STATIC)
#define KHRONOS_STATIC 1
#undef KHRONOS_APICALL
#define KHRONOS_APICALL
// IWYU pragma: begin_exports.
#include <external_libs/angle/include/EGL/egl.h>
#include <external_libs/angle/include/EGL/eglext.h>
// IWYU pragma: end_exports.
#undef KHRONOS_STATIC
#endif
