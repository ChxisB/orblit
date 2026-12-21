/**************************************************************************/
/*  main_settings.h                                                       */

#pragma once

// Project settings that start-up declares, so the editor can list them with their defaults.

// The rendering device and GL driver choices, per platform, and the GPUs that must use ANGLE.
void define_renderer_driver_settings();

// The display driver choice, per platform.
void define_display_driver_settings();

// The OpenXR and visionOS settings.
void define_xr_settings();

// Physics ticks, the step limit, jitter fix and the frame cap. A cap from the command line, when it is
// not negative, wins over the project setting.
void define_frame_settings(int in_max_fps_override);

// The low processor mode and how long it sleeps between frames.
void define_power_settings();

// How much the debugger may send to the editor.
void define_debugger_limit_settings();

// The iOS window behaviour.
void define_ios_window_settings();
