/**************************************************************************/
/*  vector4.h                                                             */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/math_defs.h"
#include "core/typedefs.h"

class String;
struct Vector4i;

struct [[nodiscard]] Vector4 {
	static constexpr int AXIS_COUNT = 4;

	enum Axis {
		AXIS_X,
		AXIS_Y,
		AXIS_Z,
		AXIS_W,
	};

	real_t x = 0.0f;
	real_t y = 0.0f;
	real_t z = 0.0f;
	real_t w = 0.0f;

	constexpr real_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector4, x) == 0 * sizeof(real_t));
		static_assert(offsetof(Vector4, y) == 1 * sizeof(real_t));
		static_assert(offsetof(Vector4, z) == 2 * sizeof(real_t));
		static_assert(offsetof(Vector4, w) == 3 * sizeof(real_t));
		static_assert(sizeof(Vector4) == 4 * sizeof(real_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return (&x)[in_axis];
	}
	constexpr const real_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return (&x)[in_axis];
	}

	Vector4::Axis min_axis_index() const;
	Vector4::Axis max_axis_index() const;

	Vector4 min(const Vector4 &in_vector4) const {
		return Vector4(MIN(x, in_vector4.x), MIN(y, in_vector4.y), MIN(z, in_vector4.z), MIN(w, in_vector4.w));
	}

	Vector4 minf(real_t in_scalar) const {
		return Vector4(MIN(x, in_scalar), MIN(y, in_scalar), MIN(z, in_scalar), MIN(w, in_scalar));
	}

	Vector4 max(const Vector4 &in_vector4) const {
		return Vector4(MAX(x, in_vector4.x), MAX(y, in_vector4.y), MAX(z, in_vector4.z), MAX(w, in_vector4.w));
	}

	Vector4 maxf(real_t in_scalar) const {
		return Vector4(MAX(x, in_scalar), MAX(y, in_scalar), MAX(z, in_scalar), MAX(w, in_scalar));
	}

	_FORCE_INLINE_ real_t length_squared() const;
	bool is_equal_approx(const Vector4 &in_vec4) const;
	bool is_zero_approx() const;
	bool is_same(const Vector4 &in_vec4) const;
	bool is_finite() const;
	real_t length() const;
	void normalize();
	Vector4 normalized() const;
	bool is_normalized() const;

	void zero() { x = y = z = w = 0; }

	real_t distance_to(const Vector4 &in_to) const;
	real_t distance_squared_to(const Vector4 &in_to) const;
	Vector4 direction_to(const Vector4 &in_to) const;

	Vector4 abs() const;
	Vector4 sign() const;
	Vector4 floor() const;
	Vector4 ceil() const;
	Vector4 round() const;
	Vector4 lerp(const Vector4 &in_to, real_t in_weight) const;
	Vector4 cubic_interpolate(const Vector4 &in_b_arg, const Vector4 &in_pre_a, const Vector4 &in_post_b, real_t in_weight) const;
	Vector4 cubic_interpolate_in_time(const Vector4 &in_b_arg, const Vector4 &in_pre_a, const Vector4 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const;

	Vector4 posmod(real_t in_mod) const;
	Vector4 posmodv(const Vector4 &in_modv) const;
	void snap(const Vector4 &in_step_arg);
	void snapf(real_t in_step_arg);
	Vector4 snapped(const Vector4 &in_step_arg) const;
	Vector4 snappedf(real_t in_step_arg) const;
	Vector4 clamp(const Vector4 &in_min, const Vector4 &in_max) const;
	Vector4 clampf(real_t in_min, real_t in_max) const;

	Vector4 inverse() const;
	_FORCE_INLINE_ real_t dot(const Vector4 &in_vec4) const;

	constexpr void operator+=(const Vector4 &in_vec4);
	constexpr void operator-=(const Vector4 &in_vec4);
	constexpr void operator*=(const Vector4 &in_vec4);
	constexpr void operator/=(const Vector4 &in_vec4);
	constexpr void operator*=(real_t in_s);
	constexpr void operator/=(real_t in_s);
	constexpr Vector4 operator+(const Vector4 &in_vec4) const;
	constexpr Vector4 operator-(const Vector4 &in_vec4) const;
	constexpr Vector4 operator*(const Vector4 &in_vec4) const;
	constexpr Vector4 operator/(const Vector4 &in_vec4) const;
	constexpr Vector4 operator-() const;
	constexpr Vector4 operator*(real_t in_s) const;
	constexpr Vector4 operator/(real_t in_s) const;

	constexpr bool operator==(const Vector4 &in_vec4) const;
	constexpr bool operator!=(const Vector4 &in_vec4) const;
	constexpr bool operator>(const Vector4 &in_vec4) const;
	constexpr bool operator<(const Vector4 &in_vec4) const;
	constexpr bool operator>=(const Vector4 &in_vec4) const;
	constexpr bool operator<=(const Vector4 &in_vec4) const;

	explicit operator String() const;
	operator Vector4i() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_real(x);
		h = hash_murmur3_one_real(y, h);
		h = hash_murmur3_one_real(z, h);
		h = hash_murmur3_one_real(w, h);
		return hash_fmix32(h);
	}

	constexpr Vector4() = default;
	constexpr Vector4(real_t in_x_arg, real_t in_y_arg, real_t in_z, real_t in_w) :
			x(in_x_arg), y(in_y_arg), z(in_z), w(in_w) {}
};

