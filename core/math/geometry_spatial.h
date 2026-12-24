/**************************************************************************/
/*  geometry_spatial.h                                                         */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/delaunay_spatial.h"
#include "core/math/face3.h"
#include "core/math/vector2.h"

namespace Geometry3D {
void get_closest_points_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1, Vector3 &out_ps, Vector3 &out_qt);
real_t get_closest_distance_between_segments(const Vector3 &in_p0, const Vector3 &in_p1, const Vector3 &in_q0, const Vector3 &in_q1);

// Möller-Trumbore. Gives the crossing as a multiple of in_along from in_from.
// False when the line misses the triangle or runs along its plane.
[[nodiscard]] inline bool line_triangle_parameter(const Vector3 &in_from, const Vector3 &in_along, const Face3 &in_triangle, real_t &out_t) {
	const Vector3 edge1 = in_triangle.vertex[1] - in_triangle.vertex[0];
	const Vector3 edge2 = in_triangle.vertex[2] - in_triangle.vertex[0];
	const Vector3 pvec = in_along.cross(edge2);
	const real_t determinant = edge1.dot(pvec);
	if (Math::is_zero_approx(determinant)) {
		return false;
	}
	const real_t inverse = 1.0f / determinant;
	const Vector3 tvec = in_from - in_triangle.vertex[0];
	const real_t u = inverse * tvec.dot(pvec);
	if ((u < 0.0f) || (u > 1.0f)) {
		return false;
	}
	const Vector3 qvec = tvec.cross(edge1);
	const real_t v = inverse * in_along.dot(qvec);
	if ((v < 0.0f) || (u + v > 1.0f)) {
		return false;
	}
	out_t = inverse * edge2.dot(qvec);
	return true;
}

inline bool ray_intersects_triangle(const Vector3 &in_from, const Vector3 &in_dir_arg, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2, Vector3 *out_res = nullptr) {
	real_t t = 0;
	// The small margin keeps a ray from hitting the surface it starts on.
	if (!line_triangle_parameter(in_from, in_dir_arg, Face3(in_v0, in_v1, in_v2), t) || !(t > 0.00001f)) {
		return false;
	}
	if (out_res) {
		*out_res = in_from + in_dir_arg * t;
	}
	return true;
}

inline bool segment_intersects_triangle(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2, Vector3 *out_res = nullptr) {
	const Vector3 along = in_to - in_from;
	real_t t = 0;
	if (!line_triangle_parameter(in_from, along, Face3(in_v0, in_v1, in_v2), t) || !(t > (real_t)CMP_EPSILON && t <= 1.0f)) {
		return false;
	}
	if (out_res) {
		*out_res = in_from + along * t;
	}
	return true;
}

inline bool segment_intersects_sphere(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_sphere_pos, real_t in_sphere_radius, Vector3 *out_res = nullptr, Vector3 *out_norm = nullptr) {
	const Vector3 to_center = in_sphere_pos - in_from;
	const Vector3 along = in_to - in_from;
	const real_t length = along.length();
	if (length < (real_t)CMP_EPSILON) {
		return false; // A segment with no length has no direction.
	}
	const Vector3 direction = along / length;
	const real_t center_at = direction.dot(to_center);
	const real_t miss = to_center.distance_to(direction * center_at);
	if (miss >= in_sphere_radius) {
		return false;
	}
	const real_t half_chord_squared = in_sphere_radius * in_sphere_radius - miss * miss;
	real_t enter = center_at;
	if (half_chord_squared >= (real_t)CMP_EPSILON) {
		enter -= Math::sqrt(half_chord_squared);
	}
	// Only the near side counts, so a segment starting inside reports no hit.
	if (enter < 0 || enter > length) {
		return false;
	}
	const Vector3 hit = in_from + direction * enter;
	if (out_res) {
		*out_res = hit;
	}
	if (out_norm) {
		*out_norm = (hit - in_sphere_pos).normalized();
	}
	return true;
}

