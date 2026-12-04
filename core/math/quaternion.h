/**************************************************************************/
/*  quaternion.h                                                          */

#pragma once

#include "core/math/math_funcs.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"

struct [[nodiscard]] Quaternion {
	real_t x = 0.0f;
	real_t y = 0.0f;
	real_t z = 0.0f;
	real_t w = 1.0f;

	constexpr real_t &operator[](int in_idx_arg) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Quaternion, x) == 0 * sizeof(real_t));
		static_assert(offsetof(Quaternion, y) == 1 * sizeof(real_t));
		static_assert(offsetof(Quaternion, z) == 2 * sizeof(real_t));
		static_assert(offsetof(Quaternion, w) == 3 * sizeof(real_t));
		static_assert(sizeof(Quaternion) == 4 * sizeof(real_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_idx_arg < 4);
		return (&x)[in_idx_arg];
	}
	constexpr const real_t &operator[](int in_idx_arg) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_idx_arg < 4);
		return (&x)[in_idx_arg];
	}

	_FORCE_INLINE_ real_t length_squared() const;
	bool is_equal_approx(const Quaternion &in_quaternion) const;
	bool is_same(const Quaternion &in_quaternion) const;
	bool is_finite() const;
	real_t length() const;
	void normalize();
	Quaternion normalized() const;
	bool is_normalized() const;
	Quaternion inverse() const;
	Quaternion log() const;
	Quaternion exp() const;
	_FORCE_INLINE_ real_t dot(const Quaternion &in_q) const;
	real_t angle_to(const Quaternion &in_to) const;

	Vector3 get_euler(EulerOrder in_order_arg = EulerOrder::YXZ) const;
	static Quaternion from_euler(const Vector3 &in_euler);

	Quaternion get_nearest_log(const Quaternion &in_ln_neighbor) const;
	Quaternion slerp(const Quaternion &in_to, real_t in_weight) const;
	Quaternion slerpni(const Quaternion &in_to, real_t in_weight) const;
	Quaternion spherical_cubic_interpolate(const Quaternion &in_b_arg, const Quaternion &in_pre_a, const Quaternion &in_post_b, real_t in_weight) const;
	Quaternion spherical_cubic_interpolate_in_time(const Quaternion &in_b_arg, const Quaternion &in_pre_a, const Quaternion &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const;

	Vector3 get_axis() const;
	real_t get_angle() const;

	_FORCE_INLINE_ void get_axis_angle(Vector3 &out_axis, real_t &out_angle) const {
		out_angle = 2 * Math::acos(w);
		real_t r = ((real_t)1) / Math::sqrt(1 - w * w);
		out_axis.x = x * r;
		out_axis.y = y * r;
		out_axis.z = z * r;
	}

	constexpr void operator*=(const Quaternion &in_q);
	constexpr Quaternion operator*(const Quaternion &in_q) const;

	_FORCE_INLINE_ Vector3 xform(const Vector3 &in_v_arg) const {
#ifdef MATH_CHECKS
		RETURN_VALUE_IF_MSG(!is_normalized(), in_v_arg, "The quaternion " + operator String() + " must be normalized.");
#endif
		Vector3 u(x, y, z);
		Vector3 uv = u.cross(in_v_arg);
		return in_v_arg + ((uv * w) + u.cross(uv)) * ((real_t)2);
	}

	_FORCE_INLINE_ Vector3 xform_inv(const Vector3 &in_v_arg) const {
		return inverse().xform(in_v_arg);
	}

	constexpr void operator+=(const Quaternion &in_q);
	constexpr void operator-=(const Quaternion &in_q);
	constexpr void operator*=(real_t in_s);
	constexpr void operator/=(real_t in_s);
	constexpr Quaternion operator+(const Quaternion &in_q2) const;
	constexpr Quaternion operator-(const Quaternion &in_q2) const;
	constexpr Quaternion operator-() const;
	constexpr Quaternion operator*(real_t in_s) const;
	constexpr Quaternion operator/(real_t in_s) const;

	constexpr bool operator==(const Quaternion &in_quaternion) const;
	constexpr bool operator!=(const Quaternion &in_quaternion) const;

	explicit operator String() const;

	constexpr Quaternion() = default;

	constexpr Quaternion(real_t in_x_arg, real_t in_y_arg, real_t in_z, real_t in_w) :
			x(in_x_arg), y(in_y_arg), z(in_z), w(in_w) {}

	Quaternion(const Vector3 &in_axis, real_t in_angle);

	Quaternion(const Vector3 &in_v0, const Vector3 &in_v1) { // Shortest arc.
#ifdef MATH_CHECKS
		RETURN_IF_MSG(in_v0.is_zero_approx() || in_v1.is_zero_approx(), "The vectors must not be zero.");
#endif
#ifdef REAL_T_IS_DOUBLE
		constexpr real_t ALMOST_ONE = 0.999999999999999;
#else
		constexpr real_t ALMOST_ONE = 0.99999975f;
#endif
		Vector3 n0 = in_v0.normalized();
		Vector3 n1 = in_v1.normalized();
		real_t d = n0.dot(n1);
		if (Math::abs(d) > ALMOST_ONE) {
			if (d >= 0) {
				return; // Vectors are same.
			}
			Vector3 axis = n0.get_any_perpendicular();
			x = axis.x;
			y = axis.y;
			z = axis.z;
			w = 0;
		} else {
			Vector3 c = n0.cross(n1);
			real_t s = Math::sqrt((1.0f + d) * 2.0f);
			real_t rs = 1.0f / s;

			x = c.x * rs;
			y = c.y * rs;
			z = c.z * rs;
			w = s * 0.5f;
		}
		normalize();
	}
};

