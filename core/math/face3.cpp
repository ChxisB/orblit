/**************************************************************************/
/*  face3.cpp                                                             */

#include "face3.h"

#include "core/math/geometry_spatial.h"

int Face3::split_by_plane(const Plane &in_plane, Face3 in_res[3], bool in_is_point_over[3]) const {
	RETURN_VALUE_IF(is_degenerate(), 0);

	Vector3 above[4];
	int above_count = 0;

	Vector3 below[4];
	int below_count = 0;

	for (int i = 0; i < 3; i++) {
		if (in_plane.has_point(vertex[i], (real_t)CMP_EPSILON)) { // point is in plane

			RETURN_VALUE_IF(above_count >= 4, 0);
			above[above_count++] = vertex[i];
			RETURN_VALUE_IF(below_count >= 4, 0);
			below[below_count++] = vertex[i];

		} else {
			if (in_plane.is_point_over(vertex[i])) {
				//Point is over
				RETURN_VALUE_IF(above_count >= 4, 0);
				above[above_count++] = vertex[i];

			} else {
				//Point is under
				RETURN_VALUE_IF(below_count >= 4, 0);
				below[below_count++] = vertex[i];
			}

			/* Check for Intersection between this and the next vertex*/

			Vector3 inters;
			if (!in_plane.intersects_segment(vertex[i], vertex[(i + 1) % 3], &inters)) {
				continue;
			}

			/* Intersection goes to both */
			RETURN_VALUE_IF(above_count >= 4, 0);
			above[above_count++] = inters;
			RETURN_VALUE_IF(below_count >= 4, 0);
			below[below_count++] = inters;
		}
	}

	int polygons_created = 0;

	RETURN_VALUE_IF(above_count >= 4 && below_count >= 4, 0); //bug in the algo

	if (above_count >= 3) {
		in_res[polygons_created] = Face3(above[0], above[1], above[2]);
		in_is_point_over[polygons_created] = true;
		polygons_created++;

		if (above_count == 4) {
			in_res[polygons_created] = Face3(above[2], above[3], above[0]);
			in_is_point_over[polygons_created] = true;
			polygons_created++;
		}
	}

	if (below_count >= 3) {
		in_res[polygons_created] = Face3(below[0], below[1], below[2]);
		in_is_point_over[polygons_created] = false;
		polygons_created++;

		if (below_count == 4) {
			in_res[polygons_created] = Face3(below[2], below[3], below[0]);
			in_is_point_over[polygons_created] = false;
			polygons_created++;
		}
	}

	return polygons_created;
}

bool Face3::intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, Vector3 *in_intersection) const {
	return Geometry3D::ray_intersects_triangle(in_from, in_dir_arg, vertex[0], vertex[1], vertex[2], in_intersection);
}

bool Face3::intersects_segment(const Vector3 &in_from, const Vector3 &in_dir_arg, Vector3 *in_intersection) const {
	return Geometry3D::segment_intersects_triangle(in_from, in_dir_arg, vertex[0], vertex[1], vertex[2], in_intersection);
}

bool Face3::is_degenerate() const {
	Vector3 normal = vec3_cross(vertex[0] - vertex[1], vertex[0] - vertex[2]);
	return (normal.length_squared() < (real_t)CMP_EPSILON2);
}

Vector3 Face3::get_random_point_inside() const {
	real_t a = Math::random(0.0, 1.0);
	real_t b = Math::random(0.0, 1.0);
	if (a > b) {
		SWAP(a, b);
	}

	return vertex[0] * a + vertex[1] * (b - a) + vertex[2] * (1.0f - b);
}

Plane Face3::get_plane(ClockDirection in_dir_arg) const {
	return Plane(vertex[0], vertex[1], vertex[2], in_dir_arg);
}

real_t Face3::get_area() const {
	return vec3_cross(vertex[0] - vertex[1], vertex[0] - vertex[2]).length() * 0.5f;
}

bool Face3::intersects_aabb(const AABB &in_aabb_arg) const {
	/** TEST PLANE **/
	if (!in_aabb_arg.intersects_plane(get_plane())) {
		return false;
	}

#define TEST_AXIS(m_ax) \
	/** TEST FACE AXIS */ \
	{ \
		real_t aabb_min = in_aabb_arg.position.m_ax; \
		real_t aabb_max = in_aabb_arg.position.m_ax + in_aabb_arg.size.m_ax; \
		real_t tri_min = vertex[0].m_ax; \
		real_t tri_max = vertex[0].m_ax; \
		for (int i = 1; i < 3; i++) { \
			if (vertex[i].m_ax > tri_max) \
				tri_max = vertex[i].m_ax; \
			if (vertex[i].m_ax < tri_min) \
				tri_min = vertex[i].m_ax; \
		} \
\
		if (tri_max < aabb_min || aabb_max < tri_min) \
			return false; \
	}

	TEST_AXIS(x);
	TEST_AXIS(y);
	TEST_AXIS(z);

	/** TEST ALL EDGES **/

	const Vector3 edge_norms[3] = {
		vertex[0] - vertex[1],
		vertex[1] - vertex[2],
		vertex[2] - vertex[0],
	};

	for (int i = 0; i < 12; i++) {
		Vector3 from, to;
		in_aabb_arg.get_edge(i, from, to);
		Vector3 e1 = from - to;
		for (int j = 0; j < 3; j++) {
			Vector3 e2 = edge_norms[j];

			Vector3 axis = vec3_cross(e1, e2);

			if (axis.length_squared() < 0.0001f) {
				continue; // coplanar
			}
			axis.normalize();

			real_t minA, maxA, minB, maxB;
			in_aabb_arg.project_range_in_plane(Plane(axis), minA, maxA);
			project_range(axis, Transform3D(), minB, maxB);

			if (maxA < minB || maxB < minA) {
				return false;
			}
		}
	}
	return true;
}

