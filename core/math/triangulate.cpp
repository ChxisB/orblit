/**************************************************************************/
/*  triangulate.cpp                                                       */

#include "triangulate.h"

real_t Triangulate::get_area(const Vector<Vector2> &in_contour_arg) {
	int n = in_contour_arg.size();
	const Vector2 *c = &in_contour_arg[0];

	real_t A = 0.0;

	for (int p = n - 1, q = 0; q < n; p = q++) {
		A += c[p].cross(c[q]);
	}
	return A * 0.5f;
}

/* `is_inside_triangle` decides if a point P is inside the triangle
 * defined by A, B, C. */
bool Triangulate::is_inside_triangle(real_t in_ax, real_t in_ay, real_t in_bx, real_t in_by, real_t in_cx, real_t in_cy, real_t in_px, real_t in_py, bool in_include_edges) {
	real_t ax, ay, bx, by, cx, cy, apx, apy, bpx, bpy, cpx, cpy;
	real_t cCROSSap, bCROSScp, aCROSSbp;

	ax = in_cx - in_bx;
	ay = in_cy - in_by;
	bx = in_ax - in_cx;
	by = in_ay - in_cy;
	cx = in_bx - in_ax;
	cy = in_by - in_ay;
	apx = in_px - in_ax;
	apy = in_py - in_ay;
	bpx = in_px - in_bx;
	bpy = in_py - in_by;
	cpx = in_px - in_cx;
	cpy = in_py - in_cy;

	aCROSSbp = ax * bpy - ay * bpx;
	cCROSSap = cx * apy - cy * apx;
	bCROSScp = bx * cpy - by * cpx;

	if (in_include_edges) {
		return ((aCROSSbp > 0.0f) && (bCROSScp > 0.0f) && (cCROSSap > 0.0f));
	} else {
		return ((aCROSSbp >= 0.0f) && (bCROSScp >= 0.0f) && (cCROSSap >= 0.0f));
	}
}

bool Triangulate::snip(const Vector<Vector2> &in_contour_arg, int in_u_arg, int in_v_arg, int in_w, int in_n, const Vector<int> &in_values_arg, bool in_relaxed) {
	int p;
	real_t Ax, Ay, Bx, By, Cx, Cy, Px, Py;
	const Vector2 *contour = &in_contour_arg[0];

	Ax = contour[in_values_arg[in_u_arg]].x;
	Ay = contour[in_values_arg[in_u_arg]].y;

	Bx = contour[in_values_arg[in_v_arg]].x;
	By = contour[in_values_arg[in_v_arg]].y;

	Cx = contour[in_values_arg[in_w]].x;
	Cy = contour[in_values_arg[in_w]].y;

	// It can happen that the triangulation ends up with three aligned vertices to deal with.
	// In this scenario, making the check below strict may reject the possibility of
	// forming a last triangle with these aligned vertices, preventing the triangulation
	// from completing.
	// To avoid that we allow zero-area triangles if all else failed.
	float threshold = in_relaxed ? -CMP_EPSILON : CMP_EPSILON;

	if (threshold > (((Bx - Ax) * (Cy - Ay)) - ((By - Ay) * (Cx - Ax)))) {
		return false;
	}

	for (p = 0; p < in_n; p++) {
		if ((p == in_u_arg) || (p == in_v_arg) || (p == in_w)) {
			continue;
		}
		Px = contour[in_values_arg[p]].x;
		Py = contour[in_values_arg[p]].y;
		if (is_inside_triangle(Ax, Ay, Bx, By, Cx, Cy, Px, Py, in_relaxed)) {
			return false;
		}
	}

	return true;
}

bool Triangulate::triangulate(const Vector<Vector2> &in_contour_arg, Vector<int> &out_result) {
	/* allocate and initialize list of Vertices in polygon */

	int n = in_contour_arg.size();
	if (n < 3) {
		return false;
	}

	Vector<int> V;
	V.resize(n);

	/* we want a counter-clockwise polygon in V */

	if (0.0f < get_area(in_contour_arg)) {
		for (int v = 0; v < n; v++) {
			V.write[v] = v;
		}
	} else {
		for (int v = 0; v < n; v++) {
			V.write[v] = (n - 1) - v;
		}
	}

	bool relaxed = false;

	int nv = n;

	/*  remove nv-2 Vertices, creating 1 triangle every time */
	int count = 2 * nv; /* error detection */

	for (int v = nv - 1; nv > 2;) {
		/* if we loop, it is probably a non-simple polygon */
		if (0 >= (count--)) {
			if (relaxed) {
				//** Triangulate: ERROR - probable bad polygon!
				return false;
			} else {
				// There may be aligned vertices that the strict
				// checks prevent from triangulating. In this situation
				// we are better off adding flat triangles than
				// failing, so we relax the checks and try one last
				// round.
				// Only relaxing the constraints as a last resort avoids
				// degenerate triangles when they aren't necessary.
				count = 2 * nv;
				relaxed = true;
			}
		}

		/* three consecutive vertices in current polygon, <u,v,w> */
		int u = v;
		if (nv <= u) {
			u = 0; /* previous */
		}
		v = u + 1;
		if (nv <= v) {
			v = 0; /* new v    */
		}
		int w = v + 1;
		if (nv <= w) {
			w = 0; /* next     */
		}

		if (snip(in_contour_arg, u, v, w, nv, V, relaxed)) {
			int a, b, c, s, t;

			/* true names of the vertices */
			a = V[u];
			b = V[v];
			c = V[w];

			/* output Triangle */
			out_result.push_back(a);
			out_result.push_back(b);
			out_result.push_back(c);

			/* remove v from remaining polygon */
			for (s = v, t = v + 1; t < nv; s++, t++) {
				V.write[s] = V[t];
			}

			nv--;

			/* reset error detection counter */
			count = 2 * nv;
		}
	}

	return true;
}
