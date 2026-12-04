/**************************************************************************/
/*  vector2.h                                                             */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

class String;
struct Vector2i;

struct [[nodiscard]] Vector2 {
	static const Vector2 LEFT;
	static const Vector2 RIGHT;
	static const Vector2 UP;
	static const Vector2 DOWN;

	static constexpr int AXIS_COUNT = 2;

	enum Axis {
		AXIS_X,
		AXIS_Y,
	};

	union {
		real_t x = 0.0f;
		real_t width;
	};
	union {
		real_t y = 0.0f;
		real_t height;
	};

	constexpr real_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector2, x) == 0 * sizeof(real_t));
		static_assert(offsetof(Vector2, width) == 0 * sizeof(real_t));
		static_assert(offsetof(Vector2, y) == 1 * sizeof(real_t));
		static_assert(offsetof(Vector2, height) == 1 * sizeof(real_t));
		static_assert(sizeof(Vector2) == 2 * sizeof(real_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 2);
		return (&x)[in_axis];
	}
	constexpr const real_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 2);
		return (&x)[in_axis];
	}

	_FORCE_INLINE_ Vector2::Axis min_axis_index() const {
		return x < y ? Vector2::AXIS_X : Vector2::AXIS_Y;
	}

	_FORCE_INLINE_ Vector2::Axis max_axis_index() const {
		return x < y ? Vector2::AXIS_Y : Vector2::AXIS_X;
	}

	void normalize();
	Vector2 normalized() const;
	bool is_normalized() const;

	_FORCE_INLINE_ Vector2 inverse() const {
		return Vector2(1.0f / x, 1.0f / y);
	}

	real_t length() const;
	real_t length_squared() const;
	Vector2 limit_length(real_t in_len_arg = 1.0) const;

	void zero() { x = y = 0; }

	Vector2 min(const Vector2 &in_vector2) const {
		return Vector2(MIN(x, in_vector2.x), MIN(y, in_vector2.y));
	}

	Vector2 minf(real_t in_scalar) const {
		return Vector2(MIN(x, in_scalar), MIN(y, in_scalar));
	}

	Vector2 max(const Vector2 &in_vector2) const {
		return Vector2(MAX(x, in_vector2.x), MAX(y, in_vector2.y));
	}

	Vector2 maxf(real_t in_scalar) const {
		return Vector2(MAX(x, in_scalar), MAX(y, in_scalar));
	}

	real_t distance_to(const Vector2 &in_vector2) const;
	real_t distance_squared_to(const Vector2 &in_vector2) const;
	real_t angle_to(const Vector2 &in_vector2) const;
	real_t angle_to_point(const Vector2 &in_vector2) const;
	_FORCE_INLINE_ Vector2 direction_to(const Vector2 &in_to) const;

	real_t dot(const Vector2 &in_other) const;
	real_t cross(const Vector2 &in_other) const;
	Vector2 posmod(real_t in_mod) const;
	Vector2 posmodv(const Vector2 &in_modv) const;
	Vector2 project(const Vector2 &in_to) const;

	Vector2 plane_project(real_t in_d, const Vector2 &in_vec_arg) const;

	_FORCE_INLINE_ Vector2 lerp(const Vector2 &in_to, real_t in_weight) const;
	_FORCE_INLINE_ Vector2 slerp(const Vector2 &in_to, real_t in_weight) const;
	_FORCE_INLINE_ Vector2 cubic_interpolate(const Vector2 &in_b_arg, const Vector2 &in_pre_a, const Vector2 &in_post_b, real_t in_weight) const;
	_FORCE_INLINE_ Vector2 cubic_interpolate_in_time(const Vector2 &in_b_arg, const Vector2 &in_pre_a, const Vector2 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ Vector2 bezier_interpolate(const Vector2 &in_control_1, const Vector2 &in_control_2, const Vector2 &in_end_arg, real_t in_t) const;
	_FORCE_INLINE_ Vector2 bezier_derivative(const Vector2 &in_control_1, const Vector2 &in_control_2, const Vector2 &in_end_arg, real_t in_t) const;

	Vector2 move_toward(const Vector2 &in_to, real_t in_delta_arg) const;

	Vector2 slide(const Vector2 &in_normal) const;
	Vector2 bounce(const Vector2 &in_normal) const;
	Vector2 reflect(const Vector2 &in_normal) const;

	bool is_equal_approx(const Vector2 &in_v_arg) const;
	bool is_same(const Vector2 &in_v_arg) const;
	bool is_zero_approx() const;
	bool is_finite() const;

	constexpr Vector2 operator+(const Vector2 &in_v_arg) const;
	constexpr void operator+=(const Vector2 &in_v_arg);
	constexpr Vector2 operator-(const Vector2 &in_v_arg) const;
	constexpr void operator-=(const Vector2 &in_v_arg);
	constexpr Vector2 operator*(const Vector2 &in_v1) const;

	constexpr Vector2 operator*(real_t in_rvalue) const;
	constexpr void operator*=(real_t in_rvalue);
	constexpr void operator*=(const Vector2 &in_rvalue) { *this = *this * in_rvalue; }

	constexpr Vector2 operator/(const Vector2 &in_v1) const;

	constexpr Vector2 operator/(real_t in_rvalue) const;

	constexpr void operator/=(real_t in_rvalue);
	constexpr void operator/=(const Vector2 &in_rvalue) { *this = *this / in_rvalue; }

	constexpr Vector2 operator-() const;

	constexpr bool operator==(const Vector2 &in_vec2) const;
	constexpr bool operator!=(const Vector2 &in_vec2) const;

	constexpr bool operator<(const Vector2 &in_vec2) const { return x == in_vec2.x ? (y < in_vec2.y) : (x < in_vec2.x); }
	constexpr bool operator>(const Vector2 &in_vec2) const { return x == in_vec2.x ? (y > in_vec2.y) : (x > in_vec2.x); }
	constexpr bool operator<=(const Vector2 &in_vec2) const { return x == in_vec2.x ? (y <= in_vec2.y) : (x < in_vec2.x); }
	constexpr bool operator>=(const Vector2 &in_vec2) const { return x == in_vec2.x ? (y >= in_vec2.y) : (x > in_vec2.x); }

	real_t angle() const;
	static Vector2 from_angle(real_t in_angle);

	_FORCE_INLINE_ Vector2 abs() const {
		return Vector2(Math::abs(x), Math::abs(y));
	}

	Vector2 rotated(real_t in_by) const;
	Vector2 orthogonal() const {
		return Vector2(y, -x);
	}

	Vector2 sign() const;
	Vector2 floor() const;
	Vector2 ceil() const;
	Vector2 round() const;
	Vector2 snapped(const Vector2 &in_by) const;
	Vector2 snappedf(real_t in_by) const;
	Vector2 clamp(const Vector2 &in_min, const Vector2 &in_max) const;
	Vector2 clampf(real_t in_min, real_t in_max) const;
	real_t aspect() const { return width / height; }

	explicit operator String() const;
	operator Vector2i() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_real(x);
		h = hash_murmur3_one_real(y, h);
		return hash_fmix32(h);
	}

	constexpr Vector2() = default;
	constexpr Vector2(real_t in_x_arg, real_t in_y_arg) :
			x(in_x_arg), y(in_y_arg) {}
};

