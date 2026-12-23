/**************************************************************************/
/*  path_planar_rules.h                                                   */

#pragma once

#include "scene/resources/curve.h"

// The geometry behind editing a Path2D curve, apart from the editor itself.
namespace path_planar_rules {

// The handle across the point from p_handle. It copies the length of p_handle,
// or keeps its own when lengths are not mirrored.
[[nodiscard]] Vector2 mirrored_handle(const Vector2 &p_handle, bool p_same_length, float p_own_length);

// The segment spanning p_offset along the curve. Later segments win, and the
// last one stands in when none spans it.
[[nodiscard]] int segment_at_offset(const Ref<Curve2D> &p_curve, float p_offset);

// True when p_screen is within p_radius of a point or one of its handles.
[[nodiscard]] bool is_near_handle(const Ref<Curve2D> &p_curve, const Transform2D &p_to_screen, const Vector2 &p_screen, real_t p_radius);

// True when the drag points more toward p_first than toward p_second.
[[nodiscard]] bool leans_toward(const Vector2 &p_drag, const Vector2 &p_first, const Vector2 &p_second);

} // namespace path_planar_rules
