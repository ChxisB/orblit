/**************************************************************************/
/*  aabb.h                                                                */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/math/plane.h"
#include "core/math/vector3.h"

/**
 * AABB (Axis Aligned Bounding Box)
 * This is implemented by a point (position) and the box size.
 */

class Variant;

struct [[nodiscard]] AABB {
	Vector3 position;
	Vector3 size;

	real_t get_volume() const;
	_FORCE_INLINE_ bool has_volume() const {
		return size.x > 0.0f && size.y > 0.0f && size.z > 0.0f;
	}

	_FORCE_INLINE_ bool has_surface() const {
		return size.x > 0.0f || size.y > 0.0f || size.z > 0.0f;
	}

	const Vector3 &get_position() const { return position; }
	void set_position(const Vector3 &in_pos_arg) { position = in_pos_arg; }
	const Vector3 &get_size() const { return size; }
	void set_size(const Vector3 &in_size_arg) { size = in_size_arg; }

	constexpr bool operator==(const AABB &in_rval) const {
		return position == in_rval.position && size == in_rval.size;
	}
	constexpr bool operator!=(const AABB &in_rval) const {
		return position != in_rval.position || size != in_rval.size;
	}

	bool is_equal_approx(const AABB &in_aabb_arg) const;
	bool is_same(const AABB &in_aabb_arg) const;
	bool is_finite() const;
	_FORCE_INLINE_ bool intersects(const AABB &in_aabb_arg) const; /// Both AABBs overlap
	_FORCE_INLINE_ bool intersects_inclusive(const AABB &in_aabb_arg) const; /// Both AABBs (or their faces) overlap
	_FORCE_INLINE_ bool encloses(const AABB &in_aabb_arg) const; /// in_aabb_arg is completely inside this

	AABB merge(const AABB &in_with) const;
	void merge_with(const AABB &in_aabb_arg); ///merge with another AABB
	AABB intersection(const AABB &in_aabb_arg) const; ///get box where two intersect, empty if no intersection occurs
	_FORCE_INLINE_ bool smits_intersect_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, real_t in_t0, real_t in_t1) const;

	bool intersects_segment(const Vector3 &in_from, const Vector3 &in_to, Vector3 *out_intersection_point = nullptr, Vector3 *out_normal = nullptr) const;
	bool intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg) const {
		bool inside;
		return find_intersects_ray(in_from, in_dir_arg, inside);
	}
	bool find_intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, bool &out_inside, Vector3 *out_intersection_point = nullptr, Vector3 *out_normal = nullptr) const;

	_FORCE_INLINE_ bool intersects_convex_shape(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count) const;
	_FORCE_INLINE_ bool inside_convex_shape(const Plane *in_planes, int in_plane_count) const;
	bool intersects_plane(const Plane &in_plane) const;

	_FORCE_INLINE_ bool has_point(const Vector3 &in_point) const;
	_FORCE_INLINE_ Vector3 get_support(const Vector3 &in_direction) const;

	Vector3 get_longest_axis() const;
	int get_longest_axis_index() const;
	_FORCE_INLINE_ real_t get_longest_axis_size() const;

	Vector3 get_shortest_axis() const;
	int get_shortest_axis_index() const;
	_FORCE_INLINE_ real_t get_shortest_axis_size() const;

	AABB grow(real_t in_by) const;
	_FORCE_INLINE_ void grow_by(real_t in_amount);

	void get_edge(int in_edge, Vector3 &out_from, Vector3 &out_to) const;
	_FORCE_INLINE_ Vector3 get_endpoint(int in_point) const;

	AABB expand(const Vector3 &in_vector) const;
	_FORCE_INLINE_ void project_range_in_plane(const Plane &in_plane, real_t &out_min, real_t &out_max_arg) const;
	_FORCE_INLINE_ void expand_to(const Vector3 &in_vector); /** expand to contain a point if necessary */

	_FORCE_INLINE_ AABB abs() const {
		return AABB(position + size.minf(0), size.abs());
	}

	Variant intersects_segment_bind(const Vector3 &in_from, const Vector3 &in_to) const;
	Variant intersects_ray_bind(const Vector3 &in_from, const Vector3 &in_dir_arg) const;

	_FORCE_INLINE_ void quantize(real_t in_unit);
	_FORCE_INLINE_ AABB quantized(real_t in_unit) const;

	_FORCE_INLINE_ void set_end(const Vector3 &in_end_arg) {
		size = in_end_arg - position;
	}

	_FORCE_INLINE_ Vector3 get_end() const {
		return position + size;
	}

	_FORCE_INLINE_ Vector3 get_center() const {
		return position + (size * 0.5f);
	}

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_real(position.x);
		h = hash_murmur3_one_real(position.y, h);
		h = hash_murmur3_one_real(position.z, h);
		h = hash_murmur3_one_real(size.x, h);
		h = hash_murmur3_one_real(size.y, h);
		h = hash_murmur3_one_real(size.z, h);
		return hash_fmix32(h);
	}

	explicit operator String() const;

	AABB() = default;
	constexpr AABB(const Vector3 &in_pos_arg, const Vector3 &in_size_arg) :
			position(in_pos_arg),
			size(in_size_arg) {
	}
	constexpr AABB(real_t in_pos_x, real_t in_pos_y, real_t in_pos_z, real_t in_size_x, real_t in_size_y, real_t in_size_z) :
			position(in_pos_x, in_pos_y, in_pos_z),
			size(in_size_x, in_size_y, in_size_z) {
	}
};