inline constexpr Vector2 Vector2::LEFT = { -1, 0 };
inline constexpr Vector2 Vector2::RIGHT = { 1, 0 };
inline constexpr Vector2 Vector2::UP = { 0, -1 };
inline constexpr Vector2 Vector2::DOWN = { 0, 1 };

_FORCE_INLINE_ Vector2 Vector2::plane_project(real_t in_d, const Vector2 &in_vec_arg) const {
	return in_vec_arg - *this * (dot(in_vec_arg) - in_d);
}

constexpr Vector2 Vector2::operator+(const Vector2 &in_v_arg) const {
	return Vector2(x + in_v_arg.x, y + in_v_arg.y);
}

constexpr void Vector2::operator+=(const Vector2 &in_v_arg) {
	x += in_v_arg.x;
	y += in_v_arg.y;
}

constexpr Vector2 Vector2::operator-(const Vector2 &in_v_arg) const {
	return Vector2(x - in_v_arg.x, y - in_v_arg.y);
}

constexpr void Vector2::operator-=(const Vector2 &in_v_arg) {
	x -= in_v_arg.x;
	y -= in_v_arg.y;
}

constexpr Vector2 Vector2::operator*(const Vector2 &in_v1) const {
	return Vector2(x * in_v1.x, y * in_v1.y);
}

