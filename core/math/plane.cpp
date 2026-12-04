/**************************************************************************/
/*  plane.cpp                                                             */

#include "plane.h"

#include "core/math/math_funcs.h"
#include "core/variant/variant.h"

void Plane::set_normal(const Vector3 &in_normal) {
	normal = in_normal;
}

void Plane::normalize() {
#ifdef MATH_CHECKS
	if (!is_finite()) {
		PRINT_WARNING("Plane cannot be normalized, the distance and the normal should be finite.");
	}
#endif // MATH_CHECKS

	real_t l = normal.length();
	if (l == 0) {
		zero();
		return;
	}
	normal /= l;
	d /= l;
}

Plane Plane::normalized() const {
	Plane p = *this;
	p.normalize();
	return p;
}

Vector3 Plane::get_any_perpendicular_normal() const {
	static const Vector3 p1 = Vector3(1, 0, 0);
	static const Vector3 p2 = Vector3(0, 1, 0);
	Vector3 p;

	if (Math::abs(normal.dot(p1)) > 0.99f) { // if too similar to p1
		p = p2; // use p2
	} else {
		p = p1; // use p1
	}

	p -= normal * normal.dot(p);
	p.normalize();

	return p;
}

/* intersections */

bool Plane::intersect_3(const Plane &in_plane1, const Plane &in_plane2, Vector3 *out_result) const {
	const Plane &in_plane0 = *this;
	Vector3 normal0 = in_plane0.normal;
	Vector3 normal1 = in_plane1.normal;
	Vector3 normal2 = in_plane2.normal;

	real_t denom = vec3_cross(normal0, normal1).dot(normal2);

	if (Math::is_zero_approx(denom)) {
		return false;
	}

	if (out_result) {
		*out_result = ((vec3_cross(normal1, normal2) * in_plane0.d) +
							  (vec3_cross(normal2, normal0) * in_plane1.d) +
							  (vec3_cross(normal0, normal1) * in_plane2.d)) /
				denom;
	}

	return true;
}

bool Plane::intersects_ray(const Vector3 &in_from, const Vector3 &in_dir_arg, Vector3 *in_intersection) const {
	Vector3 segment = in_dir_arg;
	real_t den = normal.dot(segment);

	if (Math::is_zero_approx(den)) {
		return false;
	}

	real_t dist = (normal.dot(in_from) - d) / den;

	if (dist > (real_t)CMP_EPSILON) { //this is a ray, before the emitting pos (in_from) doesn't exist

		return false;
	}

	dist = -dist;
	*in_intersection = in_from + segment * dist;

	return true;
}

bool Plane::intersects_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 *in_intersection) const {
	Vector3 segment = in_begin - in_end_arg;
	real_t den = normal.dot(segment);

	if (Math::is_zero_approx(den)) {
		return false;
	}

	real_t dist = (normal.dot(in_begin) - d) / den;

	if (dist < (real_t)-CMP_EPSILON || dist > (1.0f + (real_t)CMP_EPSILON)) {
		return false;
	}

	dist = -dist;
	*in_intersection = in_begin + segment * dist;

	return true;
}

Variant Plane::intersect_3_bind(const Plane &in_plane1, const Plane &in_plane2) const {
	Vector3 inters;
	if (intersect_3(in_plane1, in_plane2, &inters)) {
		return inters;
	} else {
		return Variant();
	}
}

Variant Plane::intersects_ray_bind(const Vector3 &in_from, const Vector3 &in_dir_arg) const {
	Vector3 inters;
	if (intersects_ray(in_from, in_dir_arg, &inters)) {
		return inters;
	} else {
		return Variant();
	}
}

Variant Plane::intersects_segment_bind(const Vector3 &in_begin, const Vector3 &in_end_arg) const {
	Vector3 inters;
	if (intersects_segment(in_begin, in_end_arg, &inters)) {
		return inters;
	} else {
		return Variant();
	}
}

/* misc */

bool Plane::is_equal_approx_any_side(const Plane &in_plane) const {
	return (normal.is_equal_approx(in_plane.normal) && Math::is_equal_approx(d, in_plane.d)) || (normal.is_equal_approx(-in_plane.normal) && Math::is_equal_approx(d, -in_plane.d));
}

bool Plane::is_equal_approx(const Plane &in_plane) const {
	return normal.is_equal_approx(in_plane.normal) && Math::is_equal_approx(d, in_plane.d);
}

bool Plane::is_same(const Plane &in_plane) const {
	return normal.is_same(in_plane.normal) && Math::is_same(d, in_plane.d);
}

bool Plane::is_finite() const {
	return normal.is_finite() && Math::is_finite(d);
}

Plane::operator String() const {
	return "[N: " + normal.operator String() + ", D: " + String::num_real(d, false) + "]";
}
