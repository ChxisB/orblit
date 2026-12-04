/**************************************************************************/
/*  triangulate.h                                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2.h"

/*
https://www.flipcode.com/archives/Efficient_Polygon_Triangulation.shtml
*/

class Triangulate {
public:
	// triangulate a contour/polygon, places results in STL vector
	// as series of triangles.
	static bool triangulate(const Vector<Vector2> &in_contour_arg, Vector<int> &out_result);

	// compute area of a contour/polygon
	static real_t get_area(const Vector<Vector2> &in_contour_arg);

	// decide if point Px/Py is inside triangle defined by
	// (Ax,Ay) (Bx,By) (Cx,Cy)
	static bool is_inside_triangle(real_t in_ax, real_t in_ay, real_t in_bx, real_t in_by, real_t in_cx, real_t in_cy, real_t in_px, real_t in_py, bool in_include_edges);

private:
	static bool snip(const Vector<Vector2> &in_contour_arg, int in_u_arg, int in_v_arg, int in_w, int in_n, const Vector<int> &in_values_arg, bool in_relaxed);
};
