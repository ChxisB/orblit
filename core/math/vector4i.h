/**************************************************************************/
/*  vector4i.h                                                            */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"

class String;
struct Vector4;

struct [[nodiscard]] Vector4i {
	static constexpr int AXIS_COUNT = 4;

	enum Axis {
		AXIS_X,
		AXIS_Y,
		AXIS_Z,
		AXIS_W,
	};

	int32_t x = 0;
	int32_t y = 0;
	int32_t z = 0;
	int32_t w = 0;

	constexpr int32_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector4i, x) == 0 * sizeof(int32_t));
		static_assert(offsetof(Vector4i, y) == 1 * sizeof(int32_t));
		static_assert(offsetof(Vector4i, z) == 2 * sizeof(int32_t));
		static_assert(offsetof(Vector4i, w) == 3 * sizeof(int32_t));
		static_assert(sizeof(Vector4i) == 4 * sizeof(int32_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return (&x)[in_axis];
	}
	constexpr const int32_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return (&x)[in_axis];
	}

	Vector4i::Axis min_axis_index() const;
	Vector4i::Axis max_axis_index() const;

	Vector4i min(const Vector4i &in_vector4i) const {
		return Vector4i(MIN(x, in_vector4i.x), MIN(y, in_vector4i.y), MIN(z, in_vector4i.z), MIN(w, in_vector4i.w));
	}

	Vector4i mini(int32_t in_scalar) const {
		return Vector4i(MIN(x, in_scalar), MIN(y, in_scalar), MIN(z, in_scalar), MIN(w, in_scalar));
	}

	Vector4i max(const Vector4i &in_vector4i) const {
		return Vector4i(MAX(x, in_vector4i.x), MAX(y, in_vector4i.y), MAX(z, in_vector4i.z), MAX(w, in_vector4i.w));
	}

	Vector4i maxi(int32_t in_scalar) const {
		return Vector4i(MAX(x, in_scalar), MAX(y, in_scalar), MAX(z, in_scalar), MAX(w, in_scalar));
	}

	_FORCE_INLINE_ int64_t length_squared() const;
	_FORCE_INLINE_ double length() const;

	_FORCE_INLINE_ void zero();

	_FORCE_INLINE_ double distance_to(const Vector4i &in_to) const;
	_FORCE_INLINE_ int64_t distance_squared_to(const Vector4i &in_to) const;

	_FORCE_INLINE_ Vector4i abs() const;
	_FORCE_INLINE_ Vector4i sign() const;
	Vector4i clamp(const Vector4i &in_min, const Vector4i &in_max) const;
	Vector4i clampi(int32_t in_min, int32_t in_max) const;
	Vector4i snapped(const Vector4i &in_step_arg) const;
	Vector4i snappedi(int32_t in_step_arg) const;

	/* Operators */

	constexpr Vector4i &operator+=(const Vector4i &in_v_arg);
	constexpr Vector4i operator+(const Vector4i &in_v_arg) const;
	constexpr Vector4i &operator-=(const Vector4i &in_v_arg);
	constexpr Vector4i operator-(const Vector4i &in_v_arg) const;
	constexpr Vector4i &operator*=(const Vector4i &in_v_arg);
	constexpr Vector4i operator*(const Vector4i &in_v_arg) const;
	constexpr Vector4i &operator/=(const Vector4i &in_v_arg);
	constexpr Vector4i operator/(const Vector4i &in_v_arg) const;
	constexpr Vector4i &operator%=(const Vector4i &in_v_arg);
	constexpr Vector4i operator%(const Vector4i &in_v_arg) const;

	constexpr Vector4i &operator*=(int32_t in_scalar);
	constexpr Vector4i operator*(int32_t in_scalar) const;
	constexpr Vector4i &operator/=(int32_t in_scalar);
	constexpr Vector4i operator/(int32_t in_scalar) const;
	constexpr Vector4i &operator%=(int32_t in_scalar);
	constexpr Vector4i operator%(int32_t in_scalar) const;

	constexpr Vector4i operator-() const;

	constexpr bool operator==(const Vector4i &in_v_arg) const;
	constexpr bool operator!=(const Vector4i &in_v_arg) const;
	constexpr bool operator<(const Vector4i &in_v_arg) const;
	constexpr bool operator<=(const Vector4i &in_v_arg) const;
	constexpr bool operator>(const Vector4i &in_v_arg) const;
	constexpr bool operator>=(const Vector4i &in_v_arg) const;

	explicit operator String() const;
	operator Vector4() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_32(uint32_t(x));
		h = hash_murmur3_one_32(uint32_t(y), h);
		h = hash_murmur3_one_32(uint32_t(z), h);
		h = hash_murmur3_one_32(uint32_t(w), h);
		return hash_fmix32(h);
	}

	constexpr Vector4i() = default;
	constexpr Vector4i(int32_t in_x_arg, int32_t in_y_arg, int32_t in_z, int32_t in_w) :
			x(in_x_arg), y(in_y_arg), z(in_z), w(in_w) {}
};

