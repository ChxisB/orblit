/**************************************************************************/
/*  selection_geometry.h                                                  */

#pragma once

#ifdef DEBUG_ENABLED

#include "core/math/aabb.h"
#include "core/math/rect2.h"
#include "core/math/transform_planar.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"

// Where the marks around a selection in the running game go.
class SelectionGeometry {
public:
	struct Quad {
		Vector2 corners[4]; // Clockwise from the top left.

		[[nodiscard]] Quad transformed(const Transform2D &in_xform) const;
	};

	struct ResizeHandles {
		Rect2 rects[8]; // Each corner, then the edge after it.
	};

	[[nodiscard]] static Quad rect_quad(const Rect2 &in_rect);
	[[nodiscard]] static ResizeHandles resize_handles(const Quad &in_quad, const Size2 &in_size);
	// Negative sizes mirror the anchor texture towards its corner.
	[[nodiscard]] static Rect2 anchor_handle(const Point2 &in_anchor, int in_index, bool in_rtl, const Size2 &in_size);
	// The view offset that keeps the scene under `in_point` in place after a zoom.
	[[nodiscard]] static Vector2 offset_after_zoom(const Vector2 &in_offset, real_t in_prev_zoom, real_t in_zoom, const Vector2 &in_point);
	// Maps the unit cube onto `in_bounds`, grown by `in_padding`, in a node's space.
	[[nodiscard]] static Transform3D box_transform(const Transform3D &in_xform, const AABB &in_bounds, real_t in_padding);
};

#endif // DEBUG_ENABLED