real_t Quaternion::dot(const Quaternion &in_q) const {
	return x * in_q.x + y * in_q.y + z * in_q.z + w * in_q.w;
}

real_t Quaternion::length_squared() const {
	return dot(*this);
}

constexpr void Quaternion::operator+=(const Quaternion &in_q) {
	x += in_q.x;
	y += in_q.y;
	z += in_q.z;
	w += in_q.w;
}

constexpr void Quaternion::operator-=(const Quaternion &in_q) {
	x -= in_q.x;
	y -= in_q.y;
	z -= in_q.z;
	w -= in_q.w;
}

constexpr void Quaternion::operator*=(real_t in_s) {
	x *= in_s;
	y *= in_s;
	z *= in_s;
	w *= in_s;
}

constexpr void Quaternion::operator/=(real_t in_s) {
	*this *= (1 / in_s);
}

constexpr Quaternion Quaternion::operator+(const Quaternion &in_q2) const {
	const Quaternion &q1 = *this;
	return Quaternion(q1.x + in_q2.x, q1.y + in_q2.y, q1.z + in_q2.z, q1.w + in_q2.w);
}

constexpr Quaternion Quaternion::operator-(const Quaternion &in_q2) const {
	const Quaternion &q1 = *this;
	return Quaternion(q1.x - in_q2.x, q1.y - in_q2.y, q1.z - in_q2.z, q1.w - in_q2.w);
}

constexpr Quaternion Quaternion::operator-() const {
	const Quaternion &q2 = *this;
	return Quaternion(-q2.x, -q2.y, -q2.z, -q2.w);
}

constexpr Quaternion Quaternion::operator*(real_t in_s) const {
	return Quaternion(x * in_s, y * in_s, z * in_s, w * in_s);
}

constexpr Quaternion Quaternion::operator/(real_t in_s) const {
	return *this * (1 / in_s);
}

constexpr bool Quaternion::operator==(const Quaternion &in_quaternion) const {
	return x == in_quaternion.x && y == in_quaternion.y && z == in_quaternion.z && w == in_quaternion.w;
}

constexpr bool Quaternion::operator!=(const Quaternion &in_quaternion) const {
	return x != in_quaternion.x || y != in_quaternion.y || z != in_quaternion.z || w != in_quaternion.w;
}

constexpr void Quaternion::operator*=(const Quaternion &in_q) {
	real_t xx = w * in_q.x + x * in_q.w + y * in_q.z - z * in_q.y;
	real_t yy = w * in_q.y + y * in_q.w + z * in_q.x - x * in_q.z;
	real_t zz = w * in_q.z + z * in_q.w + x * in_q.y - y * in_q.x;
	w = w * in_q.w - x * in_q.x - y * in_q.y - z * in_q.z;
	x = xx;
	y = yy;
	z = zz;
}

constexpr Quaternion Quaternion::operator*(const Quaternion &in_q) const {
	Quaternion r = *this;
	r *= in_q;
	return r;
}

constexpr Quaternion operator*(real_t in_real, const Quaternion &in_quaternion) {
	return in_quaternion * in_real;
}