// Finds which fraction of the 1D segment from in_span.x to in_span.y lies
// within in_half of zero. False when none of it does.
[[nodiscard]] inline bool segment_clip_to_slab(const Vector2 &in_span, real_t in_half, real_t &out_enter, real_t &out_exit) {
	// A falling segment is mirrored, so only the rising case needs handling.
	const bool rising = in_span.x < in_span.y;
	const real_t from = rising ? in_span.x : -in_span.x;
	const real_t to = rising ? in_span.y : -in_span.y;
	if (from > in_half || to < -in_half) {
		return false;
	}
	const real_t length = to - from;
	out_enter = (from < -in_half) ? ((-in_half - from) / length) : 0;
	out_exit = (to > in_half) ? ((in_half - from) / length) : 1;
	return true;
}

// A flat cut through a cylinder that holds a segment. The cylinder shows up in
// it as a rectangle.
struct CylinderCut {
	Vector3 side; // Across the cylinder, within the cut.
	real_t half_width = 0;
};

// False when the segment passes too far from the axis to cut the cylinder.
[[nodiscard]] inline bool cylinder_cut_along_segment(const Vector3 &in_from, const Vector3 &in_direction, const Vector2 &in_axis_and_radius, CylinderCut &out_cut) {
	const int axis = int(in_axis_and_radius.x);
	const real_t radius = in_axis_and_radius.y;
	Vector3 cylinder_axis;
	cylinder_axis[axis] = 1.0f;

	const Vector3 across = in_direction.cross(cylinder_axis);
	const real_t across_length = across.length();
	Vector3 cut_normal;
	if (across_length < (real_t)CMP_EPSILON) {
		// The segment runs along the axis, so any side direction will do.
		cut_normal[(axis + 1) % 3] = 1.0f;
	} else {
		cut_normal = across / across_length;
	}
	const real_t offset = cut_normal.dot(in_from);
	if (offset >= radius) {
		return false;
	}
	const real_t half_width_squared = radius * radius - offset * offset;
	if (half_width_squared < (real_t)CMP_EPSILON) {
		return false; // A grazing cut is too thin to measure.
	}
	out_cut.half_width = Math::sqrt(half_width_squared);
	out_cut.side = cut_normal.cross(cylinder_axis).normalized();
	return true;
}

struct RectangleEntry {
	real_t at = 0; // Fraction of the segment where it gets in.
	int axis = -1; // Side it got in through, or -1 when it starts inside.
};

// Clips a segment by the rectangle of half size in_half around the origin.
[[nodiscard]] inline bool segment_clip_to_rectangle(const Vector2 &in_start, const Vector2 &in_end, const Vector2 &in_half, RectangleEntry &out_entry) {
	real_t leave = 1;
	for (int i = 0; i < 2; i++) {
		real_t enter = 0, exit = 0;
		if (!segment_clip_to_slab(Vector2(in_start[i], in_end[i]), in_half[i], enter, exit)) {
			return false;
		}
		if (enter > out_entry.at) {
			out_entry.at = enter;
			out_entry.axis = i;
		}
		leave = MIN(exit, leave);
		if (leave < out_entry.at) {
			return false;
		}
	}
	return true;
}

// The normal where a segment meets a cylinder, from the side wall or a cap.
inline Vector3 cylinder_hit_normal(const Vector3 &in_hit, int in_cylinder_axis, bool in_on_cap) {
	Vector3 normal = in_hit;
	if (in_on_cap) {
		normal[(in_cylinder_axis + 1) % 3] = 0;
		normal[(in_cylinder_axis + 2) % 3] = 0;
	} else {
		normal[in_cylinder_axis] = 0;
	}
	normal.normalize();
	return normal;
}