inline bool AABB::intersects(const AABB &in_aabb_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0 || in_aabb_arg.size.x < 0 || in_aabb_arg.size.y < 0 || in_aabb_arg.size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	if (position.x >= (in_aabb_arg.position.x + in_aabb_arg.size.x)) {
		return false;
	}
	if ((position.x + size.x) <= in_aabb_arg.position.x) {
		return false;
	}
	if (position.y >= (in_aabb_arg.position.y + in_aabb_arg.size.y)) {
		return false;
	}
	if ((position.y + size.y) <= in_aabb_arg.position.y) {
		return false;
	}
	if (position.z >= (in_aabb_arg.position.z + in_aabb_arg.size.z)) {
		return false;
	}
	if ((position.z + size.z) <= in_aabb_arg.position.z) {
		return false;
	}

	return true;
}

inline bool AABB::intersects_inclusive(const AABB &in_aabb_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0 || in_aabb_arg.size.x < 0 || in_aabb_arg.size.y < 0 || in_aabb_arg.size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	if (position.x > (in_aabb_arg.position.x + in_aabb_arg.size.x)) {
		return false;
	}
	if ((position.x + size.x) < in_aabb_arg.position.x) {
		return false;
	}
	if (position.y > (in_aabb_arg.position.y + in_aabb_arg.size.y)) {
		return false;
	}
	if ((position.y + size.y) < in_aabb_arg.position.y) {
		return false;
	}
	if (position.z > (in_aabb_arg.position.z + in_aabb_arg.size.z)) {
		return false;
	}
	if ((position.z + size.z) < in_aabb_arg.position.z) {
		return false;
	}

	return true;
}

inline bool AABB::encloses(const AABB &in_aabb_arg) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0 || in_aabb_arg.size.x < 0 || in_aabb_arg.size.y < 0 || in_aabb_arg.size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	Vector3 src_min = position;
	Vector3 src_max = position + size;
	Vector3 dst_min = in_aabb_arg.position;
	Vector3 dst_max = in_aabb_arg.position + in_aabb_arg.size;

	return (
			(src_min.x <= dst_min.x) &&
			(src_max.x >= dst_max.x) &&
			(src_min.y <= dst_min.y) &&
			(src_max.y >= dst_max.y) &&
			(src_min.z <= dst_min.z) &&
			(src_max.z >= dst_max.z));
}

Vector3 AABB::get_support(const Vector3 &in_direction) const {
	Vector3 support = position;
	if (in_direction.x > 0.0f) {
		support.x += size.x;
	}
	if (in_direction.y > 0.0f) {
		support.y += size.y;
	}
	if (in_direction.z > 0.0f) {
		support.z += size.z;
	}
	return support;
}