constexpr Vector2 Vector2::operator*(real_t in_rvalue) const {
	return Vector2(x * in_rvalue, y * in_rvalue);
}

constexpr void Vector2::operator*=(real_t in_rvalue) {
	x *= in_rvalue;
	y *= in_rvalue;
}

constexpr Vector2 Vector2::operator/(const Vector2 &in_v1) const {
	return Vector2(x / in_v1.x, y / in_v1.y);
}

constexpr Vector2 Vector2::operator/(real_t in_rvalue) const {
	return Vector2(x / in_rvalue, y / in_rvalue);
}

constexpr void Vector2::operator/=(real_t in_rvalue) {
	x /= in_rvalue;
	y /= in_rvalue;
}

constexpr Vector2 Vector2::operator-() const {
	return Vector2(-x, -y);
}

constexpr bool Vector2::operator==(const Vector2 &in_vec2) const {
	return x == in_vec2.x && y == in_vec2.y;
}

constexpr bool Vector2::operator!=(const Vector2 &in_vec2) const {
	return x != in_vec2.x || y != in_vec2.y;
}

Vector2 Vector2::lerp(const Vector2 &in_to, real_t in_weight) const {
	Vector2 res = *this;
	res.x = Math::lerp(res.x, in_to.x, in_weight);
	res.y = Math::lerp(res.y, in_to.y, in_weight);
	return res;
}

Vector2 Vector2::slerp(const Vector2 &in_to, real_t in_weight) const {
	real_t start_length_sq = length_squared();
	real_t end_length_sq = in_to.length_squared();
	if (unlikely(start_length_sq == 0.0f || end_length_sq == 0.0f)) {
		// Zero length vectors have no angle, so the best we can do is either lerp or throw an error.
		return lerp(in_to, in_weight);
	}
	real_t start_length = Math::sqrt(start_length_sq);
	real_t result_length = Math::lerp(start_length, Math::sqrt(end_length_sq), in_weight);
	real_t angle = angle_to(in_to);
	return rotated(angle * in_weight) * (result_length / start_length);
}

Vector2 Vector2::cubic_interpolate(const Vector2 &in_b_arg, const Vector2 &in_pre_a, const Vector2 &in_post_b, real_t in_weight) const {
	Vector2 res = *this;
	res.x = Math::cubic_interpolate(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight);
	res.y = Math::cubic_interpolate(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight);
	return res;
}

Vector2 Vector2::cubic_interpolate_in_time(const Vector2 &in_b_arg, const Vector2 &in_pre_a, const Vector2 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const {
	Vector2 res = *this;
	res.x = Math::cubic_interpolate_in_time(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.y = Math::cubic_interpolate_in_time(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	return res;
}

Vector2 Vector2::bezier_interpolate(const Vector2 &in_control_1, const Vector2 &in_control_2, const Vector2 &in_end_arg, real_t in_t) const {
	Vector2 res = *this;
	res.x = Math::bezier_interpolate(res.x, in_control_1.x, in_control_2.x, in_end_arg.x, in_t);
	res.y = Math::bezier_interpolate(res.y, in_control_1.y, in_control_2.y, in_end_arg.y, in_t);
	return res;
}

Vector2 Vector2::bezier_derivative(const Vector2 &in_control_1, const Vector2 &in_control_2, const Vector2 &in_end_arg, real_t in_t) const {
	Vector2 res = *this;
	res.x = Math::bezier_derivative(res.x, in_control_1.x, in_control_2.x, in_end_arg.x, in_t);
	res.y = Math::bezier_derivative(res.y, in_control_1.y, in_control_2.y, in_end_arg.y, in_t);
	return res;
}

Vector2 Vector2::direction_to(const Vector2 &in_to) const {
	Vector2 ret(in_to.x - x, in_to.y - y);
	ret.normalize();
	return ret;
}

// Multiplication operators required to workaround issues with LLVM using implicit conversion
// to Vector2i instead for integers where it should not.

constexpr Vector2 operator*(float in_scalar, const Vector2 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector2 operator*(double in_scalar, const Vector2 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector2 operator*(int32_t in_scalar, const Vector2 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector2 operator*(int64_t in_scalar, const Vector2 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

typedef Vector2 Size2;
typedef Vector2 Point2;

template <>
struct is_zero_constructible<Vector2> : std::true_type {};