inline bool segment_intersects_cylinder(const Vector3 &in_from, const Vector3 &in_to, real_t in_height_arg, real_t in_radius, Vector3 *out_res = nullptr, Vector3 *out_norm = nullptr, int in_cylinder_axis = 2) {
	const Vector3 along = in_to - in_from;
	const real_t length = along.length();
	if (length < (real_t)CMP_EPSILON) {
		return false;
	}
	RETURN_VALUE_IF(in_cylinder_axis < 0, false);
	RETURN_VALUE_IF(in_cylinder_axis > 2, false);

	// The test runs in the plane that holds the segment's direction and the axis.
	CylinderCut cut;
	if (!cylinder_cut_along_segment(in_from, along / length, Vector2(in_cylinder_axis, in_radius), cut)) {
		return false;
	}
	const Vector2 start(cut.side.dot(in_from), in_from[in_cylinder_axis]);
	const Vector2 end(cut.side.dot(in_to), in_to[in_cylinder_axis]);
	RectangleEntry entry;
	if (!segment_clip_to_rectangle(start, end, Vector2(cut.half_width, in_height_arg * 0.5f), entry)) {
		return false;
	}

	const Vector3 hit = in_from + (along * entry.at);
	const Vector3 normal = cylinder_hit_normal(hit, in_cylinder_axis, entry.axis != 0);
	if (out_res) {
		*out_res = hit;
	}
	if (out_norm) {
		*out_norm = normal;
	}
	return true;
}

// The part of a line still inside every plane seen so far.
struct ConvexSpan {
	real_t enter = -1e20;
	real_t leave = 1e20;
	int plane_index = 0; // The plane being looked at.
	int entry_plane = -1;
};

// Planes faced head on move the entry later. The rest move the exit earlier.
// False when this plane alone keeps the line outside.
[[nodiscard]] inline bool convex_narrow_span(const Vector3 &in_from, const Vector3 &in_direction, const Plane &in_plane, ConvexSpan &io_span) {
	const real_t facing = in_plane.normal.dot(in_direction);
	if (Math::abs(facing) <= (real_t)CMP_EPSILON) {
		return !in_plane.is_point_over(in_from);
	}
	const real_t at = -in_plane.distance_to(in_from) / facing;
	if (facing > 0) {
		io_span.leave = MIN(at, io_span.leave);
	} else if (at > io_span.enter) {
		io_span.enter = at;
		io_span.entry_plane = io_span.plane_index;
	}
	return true;
}

inline bool segment_intersects_convex(const Vector3 &in_from, const Vector3 &in_to, const Plane *in_planes, int in_plane_count, Vector3 *out_res, Vector3 *out_norm) {
	const Vector3 along = in_to - in_from;
	const real_t length = along.length();
	if (length < (real_t)CMP_EPSILON) {
		return false;
	}
	const Vector3 direction = along / length;

	ConvexSpan span;
	for (; span.plane_index < in_plane_count; span.plane_index++) {
		if (!convex_narrow_span(in_from, direction, in_planes[span.plane_index], span)) {
			return false;
		}
	}
	if (span.leave <= span.enter || span.enter < 0 || span.enter > length || span.entry_plane == -1) {
		return false;
	}
	if (out_res) {
		*out_res = in_from + direction * span.enter;
	}
	if (out_norm) {
		*out_norm = in_planes[span.entry_plane].normal;
	}
	return true;
}

// How far along the line from in_a to in_b the point projects, 0 at in_a and
// 1 at in_b. False when the two ends are the same point.
[[nodiscard]] inline bool segment_fraction(const Vector3 &in_point, const Vector3 &in_a, const Vector3 &in_b, real_t &out_fraction) {
	const Vector3 along = in_b - in_a;
	const real_t length_squared = along.length_squared();
	if (length_squared < 1e-20f) {
		return false;
	}
	out_fraction = along.dot(in_point - in_a) / length_squared;
	return true;
}

inline Vector3 get_closest_point_to_segment(const Vector3 &in_point, const Vector3 &in_segment_a, const Vector3 &in_segment_b) {
	real_t fraction = 0;
	if (!segment_fraction(in_point, in_segment_a, in_segment_b, fraction) || fraction <= 0.0f) {
		return in_segment_a;
	}
	if (fraction >= 1.0f) {
		return in_segment_b;
	}
	return in_segment_a + (in_segment_b - in_segment_a) * fraction;
}

