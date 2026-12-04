/**************************************************************************/
/*  vector3i.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

class String;
struct Vector3;

struct [[nodiscard]] Vector3i {
	static const Vector3i LEFT;
	static const Vector3i RIGHT;
	static const Vector3i UP;
	static const Vector3i DOWN;
	static const Vector3i FORWARD;
	static const Vector3i BACK;

	static constexpr int AXIS_COUNT = 3;

	enum Axis {
		AXIS_X,
		AXIS_Y,
		AXIS_Z,
	};

	int32_t x = 0;
	int32_t y = 0;
	int32_t z = 0;

	constexpr int32_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector3i, x) == 0 * sizeof(int32_t));
		static_assert(offsetof(Vector3i, y) == 1 * sizeof(int32_t));
		static_assert(offsetof(Vector3i, z) == 2 * sizeof(int32_t));
		static_assert(sizeof(Vector3i) == 3 * sizeof(int32_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 3);
		return (&x)[in_axis];
	}
	constexpr const int32_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 3);
		return (&x)[in_axis];
	}

	Vector3i::Axis min_axis_index() const;
	Vector3i::Axis max_axis_index() const;

	Vector3i min(const Vector3i &in_vector3i) const {
		return Vector3i(MIN(x, in_vector3i.x), MIN(y, in_vector3i.y), MIN(z, in_vector3i.z));
	}

	Vector3i mini(int32_t in_scalar) const {
		return Vector3i(MIN(x, in_scalar), MIN(y, in_scalar), MIN(z, in_scalar));
	}

	Vector3i max(const Vector3i &in_vector3i) const {
		return Vector3i(MAX(x, in_vector3i.x), MAX(y, in_vector3i.y), MAX(z, in_vector3i.z));
	}

	Vector3i maxi(int32_t in_scalar) const {
		return Vector3i(MAX(x, in_scalar), MAX(y, in_scalar), MAX(z, in_scalar));
	}

	_FORCE_INLINE_ int64_t length_squared() const;
	_FORCE_INLINE_ double length() const;

	_FORCE_INLINE_ void zero();

	_FORCE_INLINE_ Vector3i abs() const;
	_FORCE_INLINE_ Vector3i sign() const;
	Vector3i clamp(const Vector3i &in_min, const Vector3i &in_max) const;
	Vector3i clampi(int32_t in_min, int32_t in_max) const;
	Vector3i snapped(const Vector3i &in_step_arg) const;
	Vector3i snappedi(int32_t in_step_arg) const;

	_FORCE_INLINE_ double distance_to(const Vector3i &in_to) const;
	_FORCE_INLINE_ int64_t distance_squared_to(const Vector3i &in_to) const;

	/* Operators */

	constexpr Vector3i &operator+=(const Vector3i &in_v_arg);
	constexpr Vector3i operator+(const Vector3i &in_v_arg) const;
	constexpr Vector3i &operator-=(const Vector3i &in_v_arg);
	constexpr Vector3i operator-(const Vector3i &in_v_arg) const;
	constexpr Vector3i &operator*=(const Vector3i &in_v_arg);
	constexpr Vector3i operator*(const Vector3i &in_v_arg) const;
	constexpr Vector3i &operator/=(const Vector3i &in_v_arg);
	constexpr Vector3i operator/(const Vector3i &in_v_arg) const;
	constexpr Vector3i &operator%=(const Vector3i &in_v_arg);
	constexpr Vector3i operator%(const Vector3i &in_v_arg) const;

	constexpr Vector3i &operator*=(int32_t in_scalar);
	constexpr Vector3i operator*(int32_t in_scalar) const;
	constexpr Vector3i &operator/=(int32_t in_scalar);
	constexpr Vector3i operator/(int32_t in_scalar) const;
	constexpr Vector3i &operator%=(int32_t in_scalar);
	constexpr Vector3i operator%(int32_t in_scalar) const;

	constexpr Vector3i operator-() const;

	constexpr bool operator==(const Vector3i &in_v_arg) const;
	constexpr bool operator!=(const Vector3i &in_v_arg) const;
	constexpr bool operator<(const Vector3i &in_v_arg) const;
	constexpr bool operator<=(const Vector3i &in_v_arg) const;
	constexpr bool operator>(const Vector3i &in_v_arg) const;
	constexpr bool operator>=(const Vector3i &in_v_arg) const;

	explicit operator String() const;
	operator Vector3() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_32(uint32_t(x));
		h = hash_murmur3_one_32(uint32_t(y), h);
		h = hash_murmur3_one_32(uint32_t(z), h);
		return hash_fmix32(h);
	}

	constexpr Vector3i() = default;
	constexpr Vector3i(int32_t in_x_arg, int32_t in_y_arg, int32_t in_z) :
			x(in_x_arg), y(in_y_arg), z(in_z) {}
};

