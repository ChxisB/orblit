/**************************************************************************/
/*  contour_mesh.h                                                        */

#pragma once

#include "contour_points.h"
#include "contour_style.h"

// Turns an outline into textured surfaces. It fills the inside of a closed
// outline, finds the runs of edge, draws a strip along each, a cap where a
// run ends in the open and a bridge where two runs meet at a corner. Every
// piece ends on a cross-section that its neighbor starts on, so pieces do not
// overlap and leave no gap.
//
// The result has one surface for each texture and draw order, sorted by draw
// order. A texture must repeat across u for a strip that is longer than one
// tile, and across the fill.
class ContourMesh {
public:
	struct Surface {
		Ref<Texture2D> texture;
		float z_offset = 0.0f;
		PackedVector2Array vertices;
		PackedVector2Array uvs;
		PackedInt32Array indices;
	};

	// The attribute arrays have one value for each vertex, as the vertices do.
	// A closed outline ends on its first vertex.
	struct Outline {
		PackedVector2Array vertices;
		PackedFloat32Array widths;
		PackedInt32Array texture_indices;
		PackedByteArray flips;
		bool closed = false;
	};

	// The curve through the points, cut into straight pieces. A piece takes
	// the texture index and flip of the point its segment starts at, and a
	// width blended between the two points by distance. The vertices are those
	// of ContourPoints::get_outline.
	static Outline make_outline(const ContourPoints &in_points_arg, int in_max_stages = 5, float in_tolerance = 4.0f);

	// Surfaces sorted by draw order. The fill is first, so it lies under a
	// strip of the same depth. A style that draws nothing, or arrays of the
	// wrong size, give an empty result.
	static Vector<Surface> build(const Outline &in_outline, const ContourStyle &in_style);
};