inline Vector3 get_closest_point_to_segment_uncapped(const Vector3 &in_point, const Vector3 &in_segment_a, const Vector3 &in_segment_b) {
	real_t fraction = 0;
	if (!segment_fraction(in_point, in_segment_a, in_segment_b, fraction)) {
		return in_segment_a;
	}
	return in_segment_a + (in_segment_b - in_segment_a) * fraction;
}

inline bool point_in_projected_triangle(const Vector3 &in_point, const Vector3 &in_v1, const Vector3 &in_v2, const Vector3 &in_v3) {
	// Inside means all three sub triangles turn the same way as the whole one.
	const Vector3 normal = (in_v1 - in_v3).cross(in_v1 - in_v2);
	return !(normal.dot((in_point - in_v3).cross(in_point - in_v2)) < 0 ||
			normal.dot((in_v1 - in_v3).cross(in_v1 - in_point)) < 0 ||
			normal.dot((in_v1 - in_point).cross(in_v1 - in_v2)) < 0);
}

struct SphereContact {
	Vector3 on_triangle;
	Vector3 on_sphere;
};

enum class SphereEdgeTouch {
	OUT_OF_REACH,
	TOUCHES,
	MISSES,
};

// Tests a sphere against one triangle edge. OUT_OF_REACH means the edge's whole
// line is too far off, so another edge may still touch.
[[nodiscard]] inline SphereEdgeTouch sphere_touches_edge(const Vector3 (&in_edge)[2], const Vector3 &in_center, real_t in_radius, SphereContact &out_contact) {
	const Vector3 along = in_edge[0] - in_edge[1];
	const Vector3 from_end = in_center - in_edge[1];
	Vector3 away = along.cross(from_end).cross(along);
	away.normalize();
	if (Math::abs(away.dot(from_end)) > in_radius) {
		return SphereEdgeTouch::OUT_OF_REACH;
	}

	const real_t at = along.dot(from_end);
	if (at >= 0 && at < along.dot(along)) {
		out_contact.on_triangle = in_center - away * (away.dot(from_end));
		out_contact.on_sphere = in_center - away * in_radius;
		return SphereEdgeTouch::TOUCHES;
	}

	const real_t radius_squared = in_radius * in_radius;
	const bool near_end = from_end.length_squared() < radius_squared;
	if (!near_end && !(from_end.distance_squared_to(along) < radius_squared)) {
		return SphereEdgeTouch::MISSES;
	}
	const Vector3 &corner = in_edge[near_end ? 1 : 0];
	out_contact.on_triangle = corner;
	out_contact.on_sphere = in_center - (in_center - corner).normalized() * in_radius;
	return SphereEdgeTouch::TOUCHES;
}

inline bool triangle_sphere_intersection_test(const Vector3 &in_triangle_a, const Vector3 &in_triangle_b, const Vector3 &in_triangle_c, const Vector3 &in_normal, const Vector3 &in_sphere_pos, real_t in_sphere_radius, Vector3 &out_triangle_contact, Vector3 &out_sphere_contact) {
	const real_t height = in_normal.dot(in_sphere_pos) - in_normal.dot(in_triangle_a);
	if (height > in_sphere_radius || height < -in_sphere_radius) {
		return false;
	}

	const Vector3 dropped = in_sphere_pos - (in_normal * height);
	if (point_in_projected_triangle(dropped, in_triangle_a, in_triangle_b, in_triangle_c)) {
		out_triangle_contact = dropped;
		out_sphere_contact = in_sphere_pos - in_normal * in_sphere_radius;
		return true;
	}

	// Outside the face, only the first edge within reach can be the contact.
	const Vector3 corners[3] = { in_triangle_a, in_triangle_b, in_triangle_c };
	for (int i = 0; i < 3; i++) {
		const Vector3 edge[2] = { corners[i], corners[(i + 1) % 3] };
		SphereContact contact;
		const SphereEdgeTouch touch = sphere_touches_edge(edge, in_sphere_pos, in_sphere_radius, contact);
		if (touch == SphereEdgeTouch::OUT_OF_REACH) {
			continue;
		}
		if (touch == SphereEdgeTouch::MISSES) {
			return false;
		}
		out_triangle_contact = contact.on_triangle;
		out_sphere_contact = contact.on_sphere;
		return true;
	}
	return false;
}

