/**************************************************************************/
/*  geometry_spatial.cpp                                                       */

#include "core/math/geometry_spatial.h"

// Turns a distance along a segment's direction into a fraction of its length,
// held inside the segment.
static real_t geometry_clamped_fraction(real_t in_along, real_t in_length_squared) {
	if (!(in_along > 0.0f)) {
		return 0;
	}
	return in_along >= in_length_squared ? real_t(1) : in_along / in_length_squared;
}

// Closest points of two segments, after David Eberly. The first pass treats the
// segment p as fixed at its best spot and solves for t. When t falls off the
// segment q, t is pinned to that end and s is solved again.
void Geometry3D::get_closest_points_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1, Vector3 &out_ps, Vector3 &out_qt) {
	const Vector3 p = in_p1 - in_p0;
	const Vector3 q = in_q1 - in_q0;
	const Vector3 r = in_p0 - in_q0;
	const real_t a = p.dot(p);
	const real_t b = p.dot(q);
	const real_t c = q.dot(q);
	const real_t d = p.dot(r);
	const real_t e = q.dot(r);

	// The defaults suit parallel segments, and lines that cross before p starts.
	real_t s_inside = 0;
	real_t t_top = e;
	real_t t_bottom = c;
	const real_t det = a * c - b * b;
	if (det > CMP_EPSILON) {
		// Each product is stored first, so the compiler cannot fuse the difference.
		const real_t bte = b * e;
		const real_t ctd = c * d;
		const real_t s_top = bte - ctd;
		if (s_top >= det) {
			s_inside = 1;
			t_top = b + e;
		} else if (s_top > 0) {
			const real_t ate = a * e;
			const real_t btd = b * d;
			s_inside = s_top / det;
			t_top = ate - btd;
			t_bottom = det;
		}
	}

	real_t s = s_inside;
	real_t t = 0;
	if (t_top <= 0.0f) {
		s = geometry_clamped_fraction(-d, a);
	} else if (t_top >= t_bottom) {
		s = geometry_clamped_fraction(b - d, a);
		t = 1;
	} else {
		t = t_top / t_bottom;
	}

	out_ps = (1 - s) * in_p0 + s * in_p1;
	out_qt = (1 - t) * in_q0 + t * in_q1;
}

real_t Geometry3D::get_closest_distance_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1) {
	Vector3 on_p;
	Vector3 on_q;
	get_closest_points_between_segments(in_p0, in_p1, in_q0, in_q1, on_p, on_q);
	return (on_q - on_p).length();
}