int64_t Vector4i::length_squared() const {
	return x * (int64_t)x + y * (int64_t)y + z * (int64_t)z + w * (int64_t)w;
}

double Vector4i::length() const {
	return Math::sqrt((double)length_squared());
}

double Vector4i::distance_to(const Vector4i &in_to) const {
	return (in_to - *this).length();
}

int64_t Vector4i::distance_squared_to(const Vector4i &in_to) const {
	return (in_to - *this).length_squared();
}

Vector4i Vector4i::abs() const {
	return Vector4i(Math::abs(x), Math::abs(y), Math::abs(z), Math::abs(w));
}

Vector4i Vector4i::sign() const {
	return Vector4i(SIGN(x), SIGN(y), SIGN(z), SIGN(w));
}

/* Operators */

constexpr Vector4i &Vector4i::operator+=(const Vector4i &in_v_arg) {
	x += in_v_arg.x;
	y += in_v_arg.y;
	z += in_v_arg.z;
	w += in_v_arg.w;
	return *this;
}

constexpr Vector4i Vector4i::operator+(const Vector4i &in_v_arg) const {
	return Vector4i(x + in_v_arg.x, y + in_v_arg.y, z + in_v_arg.z, w + in_v_arg.w);
}

constexpr Vector4i &Vector4i::operator-=(const Vector4i &in_v_arg) {
	x -= in_v_arg.x;
	y -= in_v_arg.y;
	z -= in_v_arg.z;
	w -= in_v_arg.w;
	return *this;
}

constexpr Vector4i Vector4i::operator-(const Vector4i &in_v_arg) const {
	return Vector4i(x - in_v_arg.x, y - in_v_arg.y, z - in_v_arg.z, w - in_v_arg.w);
}

constexpr Vector4i &Vector4i::operator*=(const Vector4i &in_v_arg) {
	x *= in_v_arg.x;
	y *= in_v_arg.y;
	z *= in_v_arg.z;
	w *= in_v_arg.w;
	return *this;
}

constexpr Vector4i Vector4i::operator*(const Vector4i &in_v_arg) const {
	return Vector4i(x * in_v_arg.x, y * in_v_arg.y, z * in_v_arg.z, w * in_v_arg.w);
}

constexpr Vector4i &Vector4i::operator/=(const Vector4i &in_v_arg) {
	x = Math::division_no_overflow(x, in_v_arg.x);
	y = Math::division_no_overflow(y, in_v_arg.y);
	z = Math::division_no_overflow(z, in_v_arg.z);
	w = Math::division_no_overflow(w, in_v_arg.w);
	return *this;
}

constexpr Vector4i Vector4i::operator/(const Vector4i &in_v_arg) const {
	return Vector4i(Math::division_no_overflow(x, in_v_arg.x), Math::division_no_overflow(y, in_v_arg.y), Math::division_no_overflow(z, in_v_arg.z), Math::division_no_overflow(w, in_v_arg.w));
}

constexpr Vector4i &Vector4i::operator%=(const Vector4i &in_v_arg) {
	x = Math::modulo_no_overflow(x, in_v_arg.x);
	y = Math::modulo_no_overflow(y, in_v_arg.y);
	z = Math::modulo_no_overflow(z, in_v_arg.z);
	w = Math::modulo_no_overflow(w, in_v_arg.w);
	return *this;
}