// -1 below the plane, 1 above it, 0 on it.
inline int plane_side_of_point(const Plane &in_plane, const Vector3 &in_point) {
	const real_t distance = in_plane.distance_to(in_point);
	if (distance < (real_t)-CMP_POINT_IN_PLANE_EPSILON) {
		return -1;
	}
	return distance > (real_t)CMP_POINT_IN_PLANE_EPSILON ? 1 : 0;
}

// Where the edge from a point below the plane to one above it crosses.
inline Vector3 plane_crossing_point(const Plane &in_plane, const Vector3 &in_below, const Vector3 &in_above) {
	const Vector3 segment = in_below - in_above;
	const real_t distance = in_plane.distance_to(in_below) / in_plane.normal.dot(segment);
	return in_below + segment * -distance;
}

// Keeps the part of a polygon that lies below the plane.
inline Vector<Vector3> clip_polygon(const Vector<Vector3> &in_polygon, const Plane &in_plane) {
	bool any_below = false;
	bool any_above = false;
	for (const Vector3 &point : in_polygon) {
		const int side = plane_side_of_point(in_plane, point);
		any_below = any_below || side < 0;
		any_above = any_above || side > 0;
	}
	if (!any_above) {
		return in_polygon;
	}
	if (!any_below) {
		return Vector<Vector3>();
	}

	Vector<Vector3> clipped;
	Vector3 previous = in_polygon[in_polygon.size() - 1];
	int previous_side = plane_side_of_point(in_plane, previous);
	for (const Vector3 &point : in_polygon) {
		const int side = plane_side_of_point(in_plane, point);
		if (side * previous_side < 0) {
			clipped.push_back(side < 0 ? plane_crossing_point(in_plane, point, previous) : plane_crossing_point(in_plane, previous, point));
		}
		if (side <= 0) {
			clipped.push_back(point);
		}
		previous = point;
		previous_side = side;
	}
	return clipped;
}

inline Vector<int32_t> tetrahedralize_delaunay(const Vector<Vector3> &in_points_arg) {
	const Vector<Delaunay3D::OutputSimplex> simplices = Delaunay3D::tetrahedralize(in_points_arg);
	Vector<int32_t> indices;
	indices.resize(4 * simplices.size());
	int32_t *write = indices.ptrw();
	for (const Delaunay3D::OutputSimplex &simplex : simplices) {
		for (const uint32_t point : simplex.points) {
			*write++ = point;
		}
	}
	return indices;
}

// Create a "wrap" that encloses the given geometry.
Vector<Face3> wrap_geometry(const Vector<Face3> &in_array, real_t *in_error_arg = nullptr);

struct MeshData {
	struct Face {
		Plane plane;
		LocalVector<int> indices;
	};

	LocalVector<Face> faces;

	struct Edge {
		int vertex_a, vertex_b;
		int face_a, face_b;
	};

	LocalVector<Edge> edges;

	LocalVector<Vector3> vertices;

	void optimize_vertices();
};

MeshData build_convex_mesh(const Vector<Plane> &in_planes);
Vector<Plane> build_sphere_planes(real_t in_radius, int in_lats, int in_lons, Vector3::Axis in_axis = Vector3::AXIS_Z);
Vector<Plane> build_box_planes(const Vector3 &in_extents);
Vector<Plane> build_cylinder_planes(real_t in_radius, real_t in_height_arg, int in_sides, Vector3::Axis in_axis = Vector3::AXIS_Z);
Vector<Plane> build_capsule_planes(real_t in_radius, real_t in_height_arg, int in_sides, int in_lats, Vector3::Axis in_axis = Vector3::AXIS_Z);

