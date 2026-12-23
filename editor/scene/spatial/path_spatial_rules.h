/**************************************************************************/
/*  path_spatial_rules.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"

// The geometry behind drawing and editing a Path3D curve, apart from the
// editor itself.
namespace path_spatial_rules {

// The edge of a tessellated curve that a click landed on.
struct EdgeHit {
	// The curve segment the edge is part of, or -1 for a miss.
	int segment = -1;
	// The tessellated point the edge starts at.
	int edge = 0;
};

// The handle across the point from p_handle. It copies the length of p_handle,
// or keeps its own when lengths are not mirrored.
[[nodiscard]] Vector3 mirrored_handle(const Vector3 &p_handle, bool p_same_length, float p_own_length);

// True when the drag points more toward p_first than toward p_second.
[[nodiscard]] bool leans_toward(const Vector3 &p_drag, const Vector3 &p_first, const Vector3 &p_second);

// The edge nearest the mouse and closer than p_reach on screen. p_screen holds
// where each tessellated point sits on screen.
[[nodiscard]] EdgeHit nearest_edge(const Vector<Vector3> &p_tessellated, const Vector<Vector3> &p_points, const Vector<Vector2> &p_screen, const Vector2 &p_mouse, float p_reach);

// Arrow heads along the curve, one on every fourth frame, as pairs of ends.
[[nodiscard]] Vector<Vector3> direction_marks(const Vector<Transform3D> &p_frames);

// The closed outline of the disk that shows the tilt at a point.
[[nodiscard]] Vector<Vector3> tilt_disk(const Vector3 &p_center, const Basis &p_posture, float p_radius);

} // namespace path_spatial_rules
