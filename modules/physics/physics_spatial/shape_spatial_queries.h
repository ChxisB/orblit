/**************************************************************************/
/*  shape_spatial_queries.h                                               */

#pragma once

#include "core/math/geometry_spatial.h"

#include "modules/physics/physics_spatial/shape_spatial.h"

// Small pieces of geometry that several collision shapes answer their queries with.

// A face this well lined up with the direction is reported whole.
inline constexpr double SHAPE_FACE_ALIGNMENT = 0.9998;
inline constexpr double SHAPE_CAP_ALIGNMENT = 0.999;

// An edge counts when it is this close to a right angle with the direction. Testing the sine of the small angle is
// cheaper than testing the cosine of the large one.
inline const double SHAPE_EDGE_SINE = Math::sqrt(1.0 - 0.99999998 * 0.99999998);
inline const double SHAPE_CYLINDER_EDGE_SINE = Math::sqrt(1.0 - 0.999998 * 0.999998);

// The inertia of a solid box. Shapes with no closed form of their own borrow it from their bounds.
[[nodiscard]] inline Vector3 get_box_shape_inertia(const Vector3 &in_half_extents, real_t in_mass) {
	const real_t x = in_half_extents.x;
	const real_t y = in_half_extents.y;
	const real_t z = in_half_extents.z;
	return Vector3((in_mass / 3.0) * (y * y + z * z), (in_mass / 3.0) * (x * x + z * z), (in_mass / 3.0) * (x * x + y * y));
}

struct ShapeSpan {
	real_t min = 0.0;
	real_t max = 0.0;
};

// How far a set of points reaches along an axis, after it is moved into place.
[[nodiscard]] inline ShapeSpan get_shape_span(const Vector3 *in_points, int in_count, const Transform3D &in_transform, const Vector3 &in_axis) {
	ShapeSpan span;
	for (int i = 0; i < in_count; i++) {
		const real_t along = in_axis.dot(in_transform.xform(in_points[i]));
		if (i == 0 || along > span.max) {
			span.max = along;
		}
		if (i == 0 || along < span.min) {
			span.min = along;
		}
	}
	return span;
}

// The first of the points that reaches furthest in a direction, or -1 when there are none.
[[nodiscard]] inline int find_farthest_point(const Vector3 *in_points, int in_count, const Vector3 &in_direction) {
	int best = -1;
	real_t best_reach = 0.0;
	for (int i = 0; i < in_count; i++) {
		const real_t reach = in_direction.dot(in_points[i]);
		if (best == -1 || reach > best_reach) {
			best = i;
			best_reach = reach;
		}
	}
	return best;
}

// Keeps the candidate point closest to a target.
struct ShapeNearest {
	Vector3 target;
	Vector3 point{};
	real_t distance = 1e20;

	void offer(const Vector3 &in_candidate) {
		const real_t candidate_distance = target.distance_to(in_candidate);
		if (candidate_distance < distance) {
			point = in_candidate;
			distance = candidate_distance;
		}
	}
};

// Keeps the hit a ray reaches first, among the several parts of a shape.
struct ShapeFirstHit {
	Vector3 direction;
	Vector3 point{};
	Vector3 normal{};
	real_t along = 1e20;
	bool found = false;

	void offer(const Vector3 &in_point, const Vector3 &in_normal) {
		const real_t candidate = direction.dot(in_point);
		if (candidate < along) {
			along = candidate;
			point = in_point;
			normal = in_normal;
			found = true;
		}
	}

	[[nodiscard]] bool report(Vector3 &out_point, Vector3 &out_normal) const {
		if (found) {
			out_point = point;
			out_normal = normal;
		}
		return found;
	}
};

// The point on the round side of an upright shape that faces a direction, level with its middle.
[[nodiscard]] inline Vector3 get_side_point(const Vector3 &in_direction, real_t in_radius) {
	Vector3 side = Vector3(in_direction.x, 0.0, in_direction.z).normalized();
	side *= in_radius;
	return side;
}

inline void write_upright_edge(const Vector3 &in_middle, real_t in_half_height, Vector3 *out_ends) {
	out_ends[0] = in_middle;
	out_ends[0].y += in_half_height;
	out_ends[1] = in_middle;
	out_ends[1].y -= in_half_height;
}

// The closest point of a capsule around a segment. A point inside it is its own answer.
[[nodiscard]] inline Vector3 get_closest_near_segment(const Vector3 &in_point, const Vector3 &in_from, const Vector3 &in_to, real_t in_radius) {
	const Vector3 on_segment = Geometry3D::get_closest_point_to_segment(in_point, in_from, in_to);
	if (on_segment.distance_to(in_point) < in_radius) {
		return in_point;
	}
	return on_segment + (in_point - on_segment).normalized() * in_radius;
}
