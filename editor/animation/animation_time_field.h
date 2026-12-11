/**************************************************************************/
/*  animation_time_field.h                                                */

#pragma once

#include "core/math/math_defs.h"

class EditorSpinSlider;

// The "Time" field that the inspector shows for a key or a marker. It counts seconds, or frames in FPS mode.
namespace AnimationTimeField {

// Frames per second for an animation step. A step of zero or less has no frame rate and is returned as is.
real_t get_frame_scale(real_t in_step);

// The time in seconds for a value typed into the field.
real_t get_seconds(real_t in_field, bool in_use_fps, real_t in_step);

// Fills the field for a time in seconds. The field can reach from zero to the animation length, and beyond.
void configure_spinner(EditorSpinSlider &in_spinner, real_t in_seconds, double in_length, real_t in_step, bool in_use_fps);

} //namespace AnimationTimeField
