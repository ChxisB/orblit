/**************************************************************************/
/*  plane.h                                                               */

#pragma once

#include "core/math/vector3.h"

class Variant;

struct [[nodiscard]] Plane {
	static const Plane PLANE_YZ;
	static const Plane PLANE_XZ;
	static const Plane PLANE_XY;

	Vector3 normal;
	real_t d = 0;

	void set_normal(const Vector3 &in_normal);
	_FORCE_INLINE_ Vector3 get_normal() const { return normal; }

	void zero() {
		normal.zero();
		d = 0;
	}

	void normalize();
	Plane normalized() const;

	/* Plane-Point operations */

	_FORCE_INLINE_ Vector3 get_center() const { return normal * d; }
	Vector3 get_any_perpendicular_normal() const;

	_FORCE_INLINE_ bool is_point_over(const Vector3 &in_point) const; ///< Point is over plane
	_FORCE_INLINE_ real_t distance_to(const Vector3 &in_point) const;
	_FORCE_INLINE_ bool has_point(const Vector3 &in_point, real_t in_tolerance = CMP_EPSILON) const;

	/* intersections */

	bool intersect_3(const Plane &in_plane1, const Plane &in_plane2, Vector3 *out_result = nullptr) const;
	bool intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, Vector3 *in_intersection) const;
	bool intersects_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 *in_intersection) const;

	// For Variant bindings.
	Variant intersect_3_bind(const Plane &in_plane1, const Plane &in_plane2) const;
	Variant intersects_ray_bind(const Vector3 &in_from, const Vector3 &in_dir_arg) const;
	Variant intersects_segment_bind(const Vector3 &in_begin, const Vector3 &in_end_arg) const;

	_FORCE_INLINE_ Vector3 project(const Vector3 &in_point) const {
		return in_point - normal * distance_to(in_point);
	}

	/* misc */

	constexpr Plane operator-() const { return Plane(-normal, -d); }
	bool is_equal_approx(const Plane &in_plane) const;
	bool is_same(const Plane &in_plane) const;
	bool is_equal_approx_any_side(const Plane &in_plane) const;
	bool is_finite() const;

	constexpr bool operator==(const Plane &in_plane) const;
	constexpr bool operator!=(const Plane &in_plane) const;
	explicit operator String() const;

	Plane() = default;
	constexpr Plane(real_t in_a_arg, real_t in_b_arg, real_t in_c, real_t in_d) :
			normal(in_a_arg, in_b_arg, in_c),
			d(in_d) {}

	constexpr Plane(const Vector3 &in_normal, real_t in_d = 0.0);
	_FORCE_INLINE_ Plane(const Vector3 &in_normal, const Vector3 &in_point);
	_FORCE_INLINE_ Plane(const Vector3 &in_point1, const Vector3 &in_point2, const Vector3 &in_point3, ClockDirection in_dir_arg = CLOCKWISE);
};

inline constexpr Plane Plane::PLANE_YZ = { 1, 0, 0, 0 };
inline constexpr Plane Plane::PLANE_XZ = { 0, 1, 0, 0 };
inline constexpr Plane Plane::PLANE_XY = { 0, 0, 1, 0 };

bool Plane::is_point_over(const Vector3 &in_point) const {
	return (normal.dot(in_point) > d);
}

real_t Plane::distance_to(const Vector3 &in_point) const {
	return (normal.dot(in_point) - d);
}

bool Plane::has_point(const Vector3 &in_point, real_t in_tolerance) const {
	real_t dist = normal.dot(in_point) - d;
	dist = Math::abs(dist);
	return (dist <= in_tolerance);
}

constexpr Plane::Plane(const Vector3 &in_normal, real_t in_d) :
		normal(in_normal),
		d(in_d) {
}

Plane::Plane(const Vector3 &in_normal, const Vector3 &in_point) :
		normal(in_normal),
		d(in_normal.dot(in_point)) {
}

Plane::Plane(const Vector3 &in_point1, const Vector3 &in_point2, const Vector3 &in_point3, ClockDirection in_dir_arg) {
	if (in_dir_arg == CLOCKWISE) {
		normal = (in_point1 - in_point3).cross(in_point1 - in_point2);
	} else {
		normal = (in_point1 - in_point2).cross(in_point1 - in_point3);
	}

	normal.normalize();
	d = normal.dot(in_point1);
}

constexpr bool Plane::operator==(const Plane &in_plane) const {
	return normal == in_plane.normal && d == in_plane.d;
}

constexpr bool Plane::operator!=(const Plane &in_plane) const {
	return normal != in_plane.normal || d != in_plane.d;
}

template <>
struct is_zero_constructible<Plane> : std::true_type {};