Vector<Vector3> compute_convex_mesh_points(const Plane *in_planes, int in_plane_count);

// True when a plane cuts a box of half size in_maxbox centered on the origin.
_FORCE_INLINE_ bool planeBoxOverlap(Vector3 in_normal, real_t in_d, Vector3 in_maxbox) {
	Vector3 nearest, farthest;
	for (int axis = 0; axis < 3; axis++) {
		const real_t reach = in_normal[axis] > 0.0f ? in_maxbox[axis] : -in_maxbox[axis];
		nearest[axis] = -reach;
		farthest[axis] = reach;
	}
	return !(in_normal.dot(nearest) + in_d > 0.0f) && in_normal.dot(farthest) + in_d >= 0.0f;
}

// True when the interval between two projected corners misses the box's.
inline bool is_separating_interval(real_t in_p, real_t in_q, real_t in_radius) {
	const bool ordered = in_p < in_q;
	const real_t low = ordered ? in_p : in_q;
	const real_t high = ordered ? in_q : in_p;
	return low > in_radius || high < -in_radius;
}

// The next three test the axis made by crossing a triangle edge with X, Y or Z.
// in_a and in_b are the two corners that project to different places on it.
inline bool separates_across_x(const Vector3 &in_edge, const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_half) {
	return is_separating_interval(in_edge.z * in_a.y - in_edge.y * in_a.z, in_edge.z * in_b.y - in_edge.y * in_b.z,
			Math::abs(in_edge.z) * in_half.y + Math::abs(in_edge.y) * in_half.z);
}

inline bool separates_across_y(const Vector3 &in_edge, const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_half) {
	return is_separating_interval(-in_edge.z * in_a.x + in_edge.x * in_a.z, -in_edge.z * in_b.x + in_edge.x * in_b.z,
			Math::abs(in_edge.z) * in_half.x + Math::abs(in_edge.x) * in_half.z);
}

inline bool separates_across_z(const Vector3 &in_edge, const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_half) {
	return is_separating_interval(in_edge.y * in_a.x - in_edge.x * in_a.y, in_edge.y * in_b.x - in_edge.x * in_b.y,
			Math::abs(in_edge.y) * in_half.x + Math::abs(in_edge.x) * in_half.y);
}

// X and Y always pick the same two corners for an edge, so they go together.
inline bool separates_across_x_or_y(const Vector3 &in_edge, const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_half) {
	return separates_across_x(in_edge, in_a, in_b, in_half) || separates_across_y(in_edge, in_a, in_b, in_half);
}

// The box's own axes compare against the triangle's bounds.
inline bool triangle_bounds_miss_box(const Vector3 &in_v0, const Vector3 &in_v1, const Vector3 &in_v2, const Vector3 &in_half) {
	for (int axis = 0; axis < 3; axis++) {
		const real_t low = MIN(in_v2[axis], MIN(in_v1[axis], in_v0[axis]));
		const real_t high = MAX(in_v2[axis], MAX(in_v1[axis], in_v0[axis]));
		if (low > in_half[axis] || high < -in_half[axis]) {
			return true;
		}
	}
	return false;
}

