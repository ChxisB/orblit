/**************************************************************************/
/*  vector2.cpp                                                           */

#include "vector2.h"

#include "core/math/vector2i.h"
#include "core/string/ustring.h"

real_t Vector2::angle() const {
	return Math::atan2(y, x);
}

Vector2 Vector2::from_angle(real_t in_angle) {
	return Vector2(Math::cos(in_angle), Math::sin(in_angle));
}

real_t Vector2::length() const {
	return Math::sqrt(x * x + y * y);
}

real_t Vector2::length_squared() const {
	return x * x + y * y;
}

void Vector2::normalize() {
	if (!is_finite()) {
#ifdef MATH_CHECKS
		PRINT_WARNING("Vector2 cannot be normalized, the elements must be finite. Making (0, 0) as a fallback.");
#endif // MATH_CHECKS
		zero();
		return;
	}

	real_t l = length_squared();
	if (l == 0) {
		zero();
	} else {
		l = Math::sqrt(l);
		x /= l;
		y /= l;
	}
}

Vector2 Vector2::normalized() const {
	Vector2 v = *this;
	v.normalize();
	return v;
}

bool Vector2::is_normalized() const {
	// use length_squared() instead of length() to avoid sqrt(), makes it more stringent.
	return Math::is_equal_approx(length_squared(), 1, (real_t)UNIT_EPSILON);
}

real_t Vector2::distance_to(const Vector2 &in_vector2) const {
	return Math::sqrt((x - in_vector2.x) * (x - in_vector2.x) + (y - in_vector2.y) * (y - in_vector2.y));
}

real_t Vector2::distance_squared_to(const Vector2 &in_vector2) const {
	return (x - in_vector2.x) * (x - in_vector2.x) + (y - in_vector2.y) * (y - in_vector2.y);
}

real_t Vector2::angle_to(const Vector2 &in_vector2) const {
	return Math::atan2(cross(in_vector2), dot(in_vector2));
}

real_t Vector2::angle_to_point(const Vector2 &in_vector2) const {
	return (in_vector2 - *this).angle();
}

real_t Vector2::dot(const Vector2 &in_other) const {
	return x * in_other.x + y * in_other.y;
}

real_t Vector2::cross(const Vector2 &in_other) const {
	return x * in_other.y - y * in_other.x;
}

Vector2 Vector2::sign() const {
	return Vector2(SIGN(x), SIGN(y));
}

Vector2 Vector2::floor() const {
	return Vector2(Math::floor(x), Math::floor(y));
}

Vector2 Vector2::ceil() const {
	return Vector2(Math::ceil(x), Math::ceil(y));
}

Vector2 Vector2::round() const {
	return Vector2(Math::round(x), Math::round(y));
}

Vector2 Vector2::rotated(real_t in_by) const {
	real_t sine = Math::sin(in_by);
	real_t cosi = Math::cos(in_by);
	return Vector2(
			x * cosi - y * sine,
			x * sine + y * cosi);
}

Vector2 Vector2::posmod(real_t in_mod) const {
	return Vector2(Math::fposmod(x, in_mod), Math::fposmod(y, in_mod));
}

Vector2 Vector2::posmodv(const Vector2 &in_modv) const {
	return Vector2(Math::fposmod(x, in_modv.x), Math::fposmod(y, in_modv.y));
}

Vector2 Vector2::project(const Vector2 &in_to) const {
	return in_to * (dot(in_to) / in_to.length_squared());
}

Vector2 Vector2::clamp(const Vector2 &in_min, const Vector2 &in_max) const {
	return Vector2(
			CLAMP(x, in_min.x, in_max.x),
			CLAMP(y, in_min.y, in_max.y));
}

Vector2 Vector2::clampf(real_t in_min, real_t in_max) const {
	return Vector2(
			CLAMP(x, in_min, in_max),
			CLAMP(y, in_min, in_max));
}

Vector2 Vector2::snapped(const Vector2 &in_step_arg) const {
	return Vector2(
			Math::snapped(x, in_step_arg.x),
			Math::snapped(y, in_step_arg.y));
}

Vector2 Vector2::snappedf(real_t in_step_arg) const {
	return Vector2(
			Math::snapped(x, in_step_arg),
			Math::snapped(y, in_step_arg));
}

Vector2 Vector2::limit_length(real_t in_len_arg) const {
	const real_t l = length();
	Vector2 v = *this;
	if (l > 0 && in_len_arg < l) {
		v /= l;
		v *= in_len_arg;
	}

	return v;
}

Vector2 Vector2::move_toward(const Vector2 &in_to, real_t in_delta_arg) const {
	Vector2 v = *this;
	Vector2 vd = in_to - v;
	real_t len = vd.length();
	return len <= in_delta_arg || len < (real_t)CMP_EPSILON ? in_to : v + vd / len * in_delta_arg;
}

// slide returns the component of the vector along the given plane, specified by its normal vector.
Vector2 Vector2::slide(const Vector2 &in_normal) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_normal.is_normalized(), Vector2(), "The normal Vector2 " + in_normal.operator String() + "must be normalized.");
#endif
	return *this - in_normal * dot(in_normal);
}

Vector2 Vector2::bounce(const Vector2 &in_normal) const {
	return -reflect(in_normal);
}

Vector2 Vector2::reflect(const Vector2 &in_normal) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_normal.is_normalized(), Vector2(), "The normal Vector2 " + in_normal.operator String() + "must be normalized.");
#endif
	return 2.0f * in_normal * dot(in_normal) - *this;
}

bool Vector2::is_equal_approx(const Vector2 &in_v_arg) const {
	return Math::is_equal_approx(x, in_v_arg.x) && Math::is_equal_approx(y, in_v_arg.y);
}

bool Vector2::is_same(const Vector2 &in_v_arg) const {
	return Math::is_same(x, in_v_arg.x) && Math::is_same(y, in_v_arg.y);
}

bool Vector2::is_zero_approx() const {
	return Math::is_zero_approx(x) && Math::is_zero_approx(y);
}

bool Vector2::is_finite() const {
	return Math::is_finite(x) && Math::is_finite(y);
}

Vector2::operator String() const {
	return "(" + String::num_real(x, true) + ", " + String::num_real(y, true) + ")";
}

Vector2::operator Vector2i() const {
	return Vector2i(x, y);
}