inline constexpr Vector3i Vector3i::LEFT = { -1, 0, 0 };
inline constexpr Vector3i Vector3i::RIGHT = { 1, 0, 0 };
inline constexpr Vector3i Vector3i::UP = { 0, 1, 0 };
inline constexpr Vector3i Vector3i::DOWN = { 0, -1, 0 };
inline constexpr Vector3i Vector3i::FORWARD = { 0, 0, -1 };
inline constexpr Vector3i Vector3i::BACK = { 0, 0, 1 };

int64_t Vector3i::length_squared() const {
	return x * (int64_t)x + y * (int64_t)y + z * (int64_t)z;
}

double Vector3i::length() const {
	return Math::sqrt((double)length_squared());
}

Vector3i Vector3i::abs() const {
	return Vector3i(Math::abs(x), Math::abs(y), Math::abs(z));
}

Vector3i Vector3i::sign() const {
	return Vector3i(SIGN(x), SIGN(y), SIGN(z));
}

double Vector3i::distance_to(const Vector3i &in_to) const {
	return (in_to - *this).length();
}

int64_t Vector3i::distance_squared_to(const Vector3i &in_to) const {
	return (in_to - *this).length_squared();
}

/* Operators */

constexpr Vector3i &Vector3i::operator+=(const Vector3i &in_v_arg) {
	x += in_v_arg.x;
	y += in_v_arg.y;
	z += in_v_arg.z;
	return *this;
}

constexpr Vector3i Vector3i::operator+(const Vector3i &in_v_arg) const {
	return Vector3i(x + in_v_arg.x, y + in_v_arg.y, z + in_v_arg.z);
}

constexpr Vector3i &Vector3i::operator-=(const Vector3i &in_v_arg) {
	x -= in_v_arg.x;
	y -= in_v_arg.y;
	z -= in_v_arg.z;
	return *this;
}

constexpr Vector3i Vector3i::operator-(const Vector3i &in_v_arg) const {
	return Vector3i(x - in_v_arg.x, y - in_v_arg.y, z - in_v_arg.z);
}

constexpr Vector3i &Vector3i::operator*=(const Vector3i &in_v_arg) {
	x *= in_v_arg.x;
	y *= in_v_arg.y;
	z *= in_v_arg.z;
	return *this;
}

constexpr Vector3i Vector3i::operator*(const Vector3i &in_v_arg) const {
	return Vector3i(x * in_v_arg.x, y * in_v_arg.y, z * in_v_arg.z);
}

constexpr Vector3i &Vector3i::operator/=(const Vector3i &in_v_arg) {
	x = Math::division_no_overflow(x, in_v_arg.x);
	y = Math::division_no_overflow(y, in_v_arg.y);
	z = Math::division_no_overflow(z, in_v_arg.z);
	return *this;
}

constexpr Vector3i Vector3i::operator/(const Vector3i &in_v_arg) const {
	return Vector3i(Math::division_no_overflow(x, in_v_arg.x), Math::division_no_overflow(y, in_v_arg.y), Math::division_no_overflow(z, in_v_arg.z));
}

