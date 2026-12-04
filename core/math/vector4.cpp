/**************************************************************************/
/*  vector4.cpp                                                           */

#include "vector4.h"

#include "core/math/math_funcs.h"
#include "core/math/vector4i.h"
#include "core/string/ustring.h"

Vector4::Axis Vector4::min_axis_index() const {
	uint32_t min_index = 0;
	real_t min_value = x;
	for (uint32_t i = 1; i < 4; i++) {
		if (operator[](i) <= min_value) {
			min_index = i;
			min_value = operator[](i);
		}
	}
	return Vector4::Axis(min_index);
}

Vector4::Axis Vector4::max_axis_index() const {
	uint32_t max_index = 0;
	real_t max_value = x;
	for (uint32_t i = 1; i < 4; i++) {
		if (operator[](i) > max_value) {
			max_index = i;
			max_value = operator[](i);
		}
	}
	return Vector4::Axis(max_index);
}

bool Vector4::is_equal_approx(const Vector4 &in_vec4) const {
	return Math::is_equal_approx(x, in_vec4.x) && Math::is_equal_approx(y, in_vec4.y) && Math::is_equal_approx(z, in_vec4.z) && Math::is_equal_approx(w, in_vec4.w);
}

bool Vector4::is_same(const Vector4 &in_vec4) const {
	return Math::is_same(x, in_vec4.x) && Math::is_same(y, in_vec4.y) && Math::is_same(z, in_vec4.z) && Math::is_same(w, in_vec4.w);
}

bool Vector4::is_zero_approx() const {
	return Math::is_zero_approx(x) && Math::is_zero_approx(y) && Math::is_zero_approx(z) && Math::is_zero_approx(w);
}

bool Vector4::is_finite() const {
	return Math::is_finite(x) && Math::is_finite(y) && Math::is_finite(z) && Math::is_finite(w);
}

real_t Vector4::length() const {
	return Math::sqrt(length_squared());
}

void Vector4::normalize() {
	if (!is_finite()) {
#ifdef MATH_CHECKS
		PRINT_WARNING("Vector4 cannot be normalized, the elements must be finite. Making (0, 0, 0, 0) as a fallback.");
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
		z /= l;
		w /= l;
	}
}

Vector4 Vector4::normalized() const {
	Vector4 v = *this;
	v.normalize();
	return v;
}

bool Vector4::is_normalized() const {
	return Math::is_equal_approx(length_squared(), (real_t)1, (real_t)UNIT_EPSILON);
}

real_t Vector4::distance_to(const Vector4 &in_to) const {
	return (in_to - *this).length();
}

real_t Vector4::distance_squared_to(const Vector4 &in_to) const {
	return (in_to - *this).length_squared();
}

Vector4 Vector4::direction_to(const Vector4 &in_to) const {
	Vector4 ret(in_to.x - x, in_to.y - y, in_to.z - z, in_to.w - w);
	ret.normalize();
	return ret;
}

Vector4 Vector4::abs() const {
	return Vector4(Math::abs(x), Math::abs(y), Math::abs(z), Math::abs(w));
}

Vector4 Vector4::sign() const {
	return Vector4(SIGN(x), SIGN(y), SIGN(z), SIGN(w));
}

Vector4 Vector4::floor() const {
	return Vector4(Math::floor(x), Math::floor(y), Math::floor(z), Math::floor(w));
}

Vector4 Vector4::ceil() const {
	return Vector4(Math::ceil(x), Math::ceil(y), Math::ceil(z), Math::ceil(w));
}

Vector4 Vector4::round() const {
	return Vector4(Math::round(x), Math::round(y), Math::round(z), Math::round(w));
}

Vector4 Vector4::lerp(const Vector4 &in_to, real_t in_weight) const {
	Vector4 res = *this;
	res.x = Math::lerp(res.x, in_to.x, in_weight);
	res.y = Math::lerp(res.y, in_to.y, in_weight);
	res.z = Math::lerp(res.z, in_to.z, in_weight);
	res.w = Math::lerp(res.w, in_to.w, in_weight);
	return res;
}