Vector3 AABB::get_endpoint(int in_point) const {
	switch (in_point) {
		case 0:
			return Vector3(position.x, position.y, position.z);
		case 1:
			return Vector3(position.x, position.y, position.z + size.z);
		case 2:
			return Vector3(position.x, position.y + size.y, position.z);
		case 3:
			return Vector3(position.x, position.y + size.y, position.z + size.z);
		case 4:
			return Vector3(position.x + size.x, position.y, position.z);
		case 5:
			return Vector3(position.x + size.x, position.y, position.z + size.z);
		case 6:
			return Vector3(position.x + size.x, position.y + size.y, position.z);
		case 7:
			return Vector3(position.x + size.x, position.y + size.y, position.z + size.z);
	}

	RETURN_VALUE_AFTER_ERROR(Vector3());
}

bool AABB::intersects_convex_shape(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count) const {
	Vector3 half_extents = size * 0.5f;
	Vector3 ofs = position + half_extents;

	for (int i = 0; i < in_plane_count; i++) {
		const Plane &p = in_planes[i];
		Vector3 point(
				(p.normal.x > 0) ? -half_extents.x : half_extents.x,
				(p.normal.y > 0) ? -half_extents.y : half_extents.y,
				(p.normal.z > 0) ? -half_extents.z : half_extents.z);
		point += ofs;
		if (p.is_point_over(point)) {
			return false;
		}
	}

	// Make sure all points in the shape aren't fully separated from the AABB on
	// each axis.
	int bad_point_counts_positive[3] = { 0 };
	int bad_point_counts_negative[3] = { 0 };

	for (int k = 0; k < 3; k++) {
		for (int i = 0; i < in_point_count; i++) {
			if (in_points_arg[i][k] > ofs[k] + half_extents[k]) {
				bad_point_counts_positive[k]++;
			}
			if (in_points_arg[i][k] < ofs[k] - half_extents[k]) {
				bad_point_counts_negative[k]++;
			}
		}

		if (bad_point_counts_negative[k] == in_point_count) {
			return false;
		}
		if (bad_point_counts_positive[k] == in_point_count) {
			return false;
		}
	}

	return true;
}

bool AABB::inside_convex_shape(const Plane *in_planes, int in_plane_count) const {
	Vector3 half_extents = size * 0.5f;
	Vector3 ofs = position + half_extents;

	for (int i = 0; i < in_plane_count; i++) {
		const Plane &p = in_planes[i];
		Vector3 point(
				(p.normal.x < 0) ? -half_extents.x : half_extents.x,
				(p.normal.y < 0) ? -half_extents.y : half_extents.y,
				(p.normal.z < 0) ? -half_extents.z : half_extents.z);
		point += ofs;
		if (p.is_point_over(point)) {
			return false;
		}
	}

	return true;
}

bool AABB::has_point(const Vector3 &in_point) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	if (in_point.x < position.x) {
		return false;
	}
	if (in_point.y < position.y) {
		return false;
	}
	if (in_point.z < position.z) {
		return false;
	}
	if (in_point.x > position.x + size.x) {
		return false;
	}
	if (in_point.y > position.y + size.y) {
		return false;
	}
	if (in_point.z > position.z + size.z) {
		return false;
	}

	return true;
}

inline void AABB::expand_to(const Vector3 &in_vector) {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	Vector3 begin = position;
	Vector3 end = position + size;

	if (in_vector.x < begin.x) {
		begin.x = in_vector.x;
	}
	if (in_vector.y < begin.y) {
		begin.y = in_vector.y;
	}
	if (in_vector.z < begin.z) {
		begin.z = in_vector.z;
	}

	if (in_vector.x > end.x) {
		end.x = in_vector.x;
	}
	if (in_vector.y > end.y) {
		end.y = in_vector.y;
	}
	if (in_vector.z > end.z) {
		end.z = in_vector.z;
	}

	position = begin;
	size = end - begin;
}

