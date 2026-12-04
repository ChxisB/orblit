/**************************************************************************/
/*  geometry_planar.h                                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/math/delaunay_planar.h"
#include "core/math/math_funcs.h"
#include "core/math/triangulate.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"

class Geometry2D {
public:
	static real_t get_closest_points_between_segments(const Vector2 &in_p1, const Vector2 &in_q1, const Vector2 &in_p2, const Vector2 &in_q2, Vector2 &in_c1, Vector2 &in_c2) {
		Vector2 d1 = in_q1 - in_p1; // Direction vector of segment S1.
		Vector2 d2 = in_q2 - in_p2; // Direction vector of segment S2.
		Vector2 r = in_p1 - in_p2;
		real_t a = d1.dot(d1); // Squared length of segment S1, always nonnegative.
		real_t e = d2.dot(d2); // Squared length of segment S2, always nonnegative.
		real_t f = d2.dot(r);
		real_t s, t;
		// Check if either or both segments degenerate into points.
		if (a <= (real_t)CMP_EPSILON && e <= (real_t)CMP_EPSILON) {
			// Both segments degenerate into points.
			in_c1 = in_p1;
			in_c2 = in_p2;
			return Math::sqrt((in_c1 - in_c2).dot(in_c1 - in_c2));
		}
		if (a <= (real_t)CMP_EPSILON) {
			// First segment degenerates into a point.
			s = 0.0;
			t = f / e; // s = 0 => t = (b*s + f) / e = f / e
			t = CLAMP(t, 0.0f, 1.0f);
		} else {
			real_t c = d1.dot(r);
			if (e <= (real_t)CMP_EPSILON) {
				// Second segment degenerates into a point.
				t = 0.0;
				s = CLAMP(-c / a, 0.0f, 1.0f); // t = 0 => s = (b*t - c) / a = -c / a
			} else {
				// The general nondegenerate case starts here.
				real_t b = d1.dot(d2);
				real_t denom = a * e - b * b; // Always nonnegative.
				// If segments not parallel, compute closest point on L1 to L2 and
				// clamp to segment S1. Else pick arbitrary s (here 0).
				if (denom != 0.0f) {
					s = CLAMP((b * f - c * e) / denom, 0.0f, 1.0f);
				} else {
					s = 0.0;
				}
				// Compute point on L2 closest to S1(s) using
				// t = Dot((P1 + D1*s) - P2,D2) / Dot(D2,D2) = (b*s + f) / e
				t = (b * s + f) / e;

				//If t in [0,1] done. Else clamp t, recompute s for the new value
				// of t using s = Dot((P2 + D2*t) - P1,D1) / Dot(D1,D1)= (t*b - c) / a
				// and clamp s to [0, 1].
				if (t < 0.0f) {
					t = 0.0;
					s = CLAMP(-c / a, 0.0f, 1.0f);
				} else if (t > 1.0f) {
					t = 1.0;
					s = CLAMP((b - c) / a, 0.0f, 1.0f);
				}
			}
		}
		in_c1 = in_p1 + d1 * s;
		in_c2 = in_p2 + d2 * t;
		return Math::sqrt((in_c1 - in_c2).dot(in_c1 - in_c2));
	}

	static Vector2 get_closest_point_to_segment(const Vector2 &in_point, const Vector2 &in_segment_a, const Vector2 &in_segment_b) {
		Vector2 p = in_point - in_segment_a;
		Vector2 n = in_segment_b - in_segment_a;
		real_t l2 = n.length_squared();
		if (l2 < 1e-20f) {
			return in_segment_a; // Both points are the same, just give any.
		}

		real_t d = n.dot(p) / l2;

		if (d <= 0.0f) {
			return in_segment_a; // Before first point.
		} else if (d >= 1.0f) {
			return in_segment_b; // After first point.
		} else {
			return in_segment_a + n * d; // Inside.
		}
	}

	static real_t get_distance_to_segment(const Vector2 &in_point, const Vector2 &in_segment_a, const Vector2 &in_segment_b) {
		return in_point.distance_to(get_closest_point_to_segment(in_point, in_segment_a, in_segment_b));
	}

	static bool is_point_in_triangle(const Vector2 &in_point, const Vector2 &in_a_arg, const Vector2 &in_b_arg, const Vector2 &in_c) {
		Vector2 an = in_a_arg - in_point;
		Vector2 bn = in_b_arg - in_point;
		Vector2 cn = in_c - in_point;

		bool orientation = an.cross(bn) > 0;

		if ((bn.cross(cn) > 0) != orientation) {
			return false;
		}

		return (cn.cross(an) > 0) == orientation;
	}

	static Vector2 get_closest_point_to_segment_uncapped(const Vector2 &in_point, const Vector2 &in_segment_a, const Vector2 &in_segment_b) {
		Vector2 p = in_point - in_segment_a;
		Vector2 n = in_segment_b - in_segment_a;
		real_t l2 = n.length_squared();
		if (l2 < 1e-20f) {
			return in_segment_a; // Both points are the same, just give any.
		}

		real_t d = n.dot(p) / l2;

		return in_segment_a + n * d; // Inside.
	}

	ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723) // Potential divide by 0. False positive (see: GH-44274).

	static bool line_intersects_line(const Vector2 &in_from_a, const Vector2 &in_dir_a, const Vector2 &in_from_b, const Vector2 &in_dir_b, Vector2 &out_result) {
		// See http://paulbourke.net/geometry/pointlineplane/

		const real_t denom = in_dir_b.y * in_dir_a.x - in_dir_b.x * in_dir_a.y;
		if (Math::is_zero_approx(denom)) { // Parallel?
			return false;
		}

		const Vector2 v = in_from_a - in_from_b;
		const real_t t = (in_dir_b.x * v.y - in_dir_b.y * v.x) / denom;
		out_result = in_from_a + t * in_dir_a;
		return true;
	}

	ORBLIT_MSVC_WARNING_POP

	static bool segment_intersects_segment(const Vector2 &in_from_a, const Vector2 &in_to_a, const Vector2 &in_from_b, const Vector2 &in_to_b, Vector2 *out_result) {
		Vector2 B = in_to_a - in_from_a;
		Vector2 C = in_from_b - in_from_a;
		Vector2 D = in_to_b - in_from_a;

		real_t ABlen = B.dot(B);
		if (ABlen <= 0) {
			return false;
		}
		Vector2 Bn = B / ABlen;
		C = Vector2(C.x * Bn.x + C.y * Bn.y, C.y * Bn.x - C.x * Bn.y);
		D = Vector2(D.x * Bn.x + D.y * Bn.y, D.y * Bn.x - D.x * Bn.y);

		// Fail if C x B and D x B have the same sign (segments don't intersect).
		if ((C.y < (real_t)-CMP_EPSILON && D.y < (real_t)-CMP_EPSILON) || (C.y > (real_t)CMP_EPSILON && D.y > (real_t)CMP_EPSILON)) {
			return false;
		}

		// Fail if segments are parallel or colinear.
		// (when A x B == zero, i.e (C - D) x B == zero, i.e C x B == D x B)
		if (Math::is_equal_approx(C.y, D.y)) {
			return false;
		}

		real_t ABpos = D.x + (C.x - D.x) * D.y / (D.y - C.y);

		// Fail if segment C-D crosses line A-B outside of segment A-B.
		if ((ABpos < 0) || (ABpos > 1)) {
			return false;
		}

		// Apply the discovered position to line A-B in the original coordinate system.
		if (out_result) {
			*out_result = in_from_a + B * ABpos;
		}

		return true;
	}

	static inline bool is_point_in_circle(const Vector2 &in_point, const Vector2 &in_circle_pos, real_t in_circle_radius) {
		return in_point.distance_squared_to(in_circle_pos) <= in_circle_radius * in_circle_radius;
	}

	static real_t segment_intersects_circle(const Vector2 &in_from, const Vector2 &in_to, const Vector2 &in_circle_pos, real_t in_circle_radius) {
		Vector2 line_vec = in_to - in_from;
		Vector2 vec_to_line = in_from - in_circle_pos;

		// Create a quadratic formula of the form ax^2 + bx + c = 0
		real_t a, b, c;

		a = line_vec.dot(line_vec);
		b = 2 * vec_to_line.dot(line_vec);
		c = vec_to_line.dot(vec_to_line) - in_circle_radius * in_circle_radius;

		// Solve for t.
		real_t sqrtterm = b * b - 4 * a * c;

		// If the term we intend to square root is less than 0 then the answer won't be real,
		// so it definitely won't be t in the range 0 to 1.
		if (sqrtterm < 0) {
			return -1;
		}

		// If we can assume that the line segment starts outside the circle (e.g. for continuous time collision detection)
		// then the following can be skipped and we can just return the equivalent of res1.
		sqrtterm = Math::sqrt(sqrtterm);
		real_t res1 = (-b - sqrtterm) / (2 * a);
		real_t res2 = (-b + sqrtterm) / (2 * a);

		if (res1 >= 0 && res1 <= 1) {
			return res1;
		}
		if (res2 >= 0 && res2 <= 1) {
			return res2;
		}
		return -1;
	}

	static bool segment_intersects_rect(const Vector2 &in_from, const Vector2 &in_to, const Rect2 &in_rect_arg) {
		if (in_rect_arg.has_point(in_from) || in_rect_arg.has_point(in_to)) {
			return true;
		}

		const Vector2 rect_points[4] = {
			in_rect_arg.position,
			in_rect_arg.position + Vector2(in_rect_arg.size.x, 0),
			in_rect_arg.position + in_rect_arg.size,
			in_rect_arg.position + Vector2(0, in_rect_arg.size.y)
		};

		// Check if any of the rect's edges intersect the segment.
		for (int i = 0; i < 4; i++) {
			if (segment_intersects_segment(in_from, in_to, rect_points[i], rect_points[(i + 1) % 4], nullptr)) {
				return true;
			}
		}

		return false;
	}

	enum PolyBooleanOperation {
		OPERATION_UNION,
		OPERATION_DIFFERENCE,
		OPERATION_INTERSECTION,
		OPERATION_XOR
	};
	enum PolyJoinType {
		JOIN_SQUARE,
		JOIN_ROUND,
		JOIN_MITER
	};
	enum PolyEndType {
		END_POLYGON,
		END_JOINED,
		END_BUTT,
		END_SQUARE,
		END_ROUND
	};

	static Vector<Vector<Point2>> merge_polygons(const Vector<Point2> &in_polygon_a, const Vector<Point2> &in_polygon_b) {
		return _polypaths_do_operation(OPERATION_UNION, in_polygon_a, in_polygon_b);
	}

	static Vector<Vector<Point2>> clip_polygons(const Vector<Point2> &in_polygon_a, const Vector<Point2> &in_polygon_b) {
		return _polypaths_do_operation(OPERATION_DIFFERENCE, in_polygon_a, in_polygon_b);
	}

	static Vector<Vector<Point2>> intersect_polygons(const Vector<Point2> &in_polygon_a, const Vector<Point2> &in_polygon_b) {
		return _polypaths_do_operation(OPERATION_INTERSECTION, in_polygon_a, in_polygon_b);
	}

	static Vector<Vector<Point2>> exclude_polygons(const Vector<Point2> &in_polygon_a, const Vector<Point2> &in_polygon_b) {
		return _polypaths_do_operation(OPERATION_XOR, in_polygon_a, in_polygon_b);
	}

	static Vector<Vector<Point2>> clip_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon) {
		return _polypaths_do_operation(OPERATION_DIFFERENCE, in_polyline, in_polygon, true);
	}

	static Vector<Vector<Point2>> intersect_polyline_with_polygon(const Vector<Vector2> &in_polyline, const Vector<Vector2> &in_polygon) {
		return _polypaths_do_operation(OPERATION_INTERSECTION, in_polyline, in_polygon, true);
	}

	static Vector<Vector<Point2>> offset_polygon(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type) {
		return _polypath_offset(in_polygon, in_delta_arg, in_join_type, END_POLYGON);
	}

	static Vector<Vector<Point2>> offset_polyline(const Vector<Vector2> &in_polygon, real_t in_delta_arg, PolyJoinType in_join_type, PolyEndType in_end_type) {
		RETURN_VALUE_IF_MSG(in_end_type == END_POLYGON, Vector<Vector<Point2>>(), "Attempt to offset a polyline like a polygon (use offset_polygon instead).");

		return _polypath_offset(in_polygon, in_delta_arg, in_join_type, in_end_type);
	}

	static Vector<int> triangulate_delaunay(const Vector<Vector2> &in_points_arg) {
		Vector<Delaunay2D::Triangle> tr = Delaunay2D::triangulate(in_points_arg);
		Vector<int> triangles;

		triangles.resize(3 * tr.size());
		int *ptr = triangles.ptrw();
		for (int i = 0; i < tr.size(); i++) {
			*ptr++ = tr[i].points[0];
			*ptr++ = tr[i].points[1];
			*ptr++ = tr[i].points[2];
		}
		return triangles;
	}

	static Vector<int> triangulate_polygon(const Vector<Vector2> &in_polygon) {
		Vector<int> triangles;
		if (!Triangulate::triangulate(in_polygon, triangles)) {
			return Vector<int>(); //fail
		}
		return triangles;
	}

	// Assumes cartesian coordinate system with +x to the right, +y up.
	// If using screen coordinates (+x to the right, +y down) the result will need to be flipped.
	static bool is_polygon_clockwise(const Vector<Vector2> &in_polygon) {
		int c = in_polygon.size();
		if (c < 3) {
			return false;
		}
		const Vector2 *p = in_polygon.ptr();
		real_t sum = 0;
		for (int i = 0; i < c; i++) {
			const Vector2 &v1 = p[i];
			const Vector2 &v2 = p[(i + 1) % c];
			sum += (v2.x - v1.x) * (v2.y + v1.y);
		}

		return sum > 0.0f;
	}

	static bool is_point_in_segment_bounds(const Vector2 &in_point, const Vector2 &in_from, const Vector2 &in_to) {
		return in_point.x >= MIN(in_from.x, in_to.x) && in_point.x <= MAX(in_from.x, in_to.x) &&
				in_point.y >= MIN(in_from.y, in_to.y) && in_point.y <= MAX(in_from.y, in_to.y);
	}

	// Counts the polygon edges that cross a ray from the point towards +x.
	// A point exactly on an edge counts as inside. Slanted edges only match when the arithmetic is exact.
	static bool is_point_in_polygon(const Vector2 &in_point, const Vector<Vector2> &in_polygon) {
		const int c = in_polygon.size();
		if (c < 3) {
			return false;
		}
		const Vector2 *p = in_polygon.ptr();
		bool inside = false;
		for (int i = 0, j = c - 1; i < c; j = i++) {
			const Vector2 &from = p[j];
			const Vector2 &to = p[i];
			// Positive when the point is left of the edge, zero when it is on the edge's line.
			const real_t side = (to.x - from.x) * (in_point.y - from.y) - (to.y - from.y) * (in_point.x - from.x);
			if (side == 0 && is_point_in_segment_bounds(in_point, from, to)) {
				return true;
			}
			if ((from.y > in_point.y) != (to.y > in_point.y) && (side > 0) == (to.y > from.y)) {
				inside = !inside;
			}
		}
		return inside;
	}

	static bool is_segment_intersecting_polygon(const Vector2 &in_from, const Vector2 &in_to, const Vector<Vector2> &in_polygon) {
		int c = in_polygon.size();
		const Vector2 *p = in_polygon.ptr();
		for (int i = 0; i < c; i++) {
			const Vector2 &v1 = p[i];
			const Vector2 &v2 = p[(i + 1) % c];
			if (segment_intersects_segment(in_from, in_to, v1, v2, nullptr)) {
				return true;
			}
		}
		return false;
	}

	static real_t vec2_cross(const Point2 &in_o, const Point2 &in_a_arg, const Point2 &in_b_arg) {
		return (real_t)(in_a_arg.x - in_o.x) * (in_b_arg.y - in_o.y) - (real_t)(in_a_arg.y - in_o.y) * (in_b_arg.x - in_o.x);
	}

	// Returns a list of points on the convex hull in counter-clockwise order.
	// Note: the last point in the returned list is the same as the first one.
	static Vector<Point2> convex_hull(Vector<Point2> in_points_arg) {
		int n = in_points_arg.size(), k = 0;
		Vector<Point2> H;
		H.resize(2 * n);

		// Sort points lexicographically.
		in_points_arg.sort();

		// Build lower hull.
		for (int i = 0; i < n; ++i) {
			while (k >= 2 && vec2_cross(H[k - 2], H[k - 1], in_points_arg[i]) <= 0) {
				k--;
			}
			H.write[k++] = in_points_arg[i];
		}

		// Build upper hull.
		for (int i = n - 2, t = k + 1; i >= 0; i--) {
			while (k >= t && vec2_cross(H[k - 2], H[k - 1], in_points_arg[i]) <= 0) {
				k--;
			}
			H.write[k++] = in_points_arg[i];
		}

		H.resize(k);
		return H;
	}

	static Vector<Point2i> bresenham_line(const Point2i &in_from, const Point2i &in_to) {
		Vector<Point2i> points;

		Vector2i delta = (in_to - in_from).abs() * 2;
		Vector2i step = (in_to - in_from).sign();
		Vector2i current = in_from;

		if (delta.x > delta.y) {
			int err = delta.x / 2;

			for (; current.x != in_to.x; current.x += step.x) {
				points.push_back(current);

				err -= delta.y;
				if (err < 0) {
					current.y += step.y;
					err += delta.x;
				}
			}
		} else {
			int err = delta.y / 2;

			for (; current.y != in_to.y; current.y += step.y) {
				points.push_back(current);

				err -= delta.x;
				if (err < 0) {
					current.x += step.x;
					err += delta.y;
				}
			}
		}

		points.push_back(current);

		return points;
	}

	static void merge_many_polygons(const Vector<Vector<Point2>> &in_polygons, Vector<Vector<Vector2>> &out_out_polygons, Vector<Vector<Vector2>> &out_out_holes);
	static Vector<Vector<Vector2>> decompose_many_polygons_in_convex(const Vector<Vector<Point2>> &in_polygons, const Vector<Vector<Point2>> &in_holes);

	static Vector<Vector<Vector2>> decompose_polygon_in_convex(const Vector<Point2> &in_polygon);

	static void make_atlas(const Vector<Size2i> &in_rects, Vector<Point2i> &out_result, Size2i &out_size_arg);
	static Vector<Vector3i> partial_pack_rects(const Vector<Vector2i> &in_sizes, const Size2i &in_atlas_size);

private:
	static Vector<Vector<Point2>> _polypaths_do_operation(PolyBooleanOperation in_op, const Vector<Point2> &in_polypath_a, const Vector<Point2> &in_polypath_b, bool in_is_a_open = false);
	static Vector<Vector<Point2>> _polypath_offset(const Vector<Point2> &in_polypath, real_t in_delta_arg, PolyJoinType in_join_type, PolyEndType in_end_type);
};
