/**************************************************************************/
/*  vector2i.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

class String;
struct Vector2;

struct [[nodiscard]] Vector2i {
	static const Vector2i LEFT;
	static const Vector2i RIGHT;
	static const Vector2i UP;
	static const Vector2i DOWN;

	static constexpr int AXIS_COUNT = 2;

	enum Axis {
		AXIS_X,
		AXIS_Y,
	};

	union {
		int32_t x = 0;
		int32_t width;
	};
	union {
		int32_t y = 0;
		int32_t height;
	};

	constexpr int32_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector2i, x) == 0 * sizeof(int32_t));
		static_assert(offsetof(Vector2i, width) == 0 * sizeof(int32_t));
		static_assert(offsetof(Vector2i, y) == 1 * sizeof(int32_t));
		static_assert(offsetof(Vector2i, height) == 1 * sizeof(int32_t));
		static_assert(sizeof(Vector2i) == 2 * sizeof(int32_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 2);
		return (&x)[in_axis];
	}
	constexpr const int32_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 2);
		return (&x)[in_axis];
	}

	_FORCE_INLINE_ Vector2i::Axis min_axis_index() const {
		return x < y ? Vector2i::AXIS_X : Vector2i::AXIS_Y;
	}

	_FORCE_INLINE_ Vector2i::Axis max_axis_index() const {
		return x < y ? Vector2i::AXIS_Y : Vector2i::AXIS_X;
	}

	Vector2i min(const Vector2i &in_vector2i) const {
		return Vector2i(MIN(x, in_vector2i.x), MIN(y, in_vector2i.y));
	}

	Vector2i mini(int32_t in_scalar) const {
		return Vector2i(MIN(x, in_scalar), MIN(y, in_scalar));
	}

	Vector2i max(const Vector2i &in_vector2i) const {
		return Vector2i(MAX(x, in_vector2i.x), MAX(y, in_vector2i.y));
	}

	Vector2i maxi(int32_t in_scalar) const {
		return Vector2i(MAX(x, in_scalar), MAX(y, in_scalar));
	}

	double distance_to(const Vector2i &in_to) const {
		return (in_to - *this).length();
	}

	int64_t distance_squared_to(const Vector2i &in_to) const {
		return (in_to - *this).length_squared();
	}

	constexpr Vector2i operator+(const Vector2i &in_v_arg) const;
	constexpr void operator+=(const Vector2i &in_v_arg);
	constexpr Vector2i operator-(const Vector2i &in_v_arg) const;
	constexpr void operator-=(const Vector2i &in_v_arg);
	constexpr Vector2i operator*(const Vector2i &in_v1) const;

	constexpr Vector2i operator*(int32_t in_rvalue) const;
	constexpr void operator*=(int32_t in_rvalue);

	constexpr Vector2i operator/(const Vector2i &in_v1) const;
	constexpr Vector2i operator/(int32_t in_rvalue) const;
	constexpr void operator/=(int32_t in_rvalue);

	constexpr Vector2i operator%(const Vector2i &in_v1) const;
	constexpr Vector2i operator%(int32_t in_rvalue) const;
	constexpr void operator%=(int32_t in_rvalue);

	constexpr Vector2i operator-() const;
	constexpr bool operator<(const Vector2i &in_vec2) const { return (x == in_vec2.x) ? (y < in_vec2.y) : (x < in_vec2.x); }
	constexpr bool operator>(const Vector2i &in_vec2) const { return (x == in_vec2.x) ? (y > in_vec2.y) : (x > in_vec2.x); }

	constexpr bool operator<=(const Vector2i &in_vec2) const { return x == in_vec2.x ? (y <= in_vec2.y) : (x < in_vec2.x); }
	constexpr bool operator>=(const Vector2i &in_vec2) const { return x == in_vec2.x ? (y >= in_vec2.y) : (x > in_vec2.x); }

	constexpr bool operator==(const Vector2i &in_vec2) const;
	constexpr bool operator!=(const Vector2i &in_vec2) const;

	int64_t length_squared() const;
	double length() const;

	real_t aspect() const { return width / (real_t)height; }
	Vector2i sign() const { return Vector2i(SIGN(x), SIGN(y)); }
	Vector2i abs() const { return Vector2i(Math::abs(x), Math::abs(y)); }
	Vector2i clamp(const Vector2i &in_min, const Vector2i &in_max) const;
	Vector2i clampi(int32_t in_min, int32_t in_max) const;
	Vector2i snapped(const Vector2i &in_step_arg) const;
	Vector2i snappedi(int32_t in_step_arg) const;

	explicit operator String() const;
	operator Vector2() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_32(uint32_t(x));
		h = hash_murmur3_one_32(uint32_t(y), h);
		return hash_fmix32(h);
	}

	constexpr Vector2i() = default;
	constexpr Vector2i(int32_t in_x_arg, int32_t in_y_arg) :
			x(in_x_arg), y(in_y_arg) {}
};

inline constexpr Vector2i Vector2i::LEFT = { -1, 0 };
inline constexpr Vector2i Vector2i::RIGHT = { 1, 0 };
inline constexpr Vector2i Vector2i::UP = { 0, -1 };
inline constexpr Vector2i Vector2i::DOWN = { 0, 1 };

constexpr Vector2i Vector2i::operator+(const Vector2i &in_v_arg) const {
	return Vector2i(x + in_v_arg.x, y + in_v_arg.y);
}

constexpr void Vector2i::operator+=(const Vector2i &in_v_arg) {
	x += in_v_arg.x;
	y += in_v_arg.y;
}

constexpr Vector2i Vector2i::operator-(const Vector2i &in_v_arg) const {
	return Vector2i(x - in_v_arg.x, y - in_v_arg.y);
}

constexpr void Vector2i::operator-=(const Vector2i &in_v_arg) {
	x -= in_v_arg.x;
	y -= in_v_arg.y;
}

constexpr Vector2i Vector2i::operator*(const Vector2i &in_v1) const {
	return Vector2i(x * in_v1.x, y * in_v1.y);
}

constexpr Vector2i Vector2i::operator*(int32_t in_rvalue) const {
	return Vector2i(x * in_rvalue, y * in_rvalue);
}

constexpr void Vector2i::operator*=(int32_t in_rvalue) {
	x *= in_rvalue;
	y *= in_rvalue;
}

constexpr Vector2i Vector2i::operator/(const Vector2i &in_v1) const {
	return Vector2i(Math::division_no_overflow(x, in_v1.x), Math::division_no_overflow(y, in_v1.y));
}

constexpr Vector2i Vector2i::operator/(int32_t in_rvalue) const {
	return Vector2i(Math::division_no_overflow(x, in_rvalue), Math::division_no_overflow(y, in_rvalue));
}

constexpr void Vector2i::operator/=(int32_t in_rvalue) {
	x = Math::division_no_overflow(x, in_rvalue);
	y = Math::division_no_overflow(y, in_rvalue);
}

constexpr Vector2i Vector2i::operator%(const Vector2i &in_v1) const {
	return Vector2i(Math::modulo_no_overflow(x, in_v1.x), Math::modulo_no_overflow(y, in_v1.y));
}

constexpr Vector2i Vector2i::operator%(int32_t in_rvalue) const {
	return Vector2i(Math::modulo_no_overflow(x, in_rvalue), Math::modulo_no_overflow(y, in_rvalue));
}

constexpr void Vector2i::operator%=(int32_t in_rvalue) {
	x = Math::modulo_no_overflow(x, in_rvalue);
	y = Math::modulo_no_overflow(y, in_rvalue);
}

constexpr Vector2i Vector2i::operator-() const {
	return Vector2i(-x, -y);
}

constexpr bool Vector2i::operator==(const Vector2i &in_vec2) const {
	return x == in_vec2.x && y == in_vec2.y;
}

constexpr bool Vector2i::operator!=(const Vector2i &in_vec2) const {
	return x != in_vec2.x || y != in_vec2.y;
}

// Multiplication operators required to workaround issues with LLVM using implicit conversion.

constexpr Vector2i operator*(int32_t in_scalar, const Vector2i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector2i operator*(int64_t in_scalar, const Vector2i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector2i operator*(float in_scalar, const Vector2i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector2i operator*(double in_scalar, const Vector2i &in_vector) {
	return in_vector * in_scalar;
}

typedef Vector2i Size2i;
typedef Vector2i Point2i;

template <>
struct is_zero_constructible<Vector2i> : std::true_type {};