void AABB::project_range_in_plane(const Plane &in_plane, real_t &out_min, real_t &out_max_arg) const {
	Vector3 half_extents(size.x * 0.5f, size.y * 0.5f, size.z * 0.5f);
	Vector3 center(position.x + half_extents.x, position.y + half_extents.y, position.z + half_extents.z);

	real_t length = in_plane.normal.abs().dot(half_extents);
	real_t distance = in_plane.distance_to(center);
	out_min = distance - length;
	out_max_arg = distance + length;
}

inline real_t AABB::get_longest_axis_size() const {
	real_t max_size = size.x;

	if (size.y > max_size) {
		max_size = size.y;
	}

	if (size.z > max_size) {
		max_size = size.z;
	}

	return max_size;
}

inline real_t AABB::get_shortest_axis_size() const {
	real_t max_size = size.x;

	if (size.y < max_size) {
		max_size = size.y;
	}

	if (size.z < max_size) {
		max_size = size.z;
	}

	return max_size;
}

bool AABB::smits_intersect_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, real_t in_t0, real_t in_t1) const {
#ifdef MATH_CHECKS
	if (unlikely(size.x < 0 || size.y < 0 || size.z < 0)) {
		PRINT_ERROR("AABB size is negative, this is not supported. Use AABB.abs() to get an AABB with a positive size.");
	}
#endif
	real_t divx = 1.0f / in_dir_arg.x;
	real_t divy = 1.0f / in_dir_arg.y;
	real_t divz = 1.0f / in_dir_arg.z;

	Vector3 upbound = position + size;
	real_t tmin, tmax, tymin, tymax, tzmin, tzmax;
	if (in_dir_arg.x >= 0) {
		tmin = (position.x - in_from.x) * divx;
		tmax = (upbound.x - in_from.x) * divx;
	} else {
		tmin = (upbound.x - in_from.x) * divx;
		tmax = (position.x - in_from.x) * divx;
	}
	if (in_dir_arg.y >= 0) {
		tymin = (position.y - in_from.y) * divy;
		tymax = (upbound.y - in_from.y) * divy;
	} else {
		tymin = (upbound.y - in_from.y) * divy;
		tymax = (position.y - in_from.y) * divy;
	}
	if ((tmin > tymax) || (tymin > tmax)) {
		return false;
	}
	if (tymin > tmin) {
		tmin = tymin;
	}
	if (tymax < tmax) {
		tmax = tymax;
	}
	if (in_dir_arg.z >= 0) {
		tzmin = (position.z - in_from.z) * divz;
		tzmax = (upbound.z - in_from.z) * divz;
	} else {
		tzmin = (upbound.z - in_from.z) * divz;
		tzmax = (position.z - in_from.z) * divz;
	}
	if ((tmin > tzmax) || (tzmin > tmax)) {
		return false;
	}
	if (tzmin > tmin) {
		tmin = tzmin;
	}
	if (tzmax < tmax) {
		tmax = tzmax;
	}
	return ((tmin < in_t1) && (tmax > in_t0));
}

void AABB::grow_by(real_t in_amount) {
	position.x -= in_amount;
	position.y -= in_amount;
	position.z -= in_amount;
	size.x += 2.0f * in_amount;
	size.y += 2.0f * in_amount;
	size.z += 2.0f * in_amount;
}

void AABB::quantize(real_t in_unit) {
	size += position;

	position.x -= Math::fposmodp(position.x, in_unit);
	position.y -= Math::fposmodp(position.y, in_unit);
	position.z -= Math::fposmodp(position.z, in_unit);

	size.x -= Math::fposmodp(size.x, in_unit);
	size.y -= Math::fposmodp(size.y, in_unit);
	size.z -= Math::fposmodp(size.z, in_unit);

	size.x += in_unit;
	size.y += in_unit;
	size.z += in_unit;

	size -= position;
}

AABB AABB::quantized(real_t in_unit) const {
	AABB ret = *this;
	ret.quantize(in_unit);
	return ret;
}

template <>
struct is_zero_constructible<AABB> : std::true_type {};