Vector4 Vector4::cubic_interpolate(const Vector4 &in_b_arg, const Vector4 &in_pre_a, const Vector4 &in_post_b, real_t in_weight) const {
	Vector4 res = *this;
	res.x = Math::cubic_interpolate(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight);
	res.y = Math::cubic_interpolate(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight);
	res.z = Math::cubic_interpolate(res.z, in_b_arg.z, in_pre_a.z, in_post_b.z, in_weight);
	res.w = Math::cubic_interpolate(res.w, in_b_arg.w, in_pre_a.w, in_post_b.w, in_weight);
	return res;
}

Vector4 Vector4::cubic_interpolate_in_time(const Vector4 &in_b_arg, const Vector4 &in_pre_a, const Vector4 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const {
	Vector4 res = *this;
	res.x = Math::cubic_interpolate_in_time(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.y = Math::cubic_interpolate_in_time(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.z = Math::cubic_interpolate_in_time(res.z, in_b_arg.z, in_pre_a.z, in_post_b.z, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.w = Math::cubic_interpolate_in_time(res.w, in_b_arg.w, in_pre_a.w, in_post_b.w, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	return res;
}

Vector4 Vector4::posmod(real_t in_mod) const {
	return Vector4(Math::fposmod(x, in_mod), Math::fposmod(y, in_mod), Math::fposmod(z, in_mod), Math::fposmod(w, in_mod));
}

Vector4 Vector4::posmodv(const Vector4 &in_modv) const {
	return Vector4(Math::fposmod(x, in_modv.x), Math::fposmod(y, in_modv.y), Math::fposmod(z, in_modv.z), Math::fposmod(w, in_modv.w));
}

void Vector4::snap(const Vector4 &in_step_arg) {
	x = Math::snapped(x, in_step_arg.x);
	y = Math::snapped(y, in_step_arg.y);
	z = Math::snapped(z, in_step_arg.z);
	w = Math::snapped(w, in_step_arg.w);
}

void Vector4::snapf(real_t in_step_arg) {
	x = Math::snapped(x, in_step_arg);
	y = Math::snapped(y, in_step_arg);
	z = Math::snapped(z, in_step_arg);
	w = Math::snapped(w, in_step_arg);
}

Vector4 Vector4::snapped(const Vector4 &in_step_arg) const {
	Vector4 v = *this;
	v.snap(in_step_arg);
	return v;
}

Vector4 Vector4::snappedf(real_t in_step_arg) const {
	Vector4 v = *this;
	v.snapf(in_step_arg);
	return v;
}

Vector4 Vector4::inverse() const {
	return Vector4(1.0f / x, 1.0f / y, 1.0f / z, 1.0f / w);
}

Vector4 Vector4::clamp(const Vector4 &in_min, const Vector4 &in_max) const {
	return Vector4(
			CLAMP(x, in_min.x, in_max.x),
			CLAMP(y, in_min.y, in_max.y),
			CLAMP(z, in_min.z, in_max.z),
			CLAMP(w, in_min.w, in_max.w));
}

Vector4 Vector4::clampf(real_t in_min, real_t in_max) const {
	return Vector4(
			CLAMP(x, in_min, in_max),
			CLAMP(y, in_min, in_max),
			CLAMP(z, in_min, in_max),
			CLAMP(w, in_min, in_max));
}

Vector4::operator String() const {
	return "(" + String::num_real(x, true) + ", " + String::num_real(y, true) + ", " + String::num_real(z, true) + ", " + String::num_real(w, true) + ")";
}

static_assert(sizeof(Vector4) == 4 * sizeof(real_t));

Vector4::operator Vector4i() const {
	return Vector4i(x, y, z, w);
}
