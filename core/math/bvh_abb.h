/**************************************************************************/
/*  bvh_abb.h                                                             */

#pragma once

#include "core/math/aabb.h"

#include <cfloat> // FLT_MAX

// special optimized version of axis aligned bounding box
template <typename BOUNDS = AABB, typename POINT = Vector3>
struct BVH_ABB {
	struct ConvexHull {
		// convex hulls (optional)
		const Plane *planes;
		int num_planes;
		const Vector3 *points;
		int num_points;
	};

	struct Segment {
		POINT from;
		POINT to;
	};

	enum IntersectResult {
		IR_MISS = 0,
		IR_PARTIAL,
		IR_FULL,
	};

	// we store mins with a negative value in order to test them with SIMD
	POINT min;
	POINT neg_max;

	bool operator==(const BVH_ABB &in_other) const { return (min == in_other.min) && (neg_max == in_other.neg_max); }
	bool operator!=(const BVH_ABB &in_other) const { return (*this == in_other) == false; }

	void set(const POINT &in_min, const POINT &in_max) {
		min = in_min;
		neg_max = -in_max;
	}

	// to and from standard AABB
	void from(const BOUNDS &in_aabb_arg) {
		min = in_aabb_arg.position;
		neg_max = -(in_aabb_arg.position + in_aabb_arg.size);
	}

	void to(BOUNDS &out_aabb) const {
		out_aabb.position = min;
		out_aabb.size = calculate_size();
	}

	void merge(const BVH_ABB &in_o) {
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			neg_max[axis] = MIN(neg_max[axis], in_o.neg_max[axis]);
			min[axis] = MIN(min[axis], in_o.min[axis]);
		}
	}

	POINT calculate_size() const {
		return -neg_max - min;
	}

	POINT calculate_center() const {
		return POINT((calculate_size() * 0.5) + min);
	}

	real_t get_proximity_to(const BVH_ABB &in_b_arg) const {
		const POINT d = (min - neg_max) - (in_b_arg.min - in_b_arg.neg_max);
		real_t proximity = 0.0;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			proximity += Math::abs(d[axis]);
		}
		return proximity;
	}

	int select_by_proximity(const BVH_ABB &in_a_arg, const BVH_ABB &in_b_arg) const {
		return (get_proximity_to(in_a_arg) < get_proximity_to(in_b_arg) ? 0 : 1);
	}

	uint32_t find_cutting_planes(const typename BVH_ABB::ConvexHull &in_hull, uint32_t *in_plane_ids) const {
		uint32_t count = 0;

		for (int n = 0; n < in_hull.num_planes; n++) {
			const Plane &p = in_hull.planes[n];
			if (intersects_plane(p)) {
				in_plane_ids[count++] = n;
			}
		}

		return count;
	}

	bool intersects_plane(const Plane &in_p_arg) const {
		Vector3 size = calculate_size();
		Vector3 half_extents = size * 0.5;
		Vector3 ofs = min + half_extents;

		// forward side of plane?
		Vector3 point_offset(
				(in_p_arg.normal.x < 0) ? -half_extents.x : half_extents.x,
				(in_p_arg.normal.y < 0) ? -half_extents.y : half_extents.y,
				(in_p_arg.normal.z < 0) ? -half_extents.z : half_extents.z);
		Vector3 point = point_offset + ofs;

		if (!in_p_arg.is_point_over(point)) {
			return false;
		}

		point = -point_offset + ofs;
		if (in_p_arg.is_point_over(point)) {
			return false;
		}

		return true;
	}

	bool intersects_convex_optimized(const ConvexHull &in_hull, const uint32_t *in_plane_ids, uint32_t in_num_planes) const {
		Vector3 size = calculate_size();
		Vector3 half_extents = size * 0.5;
		Vector3 ofs = min + half_extents;

		for (unsigned int i = 0; i < in_num_planes; i++) {
			const Plane &p = in_hull.planes[in_plane_ids[i]];
			Vector3 point(
					(p.normal.x > 0) ? -half_extents.x : half_extents.x,
					(p.normal.y > 0) ? -half_extents.y : half_extents.y,
					(p.normal.z > 0) ? -half_extents.z : half_extents.z);
			point += ofs;
			if (p.is_point_over(point)) {
				return false;
			}
		}

		return true;
	}

	bool intersects_convex_partial(const ConvexHull &in_hull) const {
		BOUNDS bb;
		to(bb);
		return bb.intersects_convex_shape(in_hull.planes, in_hull.num_planes, in_hull.points, in_hull.num_points);
	}

	IntersectResult intersects_convex(const ConvexHull &in_hull) const {
		if (intersects_convex_partial(in_hull)) {
			// fully within? very important for tree checks
			if (is_within_convex(in_hull)) {
				return IR_FULL;
			}

			return IR_PARTIAL;
		}

		return IR_MISS;
	}

	bool is_within_convex(const ConvexHull &in_hull) const {
		// use half extents routine
		BOUNDS bb;
		to(bb);
		return bb.inside_convex_shape(in_hull.planes, in_hull.num_planes);
	}

	bool is_point_within_hull(const ConvexHull &in_hull, const Vector3 &in_pt) const {
		for (int n = 0; n < in_hull.num_planes; n++) {
			if (in_hull.planes[n].distance_to(in_pt) > 0.0f) {
				return false;
			}
		}
		return true;
	}

	bool intersects_segment(const Segment &in_s) const {
		BOUNDS bb;
		to(bb);
		return bb.intersects_segment(in_s.from, in_s.to);
	}

	bool intersects_point(const POINT &in_pt) const {
		POINT diff_max = -in_pt - neg_max;
		POINT diff_min = in_pt - min;
		bool result = true;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			result &= !std::signbit(diff_max[axis]);
			result &= !std::signbit(diff_min[axis]);
		}
		return result;
	}

	// Very hot in profiling, make sure optimized
	bool intersects(const BVH_ABB &in_o) const {
		POINT diff_max = -neg_max - in_o.min;
		POINT diff_min = -in_o.neg_max - min;
		bool result = true;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			result &= !std::signbit(diff_max[axis]);
			result &= !std::signbit(diff_min[axis]);
		}
		return result;
	}

	// for pre-swizzled tester (this object)
	bool intersects_swizzled(const BVH_ABB &in_o) const {
		POINT diff_min = min - in_o.min;
		POINT diff_max = neg_max - in_o.neg_max;
		bool result = true;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			result &= !std::signbit(diff_min[axis]);
			result &= !std::signbit(diff_max[axis]);
		}
		return result;
	}

	bool is_other_within(const BVH_ABB &in_o) const {
		POINT diff_max = in_o.neg_max - neg_max;
		POINT diff_min = in_o.min - min;
		bool result = true;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			result &= !std::signbit(diff_max[axis]);
			result &= !std::signbit(diff_min[axis]);
		}
		return result;
	}

	void grow(const POINT &in_change) {
		neg_max -= in_change;
		min -= in_change;
	}

	void expand(real_t in_change) {
		POINT change;
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			change[axis] = in_change;
		}
		grow(change);
	}

	// Actually surface area metric.
	real_t get_area() const {
		POINT d = calculate_size();
		return 2.0f * (d.x * d.y + d.y * d.z + d.z * d.x);
	}

	void set_to_max_opposite_extents() {
		for (int axis = 0; axis < POINT::AXIS_COUNT; ++axis) {
			neg_max[axis] = FLT_MAX;
		}
		min = neg_max;
	}
};
