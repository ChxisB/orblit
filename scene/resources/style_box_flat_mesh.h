/**************************************************************************/
/*  style_box_flat_mesh.h                                                 */

#pragma once

#include "core/containers/rid.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/rect2.h"

// The triangles of a flat style box: rounded rings and filled rounded rects.
class StyleBoxFlatMesh final {
	// The rect the corner radii belong to. Skew pivots on its center.
	Rect2 frame;
	real_t radius[4];
	Vector2 skew;
	int detail = 1;

	Vector<Vector2> points;
	Vector<Color> colors;
	Vector<int> indices;

public:
	StyleBoxFlatMesh(const real_t *in_radius, int in_corner_detail, const Vector2 &in_skew);

	void set_frame(const Rect2 &in_frame) { frame = in_frame; }
	void add_ring(const Rect2 &in_outer, const Rect2 &in_inner, const Color &in_inner_color, const Color &in_outer_color);
	void add_fill(const Rect2 &in_rect, const Color &in_color);
	// Texture coordinates run from 0 to 1 across the given rect.
	void draw(RID in_canvas_item, const Rect2 &in_uv_rect) const;
};