constexpr Vector3i &Vector3i::operator%=(const Vector3i &in_v_arg) {
	x = Math::modulo_no_overflow(x, in_v_arg.x);
	y = Math::modulo_no_overflow(y, in_v_arg.y);
	z = Math::modulo_no_overflow(z, in_v_arg.z);
	return *this;
}

constexpr Vector3i Vector3i::operator%(const Vector3i &in_v_arg) const {
	return Vector3i(Math::modulo_no_overflow(x, in_v_arg.x), Math::modulo_no_overflow(y, in_v_arg.y), Math::modulo_no_overflow(z, in_v_arg.z));
}

constexpr Vector3i &Vector3i::operator*=(int32_t in_scalar) {
	x *= in_scalar;
	y *= in_scalar;
	z *= in_scalar;
	return *this;
}

constexpr Vector3i Vector3i::operator*(int32_t in_scalar) const {
	return Vector3i(x * in_scalar, y * in_scalar, z * in_scalar);
}

// Multiplication operators required to workaround issues with LLVM using implicit conversion.

constexpr Vector3i operator*(int32_t in_scalar, const Vector3i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector3i operator*(int64_t in_scalar, const Vector3i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector3i operator*(float in_scalar, const Vector3i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector3i operator*(double in_scalar, const Vector3i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector3i &Vector3i::operator/=(int32_t in_scalar) {
	x = Math::division_no_overflow(x, in_scalar);
	y = Math::division_no_overflow(y, in_scalar);
	z = Math::division_no_overflow(z, in_scalar);
	return *this;
}

constexpr Vector3i Vector3i::operator/(int32_t in_scalar) const {
	return Vector3i(Math::division_no_overflow(x, in_scalar), Math::division_no_overflow(y, in_scalar), Math::division_no_overflow(z, in_scalar));
}

constexpr Vector3i &Vector3i::operator%=(int32_t in_scalar) {
	x = Math::modulo_no_overflow(x, in_scalar);
	y = Math::modulo_no_overflow(y, in_scalar);
	z = Math::modulo_no_overflow(z, in_scalar);
	return *this;
}

constexpr Vector3i Vector3i::operator%(int32_t in_scalar) const {
	return Vector3i(Math::modulo_no_overflow(x, in_scalar), Math::modulo_no_overflow(y, in_scalar), Math::modulo_no_overflow(z, in_scalar));
}

constexpr Vector3i Vector3i::operator-() const {
	return Vector3i(-x, -y, -z);
}

constexpr bool Vector3i::operator==(const Vector3i &in_v_arg) const {
	return (x == in_v_arg.x && y == in_v_arg.y && z == in_v_arg.z);
}

constexpr bool Vector3i::operator!=(const Vector3i &in_v_arg) const {
	return (x != in_v_arg.x || y != in_v_arg.y || z != in_v_arg.z);
}

constexpr bool Vector3i::operator<(const Vector3i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z < in_v_arg.z;
		} else {
			return y < in_v_arg.y;
		}
	} else {
		return x < in_v_arg.x;
	}
}

constexpr bool Vector3i::operator>(const Vector3i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z > in_v_arg.z;
		} else {
			return y > in_v_arg.y;
		}
	} else {
		return x > in_v_arg.x;
	}
}

constexpr bool Vector3i::operator<=(const Vector3i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z <= in_v_arg.z;
		} else {
			return y < in_v_arg.y;
		}
	} else {
		return x < in_v_arg.x;
	}
}

constexpr bool Vector3i::operator>=(const Vector3i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z >= in_v_arg.z;
		} else {
			return y > in_v_arg.y;
		}
	} else {
		return x > in_v_arg.x;
	}
}

void Vector3i::zero() {
	x = y = z = 0;
}

template <>
struct is_zero_constructible<Vector3i> : std::true_type {};
