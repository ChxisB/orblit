/**************************************************************************/
/*  entity_spatial_overlay_math.h                                         */

#pragma once

#include "core/math/rect2.h"
#include "core/math/vector3.h"

// The numbers behind what the 3D viewport draws on top of the scene: the rotation arc, the speed and zoom bars
// and the frame of a previewed camera. Nothing here draws or reads the scene.
namespace EntityOverlayMath {

struct DisplayAngle {
	float angle = 0.0f;
	float abs_angle = 0.0f;
};

// A turn of more than one full circle is shown as the part beyond the last full circle, which never reads zero.
DisplayAngle get_display_angle(float in_rotation_angle);

// How many triangles fill the arc. A small angle still gets a few so the shape reads as an arc.
int get_fan_segment_count(float in_abs_angle);

// The two axes of the plane of the arc. Right follows the first click and forward is a quarter turn around the axis.
struct ArcFrame {
	Vector3 right;
	Vector3 forward;
};
ArcFrame get_arc_frame(const Vector3 &in_axis, const Vector3 &in_initial_click);

Vector3 get_ring_point(const Vector3 &in_center, real_t in_extent, const ArcFrame &in_frame, float in_angle);

// Where a value sits on a bar that spans a range in a logarithmic way. Zero is the top of the bar and one the bottom.
real_t get_log_bar_position(real_t in_value, real_t in_min, real_t in_range_length);

// The part of the viewport that a previewed camera shows, as a frame that keeps the aspect ratio of the project window.
Rect2 get_preview_frame(const Size2 &in_viewport_size, real_t in_aspect, bool in_keep_width);

} //namespace EntityOverlayMath