Face3::operator String() const {
	return String() + String(vertex[0]) + ", " + String(vertex[1]) + ", " + String(vertex[2]);
}

void Face3::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	for (int i = 0; i < 3; i++) {
		Vector3 v = in_transform.xform(vertex[i]);
		real_t d = in_normal.dot(v);

		if (i == 0 || d > out_max_arg) {
			out_max_arg = d;
		}

		if (i == 0 || d < out_min) {
			out_min = d;
		}
	}
}

void Face3::get_support(const Vector3 &in_normal, const Transform3D &in_transform, Vector3 *in_vertices, int *in_count, int in_max) const {
	constexpr double face_support_threshold = 0.98;
	constexpr double edge_support_threshold = 0.05;

	if (in_max <= 0) {
		return;
	}

	Vector3 n = in_transform.basis.xform_inv(in_normal);

	/** TEST FACE AS SUPPORT **/
	if (get_plane().normal.dot(n) > face_support_threshold) {
		*in_count = MIN(3, in_max);

		for (int i = 0; i < *in_count; i++) {
			in_vertices[i] = in_transform.xform(vertex[i]);
		}

		return;
	}

	/** FIND SUPPORT VERTEX **/

	int vert_support_idx = -1;
	real_t support_max = 0;

	for (int i = 0; i < 3; i++) {
		real_t d = n.dot(vertex[i]);

		if (i == 0 || d > support_max) {
			support_max = d;
			vert_support_idx = i;
		}
	}

	/** TEST EDGES AS SUPPORT **/

	for (int i = 0; i < 3; i++) {
		if (i != vert_support_idx && i + 1 != vert_support_idx) {
			continue;
		}

		// check if edge is valid as a support
		real_t dot = (vertex[i] - vertex[(i + 1) % 3]).normalized().dot(n);
		dot = Math::abs(dot);
		if (dot < edge_support_threshold) {
			*in_count = MIN(2, in_max);

			for (int j = 0; j < *in_count; j++) {
				in_vertices[j] = in_transform.xform(vertex[(j + i) % 3]);
			}

			return;
		}
	}

	*in_count = 1;
	in_vertices[0] = in_transform.xform(vertex[vert_support_idx]);
}

Vector3 Face3::get_closest_point_to(const Vector3 &in_point) const {
	Vector3 edge0 = vertex[1] - vertex[0];
	Vector3 edge1 = vertex[2] - vertex[0];
	Vector3 v0 = vertex[0] - in_point;

	real_t a = edge0.dot(edge0);
	real_t b = edge0.dot(edge1);
	real_t c = edge1.dot(edge1);
	real_t d = edge0.dot(v0);
	real_t e = edge1.dot(v0);

	real_t det = a * c - b * b;
	real_t s = b * e - c * d;
	real_t t = b * d - a * e;

	if (s + t < det) {
		if (s < 0.f) {
			if (t < 0.f) {
				if (d < 0.f) {
					s = CLAMP(-d / a, 0.f, 1.f);
					t = 0.f;
				} else {
					s = 0.f;
					t = CLAMP(-e / c, 0.f, 1.f);
				}
			} else {
				s = 0.f;
				t = CLAMP(-e / c, 0.f, 1.f);
			}
		} else if (t < 0.f) {
			s = CLAMP(-d / a, 0.f, 1.f);
			t = 0.f;
		} else {
			real_t invDet = 1.f / det;
			s *= invDet;
			t *= invDet;
		}
	} else {
		if (s < 0.f) {
			real_t tmp0 = b + d;
			real_t tmp1 = c + e;
			if (tmp1 > tmp0) {
				real_t numer = tmp1 - tmp0;
				real_t denom = a - 2 * b + c;
				s = CLAMP(numer / denom, 0.f, 1.f);
				t = 1 - s;
			} else {
				t = CLAMP(-e / c, 0.f, 1.f);
				s = 0.f;
			}
		} else if (t < 0.f) {
			if (a + d > b + e) {
				real_t numer = c + e - b - d;
				real_t denom = a - 2 * b + c;
				s = CLAMP(numer / denom, 0.f, 1.f);
				t = 1 - s;
			} else {
				s = CLAMP(-d / a, 0.f, 1.f);
				t = 0.f;
			}
		} else {
			real_t numer = c + e - b - d;
			real_t denom = a - 2 * b + c;
			s = CLAMP(numer / denom, 0.f, 1.f);
			t = 1.f - s;
		}
	}

	return vertex[0] + s * edge0 + t * edge1;
}