constexpr Vector4i Vector4i::operator%(const Vector4i &in_v_arg) const {
	return Vector4i(Math::modulo_no_overflow(x, in_v_arg.x), Math::modulo_no_overflow(y, in_v_arg.y), Math::modulo_no_overflow(z, in_v_arg.z), Math::modulo_no_overflow(w, in_v_arg.w));
}

constexpr Vector4i &Vector4i::operator*=(int32_t in_scalar) {
	x *= in_scalar;
	y *= in_scalar;
	z *= in_scalar;
	w *= in_scalar;
	return *this;
}

constexpr Vector4i Vector4i::operator*(int32_t in_scalar) const {
	return Vector4i(x * in_scalar, y * in_scalar, z * in_scalar, w * in_scalar);
}

// Multiplication operators required to workaround issues with LLVM using implicit conversion.

constexpr Vector4i operator*(int32_t in_scalar, const Vector4i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector4i operator*(int64_t in_scalar, const Vector4i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector4i operator*(float in_scalar, const Vector4i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector4i operator*(double in_scalar, const Vector4i &in_vector) {
	return in_vector * in_scalar;
}

constexpr Vector4i &Vector4i::operator/=(int32_t in_scalar) {
	x = Math::division_no_overflow(x, in_scalar);
	y = Math::division_no_overflow(y, in_scalar);
	z = Math::division_no_overflow(z, in_scalar);
	w = Math::division_no_overflow(w, in_scalar);
	return *this;
}

constexpr Vector4i Vector4i::operator/(int32_t in_scalar) const {
	return Vector4i(Math::division_no_overflow(x, in_scalar), Math::division_no_overflow(y, in_scalar), Math::division_no_overflow(z, in_scalar), Math::division_no_overflow(w, in_scalar));
}

constexpr Vector4i &Vector4i::operator%=(int32_t in_scalar) {
	x = Math::modulo_no_overflow(x, in_scalar);
	y = Math::modulo_no_overflow(y, in_scalar);
	z = Math::modulo_no_overflow(z, in_scalar);
	w = Math::modulo_no_overflow(w, in_scalar);
	return *this;
}

constexpr Vector4i Vector4i::operator%(int32_t in_scalar) const {
	return Vector4i(Math::modulo_no_overflow(x, in_scalar), Math::modulo_no_overflow(y, in_scalar), Math::modulo_no_overflow(z, in_scalar), Math::modulo_no_overflow(w, in_scalar));
}

constexpr Vector4i Vector4i::operator-() const {
	return Vector4i(-x, -y, -z, -w);
}

constexpr bool Vector4i::operator==(const Vector4i &in_v_arg) const {
	return (x == in_v_arg.x && y == in_v_arg.y && z == in_v_arg.z && w == in_v_arg.w);
}

constexpr bool Vector4i::operator!=(const Vector4i &in_v_arg) const {
	return (x != in_v_arg.x || y != in_v_arg.y || z != in_v_arg.z || w != in_v_arg.w);
}

constexpr bool Vector4i::operator<(const Vector4i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w < in_v_arg.w;
			} else {
				return z < in_v_arg.z;
			}
		} else {
			return y < in_v_arg.y;
		}
	} else {
		return x < in_v_arg.x;
	}
}

constexpr bool Vector4i::operator>(const Vector4i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w > in_v_arg.w;
			} else {
				return z > in_v_arg.z;
			}
		} else {
			return y > in_v_arg.y;
		}
	} else {
		return x > in_v_arg.x;
	}
}

constexpr bool Vector4i::operator<=(const Vector4i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w <= in_v_arg.w;
			} else {
				return z < in_v_arg.z;
			}
		} else {
			return y < in_v_arg.y;
		}
	} else {
		return x < in_v_arg.x;
	}
}

constexpr bool Vector4i::operator>=(const Vector4i &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			if (z == in_v_arg.z) {
				return w >= in_v_arg.w;
			} else {
				return z > in_v_arg.z;
			}
		} else {
			return y > in_v_arg.y;
		}
	} else {
		return x > in_v_arg.x;
	}
}

void Vector4i::zero() {
	x = y = z = w = 0;
}

template <>
struct is_zero_constructible<Vector4i> : std::true_type {};