real_t Vector4::dot(const Vector4 &in_vec4) const {
	return x * in_vec4.x + y * in_vec4.y + z * in_vec4.z + w * in_vec4.w;
}

real_t Vector4::length_squared() const {
	return dot(*this);
}

constexpr void Vector4::operator+=(const Vector4 &in_vec4) {
	x += in_vec4.x;
	y += in_vec4.y;
	z += in_vec4.z;
	w += in_vec4.w;
}

constexpr void Vector4::operator-=(const Vector4 &in_vec4) {
	x -= in_vec4.x;
	y -= in_vec4.y;
	z -= in_vec4.z;
	w -= in_vec4.w;
}

constexpr void Vector4::operator*=(const Vector4 &in_vec4) {
	x *= in_vec4.x;
	y *= in_vec4.y;
	z *= in_vec4.z;
	w *= in_vec4.w;
}

constexpr void Vector4::operator/=(const Vector4 &in_vec4) {
	x /= in_vec4.x;
	y /= in_vec4.y;
	z /= in_vec4.z;
	w /= in_vec4.w;
}
constexpr void Vector4::operator*=(real_t in_s) {
	x *= in_s;
	y *= in_s;
	z *= in_s;
	w *= in_s;
}

constexpr void Vector4::operator/=(real_t in_s) {
	x /= in_s;
	y /= in_s;
	z /= in_s;
	w /= in_s;
}

constexpr Vector4 Vector4::operator+(const Vector4 &in_vec4) const {
	return Vector4(x + in_vec4.x, y + in_vec4.y, z + in_vec4.z, w + in_vec4.w);
}

constexpr Vector4 Vector4::operator-(const Vector4 &in_vec4) const {
	return Vector4(x - in_vec4.x, y - in_vec4.y, z - in_vec4.z, w - in_vec4.w);
}

constexpr Vector4 Vector4::operator*(const Vector4 &in_vec4) const {
	return Vector4(x * in_vec4.x, y * in_vec4.y, z * in_vec4.z, w * in_vec4.w);
}

constexpr Vector4 Vector4::operator/(const Vector4 &in_vec4) const {
	return Vector4(x / in_vec4.x, y / in_vec4.y, z / in_vec4.z, w / in_vec4.w);
}

constexpr Vector4 Vector4::operator-() const {
	return Vector4(-x, -y, -z, -w);
}

constexpr Vector4 Vector4::operator*(real_t in_s) const {
	return Vector4(x * in_s, y * in_s, z * in_s, w * in_s);
}

constexpr Vector4 Vector4::operator/(real_t in_s) const {
	return Vector4(x / in_s, y / in_s, z / in_s, w / in_s);
}

constexpr bool Vector4::operator==(const Vector4 &in_vec4) const {
	return x == in_vec4.x && y == in_vec4.y && z == in_vec4.z && w == in_vec4.w;
}

constexpr bool Vector4::operator!=(const Vector4 &in_vec4) const {
	return x != in_vec4.x || y != in_vec4.y || z != in_vec4.z || w != in_vec4.w;
}

constexpr bool Vector4::operator<(const Vector4 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w < in_v_arg.w;
			}
			return z < in_v_arg.z;
		}
		return y < in_v_arg.y;
	}
	return x < in_v_arg.x;
}

constexpr bool Vector4::operator>(const Vector4 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w > in_v_arg.w;
			}
			return z > in_v_arg.z;
		}
		return y > in_v_arg.y;
	}
	return x > in_v_arg.x;
}

constexpr bool Vector4::operator<=(const Vector4 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w <= in_v_arg.w;
			}
			return z < in_v_arg.z;
		}
		return y < in_v_arg.y;
	}
	return x < in_v_arg.x;
}

constexpr bool Vector4::operator>=(const Vector4 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w >= in_v_arg.w;
			}
			return z > in_v_arg.z;
		}
		return y > in_v_arg.y;
	}
	return x > in_v_arg.x;
}

constexpr Vector4 operator*(float in_scalar, const Vector4 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector4 operator*(double in_scalar, const Vector4 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector4 operator*(int32_t in_scalar, const Vector4 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector4 operator*(int64_t in_scalar, const Vector4 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

template <>
struct is_zero_constructible<Vector4> : std::true_type {};