// Separating axis test between a triangle and an axis aligned box.
_FORCE_INLINE_ bool triangle_box_overlap(const Vector3 &in_box_center, const Vector3 in_box_half_size, const Vector3 *in_triverts) {
	// Working around the box center puts the box at the origin.
	const Vector3 v0 = in_triverts[0] - in_box_center;
	const Vector3 v1 = in_triverts[1] - in_box_center;
	const Vector3 v2 = in_triverts[2] - in_box_center;
	const Vector3 e0 = v1 - v0;
	const Vector3 e1 = v2 - v1;
	const Vector3 e2 = v0 - v2;
	const Vector3 &half = in_box_half_size;

	// The nine edge axes reject most misses, so they go first.
	if (separates_across_x_or_y(e0, v0, v2, half) || separates_across_z(e0, v2, v1, half)) {
		return false;
	}
	if (separates_across_x_or_y(e1, v0, v2, half) || separates_across_z(e1, v0, v1, half)) {
		return false;
	}
	if (separates_across_x_or_y(e2, v0, v1, half) || separates_across_z(e2, v2, v1, half)) {
		return false;
	}

	if (triangle_bounds_miss_box(v0, v1, v2, half)) {
		return false;
	}

	// Last is the triangle's own plane.
	const Vector3 normal = e0.cross(e1);
	const real_t d = -normal.dot(v0);
	return planeBoxOverlap(normal, d, half);
}

Vector<uint32_t> generate_edf(const Vector<bool> &in_voxels, const Vector3i &in_size_arg, bool in_negative);
Vector<int8_t> generate_sdf8(const Vector<uint32_t> &in_positive, const Vector<uint32_t> &in_negative);

inline Vector3 triangle_get_barycentric_coords(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_c, const Vector3 &in_pos_arg) {
	const Vector3 ab = in_b_arg - in_a_arg;
	const Vector3 ac = in_c - in_a_arg;
	const Vector3 ap = in_pos_arg - in_a_arg;
	const real_t ab_ab = ab.dot(ab);
	const real_t ab_ac = ab.dot(ac);
	const real_t ac_ac = ac.dot(ac);
	const real_t ap_ab = ap.dot(ab);
	const real_t ap_ac = ap.dot(ac);
	const real_t area_squared = (ab_ab * ac_ac - ab_ac * ab_ac);
	if (area_squared == 0) {
		return Vector3(); // A triangle with no area has no coordinates.
	}
	const real_t v = (ac_ac * ap_ab - ab_ac * ap_ac) / area_squared;
	const real_t w = (ab_ab * ap_ac - ab_ac * ap_ab) / area_squared;
	return Vector3(1.0f - v - w, v, w);
}

inline real_t scalar_triple_product(const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_c) {
	return in_a.dot(in_b.cross(in_c));
}

inline Color tetrahedron_get_barycentric_coords(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_c, const Vector3 &in_d, const Vector3 &in_pos_arg) {
	const Vector3 ap = in_pos_arg - in_a_arg;
	const Vector3 bp = in_pos_arg - in_b_arg;
	const Vector3 ab = in_b_arg - in_a_arg;
	const Vector3 ac = in_c - in_a_arg;
	const Vector3 ad = in_d - in_a_arg;

	// Each weight is the volume opposite a corner over the whole volume.
	const real_t opposite_a = scalar_triple_product(bp, in_d - in_b_arg, in_c - in_b_arg);
	const real_t opposite_b = scalar_triple_product(ap, ac, ad);
	const real_t opposite_c = scalar_triple_product(ap, ad, ab);
	const real_t opposite_d = scalar_triple_product(ap, ab, ac);
	const real_t per_volume = 1 / scalar_triple_product(ab, ac, ad);
	return Color(float(opposite_a * per_volume), float(opposite_b * per_volume), float(opposite_c * per_volume), float(opposite_d * per_volume));
}

_FORCE_INLINE_ Vector3 octahedron_map_decode(const Vector2 &in_uv) {
	const Vector2 flat = in_uv * 2.0f - Vector2(1.0f, 1.0f);
	const real_t height = 1.0f - Math::abs(flat.x) - Math::abs(flat.y);
	// The lower half of the octahedron is folded out over the corners.
	const real_t fold = CLAMP(-height, 0.0f, 1.0f);
	return Vector3(flat.x + (flat.x >= 0 ? -fold : fold), flat.y + (flat.y >= 0 ? -fold : fold), height).normalized();
}
} //namespace Geometry3D
