/**************************************************************************/
/*  project_placeholder_art.h                                             */

#pragma once

#include <cstdint>

class Control;

// The picture of a project that has none: a few flat shapes picked by a seed.
namespace ProjectPlaceholderArt {

// Draws from the draw callback of the control, filling its whole rectangle.
void draw(Control *in_canvas, uint32_t in_seed);

} // namespace ProjectPlaceholderArt
