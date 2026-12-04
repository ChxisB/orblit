/**************************************************************************/
/*  vector3.h                                                             */

#pragma once

#include "core/error/error_macros.h"
#include "core/math/math_funcs.h"
#include "core/string/ustring.h"

struct Basis;
struct Vector2;
struct Vector3i;

struct [[nodiscard]] Vector3 {
	static const Vector3 LEFT;
	static const Vector3 RIGHT;
	static const Vector3 UP;
	static const Vector3 DOWN;
	static const Vector3 FORWARD;
	static const Vector3 BACK;
	static const Vector3 MODEL_LEFT;
	static const Vector3 MODEL_RIGHT;
	static const Vector3 MODEL_TOP;
	static const Vector3 MODEL_BOTTOM;
	static const Vector3 MODEL_FRONT;
	static const Vector3 MODEL_REAR;

	static constexpr int AXIS_COUNT = 3;

	enum Axis {
		AXIS_X,
		AXIS_Y,
		AXIS_Z,
	};

	real_t x = 0.0f;
	real_t y = 0.0f;
	real_t z = 0.0f;

	constexpr real_t &operator[](int in_axis) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(Vector3, x) == 0 * sizeof(real_t));
		static_assert(offsetof(Vector3, y) == 1 * sizeof(real_t));
		static_assert(offsetof(Vector3, z) == 2 * sizeof(real_t));
		static_assert(sizeof(Vector3) == 3 * sizeof(real_t));

		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 3);
		return (&x)[in_axis];
	}
	constexpr const real_t &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 3);
		return (&x)[in_axis];
	}

	_FORCE_INLINE_ Vector3::Axis min_axis_index() const {
		return x < y ? (x < z ? Vector3::AXIS_X : Vector3::AXIS_Z) : (y < z ? Vector3::AXIS_Y : Vector3::AXIS_Z);
	}

	_FORCE_INLINE_ Vector3::Axis max_axis_index() const {
		return x < y ? (y < z ? Vector3::AXIS_Z : Vector3::AXIS_Y) : (x < z ? Vector3::AXIS_Z : Vector3::AXIS_X);
	}

	Vector3 min(const Vector3 &in_vector3) const {
		return Vector3(MIN(x, in_vector3.x), MIN(y, in_vector3.y), MIN(z, in_vector3.z));
	}

	Vector3 minf(real_t in_scalar) const {
		return Vector3(MIN(x, in_scalar), MIN(y, in_scalar), MIN(z, in_scalar));
	}

	Vector3 max(const Vector3 &in_vector3) const {
		return Vector3(MAX(x, in_vector3.x), MAX(y, in_vector3.y), MAX(z, in_vector3.z));
	}

	Vector3 maxf(real_t in_scalar) const {
		return Vector3(MAX(x, in_scalar), MAX(y, in_scalar), MAX(z, in_scalar));
	}

	Vector3 clamp(const Vector3 &in_min, const Vector3 &in_max) const {
		return Vector3(
				CLAMP(x, in_min.x, in_max.x),
				CLAMP(y, in_min.y, in_max.y),
				CLAMP(z, in_min.z, in_max.z));
	}

	Vector3 clampf(real_t in_min, real_t in_max) const {
		return Vector3(
				CLAMP(x, in_min, in_max),
				CLAMP(y, in_min, in_max),
				CLAMP(z, in_min, in_max));
	}

	_FORCE_INLINE_ real_t length() const;
	_FORCE_INLINE_ real_t length_squared() const;

	_FORCE_INLINE_ void normalize();
	_FORCE_INLINE_ Vector3 normalized() const;
	_FORCE_INLINE_ bool is_normalized() const;
	_FORCE_INLINE_ Vector3 inverse() const;
	Vector3 limit_length(real_t in_len_arg = 1.0) const;

	_FORCE_INLINE_ void zero();

	void snap(const Vector3 &in_step_arg);
	void snapf(real_t in_step_arg);
	Vector3 snapped(const Vector3 &in_step_arg) const;
	Vector3 snappedf(real_t in_step_arg) const;

	void rotate(const Vector3 &in_axis, real_t in_angle);
	Vector3 rotated(const Vector3 &in_axis, real_t in_angle) const;

	/* Static Methods between 2 vector3s */

	_FORCE_INLINE_ Vector3 lerp(const Vector3 &in_to, real_t in_weight) const;
	_FORCE_INLINE_ Vector3 slerp(const Vector3 &in_to, real_t in_weight) const;
	_FORCE_INLINE_ Vector3 cubic_interpolate(const Vector3 &in_b_arg, const Vector3 &in_pre_a, const Vector3 &in_post_b, real_t in_weight) const;
	_FORCE_INLINE_ Vector3 cubic_interpolate_in_time(const Vector3 &in_b_arg, const Vector3 &in_pre_a, const Vector3 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const;
	_FORCE_INLINE_ Vector3 bezier_interpolate(const Vector3 &in_control_1, const Vector3 &in_control_2, const Vector3 &in_end_arg, real_t in_t) const;
	_FORCE_INLINE_ Vector3 bezier_derivative(const Vector3 &in_control_1, const Vector3 &in_control_2, const Vector3 &in_end_arg, real_t in_t) const;

	Vector3 move_toward(const Vector3 &in_to, real_t in_delta_arg) const;

	Vector2 octahedron_encode() const;
	static Vector3 octahedron_decode(const Vector2 &in_oct);
	Vector2 octahedron_tangent_encode(float in_sign) const;
	static Vector3 octahedron_tangent_decode(const Vector2 &in_oct, float *out_sign);

	_FORCE_INLINE_ Vector3 cross(const Vector3 &in_with) const;
	_FORCE_INLINE_ real_t dot(const Vector3 &in_with) const;
	Basis outer(const Vector3 &in_with) const;
	_FORCE_INLINE_ Vector3 get_any_perpendicular() const;

	_FORCE_INLINE_ Vector3 abs() const;
	_FORCE_INLINE_ Vector3 floor() const;
	_FORCE_INLINE_ Vector3 sign() const;
	_FORCE_INLINE_ Vector3 ceil() const;
	_FORCE_INLINE_ Vector3 round() const;

	_FORCE_INLINE_ real_t distance_to(const Vector3 &in_to) const;
	_FORCE_INLINE_ real_t distance_squared_to(const Vector3 &in_to) const;

	_FORCE_INLINE_ Vector3 posmod(real_t in_mod) const;
	_FORCE_INLINE_ Vector3 posmodv(const Vector3 &in_modv) const;
	_FORCE_INLINE_ Vector3 project(const Vector3 &in_to) const;

	_FORCE_INLINE_ real_t angle_to(const Vector3 &in_to) const;
	_FORCE_INLINE_ real_t signed_angle_to(const Vector3 &in_to, const Vector3 &in_axis) const;
	_FORCE_INLINE_ Vector3 direction_to(const Vector3 &in_to) const;

	_FORCE_INLINE_ Vector3 slide(const Vector3 &in_normal) const;
	_FORCE_INLINE_ Vector3 bounce(const Vector3 &in_normal) const;
	_FORCE_INLINE_ Vector3 reflect(const Vector3 &in_normal) const;

	bool is_equal_approx(const Vector3 &in_v_arg) const;
	bool is_same(const Vector3 &in_v_arg) const;
	bool is_zero_approx() const;
	bool is_finite() const;

	/* Operators */

	constexpr Vector3 &operator+=(const Vector3 &in_v_arg);
	constexpr Vector3 operator+(const Vector3 &in_v_arg) const;
	constexpr Vector3 &operator-=(const Vector3 &in_v_arg);
	constexpr Vector3 operator-(const Vector3 &in_v_arg) const;
	constexpr Vector3 &operator*=(const Vector3 &in_v_arg);
	constexpr Vector3 operator*(const Vector3 &in_v_arg) const;
	constexpr Vector3 &operator/=(const Vector3 &in_v_arg);
	constexpr Vector3 operator/(const Vector3 &in_v_arg) const;

	constexpr Vector3 &operator*=(real_t in_scalar);
	constexpr Vector3 operator*(real_t in_scalar) const;
	constexpr Vector3 &operator/=(real_t in_scalar);
	constexpr Vector3 operator/(real_t in_scalar) const;

	constexpr Vector3 operator-() const;

	constexpr bool operator==(const Vector3 &in_v_arg) const;
	constexpr bool operator!=(const Vector3 &in_v_arg) const;
	constexpr bool operator<(const Vector3 &in_v_arg) const;
	constexpr bool operator<=(const Vector3 &in_v_arg) const;
	constexpr bool operator>(const Vector3 &in_v_arg) const;
	constexpr bool operator>=(const Vector3 &in_v_arg) const;

	explicit operator String() const;
	operator Vector3i() const;

	uint32_t hash() const {
		uint32_t h = hash_murmur3_one_real(x);
		h = hash_murmur3_one_real(y, h);
		h = hash_murmur3_one_real(z, h);
		return hash_fmix32(h);
	}

	constexpr Vector3() :
			x(0), y(0), z(0) {}
	constexpr Vector3(real_t in_x_arg, real_t in_y_arg, real_t in_z) :
			x(in_x_arg), y(in_y_arg), z(in_z) {}
};

inline constexpr Vector3 Vector3::LEFT = { -1, 0, 0 };
inline constexpr Vector3 Vector3::RIGHT = { 1, 0, 0 };
inline constexpr Vector3 Vector3::UP = { 0, 1, 0 };
inline constexpr Vector3 Vector3::DOWN = { 0, -1, 0 };
inline constexpr Vector3 Vector3::FORWARD = { 0, 0, -1 };
inline constexpr Vector3 Vector3::BACK = { 0, 0, 1 };
inline constexpr Vector3 Vector3::MODEL_LEFT = { 1, 0, 0 };
inline constexpr Vector3 Vector3::MODEL_RIGHT = { -1, 0, 0 };
inline constexpr Vector3 Vector3::MODEL_TOP = { 0, 1, 0 };
inline constexpr Vector3 Vector3::MODEL_BOTTOM = { 0, -1, 0 };
inline constexpr Vector3 Vector3::MODEL_FRONT = { 0, 0, 1 };
inline constexpr Vector3 Vector3::MODEL_REAR = { 0, 0, -1 };

Vector3 Vector3::cross(const Vector3 &in_with) const {
	Vector3 ret(
			(y * in_with.z) - (z * in_with.y),
			(z * in_with.x) - (x * in_with.z),
			(x * in_with.y) - (y * in_with.x));

	return ret;
}

real_t Vector3::dot(const Vector3 &in_with) const {
	return x * in_with.x + y * in_with.y + z * in_with.z;
}

Vector3 Vector3::abs() const {
	return Vector3(Math::abs(x), Math::abs(y), Math::abs(z));
}

Vector3 Vector3::sign() const {
	return Vector3(SIGN(x), SIGN(y), SIGN(z));
}

Vector3 Vector3::floor() const {
	return Vector3(Math::floor(x), Math::floor(y), Math::floor(z));
}

Vector3 Vector3::ceil() const {
	return Vector3(Math::ceil(x), Math::ceil(y), Math::ceil(z));
}

Vector3 Vector3::round() const {
	return Vector3(Math::round(x), Math::round(y), Math::round(z));
}

Vector3 Vector3::lerp(const Vector3 &in_to, real_t in_weight) const {
	Vector3 res = *this;
	res.x = Math::lerp(res.x, in_to.x, in_weight);
	res.y = Math::lerp(res.y, in_to.y, in_weight);
	res.z = Math::lerp(res.z, in_to.z, in_weight);
	return res;
}

Vector3 Vector3::slerp(const Vector3 &in_to, real_t in_weight) const {
	// This method seems more complicated than it really is, since we write out
	// the internals of some methods for efficiency (mainly, checking length).
	real_t start_length_sq = length_squared();
	real_t end_length_sq = in_to.length_squared();
	if (unlikely(start_length_sq == 0.0f || end_length_sq == 0.0f)) {
		// Zero length vectors have no angle, so the best we can do is either lerp or throw an error.
		return lerp(in_to, in_weight);
	}
	Vector3 axis = cross(in_to);
	real_t axis_length_sq = axis.length_squared();
	if (unlikely(axis_length_sq == 0.0f)) {
		// Colinear vectors have no rotation axis or angle between them, so the best we can do is lerp.
		return lerp(in_to, in_weight);
	}
	axis /= Math::sqrt(axis_length_sq);
	real_t start_length = Math::sqrt(start_length_sq);
	real_t result_length = Math::lerp(start_length, Math::sqrt(end_length_sq), in_weight);
	real_t angle = angle_to(in_to);
	return rotated(axis, angle * in_weight) * (result_length / start_length);
}

Vector3 Vector3::cubic_interpolate(const Vector3 &in_b_arg, const Vector3 &in_pre_a, const Vector3 &in_post_b, real_t in_weight) const {
	Vector3 res = *this;
	res.x = Math::cubic_interpolate(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight);
	res.y = Math::cubic_interpolate(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight);
	res.z = Math::cubic_interpolate(res.z, in_b_arg.z, in_pre_a.z, in_post_b.z, in_weight);
	return res;
}

Vector3 Vector3::cubic_interpolate_in_time(const Vector3 &in_b_arg, const Vector3 &in_pre_a, const Vector3 &in_post_b, real_t in_weight, real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const {
	Vector3 res = *this;
	res.x = Math::cubic_interpolate_in_time(res.x, in_b_arg.x, in_pre_a.x, in_post_b.x, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.y = Math::cubic_interpolate_in_time(res.y, in_b_arg.y, in_pre_a.y, in_post_b.y, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	res.z = Math::cubic_interpolate_in_time(res.z, in_b_arg.z, in_pre_a.z, in_post_b.z, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	return res;
}

Vector3 Vector3::bezier_interpolate(const Vector3 &in_control_1, const Vector3 &in_control_2, const Vector3 &in_end_arg, real_t in_t) const {
	Vector3 res = *this;
	res.x = Math::bezier_interpolate(res.x, in_control_1.x, in_control_2.x, in_end_arg.x, in_t);
	res.y = Math::bezier_interpolate(res.y, in_control_1.y, in_control_2.y, in_end_arg.y, in_t);
	res.z = Math::bezier_interpolate(res.z, in_control_1.z, in_control_2.z, in_end_arg.z, in_t);
	return res;
}

Vector3 Vector3::bezier_derivative(const Vector3 &in_control_1, const Vector3 &in_control_2, const Vector3 &in_end_arg, real_t in_t) const {
	Vector3 res = *this;
	res.x = Math::bezier_derivative(res.x, in_control_1.x, in_control_2.x, in_end_arg.x, in_t);
	res.y = Math::bezier_derivative(res.y, in_control_1.y, in_control_2.y, in_end_arg.y, in_t);
	res.z = Math::bezier_derivative(res.z, in_control_1.z, in_control_2.z, in_end_arg.z, in_t);
	return res;
}

real_t Vector3::distance_to(const Vector3 &in_to) const {
	return (in_to - *this).length();
}

real_t Vector3::distance_squared_to(const Vector3 &in_to) const {
	return (in_to - *this).length_squared();
}

Vector3 Vector3::posmod(real_t in_mod) const {
	return Vector3(Math::fposmod(x, in_mod), Math::fposmod(y, in_mod), Math::fposmod(z, in_mod));
}

Vector3 Vector3::posmodv(const Vector3 &in_modv) const {
	return Vector3(Math::fposmod(x, in_modv.x), Math::fposmod(y, in_modv.y), Math::fposmod(z, in_modv.z));
}

Vector3 Vector3::project(const Vector3 &in_to) const {
	return in_to * (dot(in_to) / in_to.length_squared());
}

real_t Vector3::angle_to(const Vector3 &in_to) const {
	return Math::atan2(cross(in_to).length(), dot(in_to));
}

real_t Vector3::signed_angle_to(const Vector3 &in_to, const Vector3 &in_axis) const {
	Vector3 cross_to = cross(in_to);
	real_t unsigned_angle = Math::atan2(cross_to.length(), dot(in_to));
	real_t sign = cross_to.dot(in_axis);
	return (sign < 0) ? -unsigned_angle : unsigned_angle;
}

Vector3 Vector3::direction_to(const Vector3 &in_to) const {
	Vector3 ret(in_to.x - x, in_to.y - y, in_to.z - z);
	ret.normalize();
	return ret;
}

Vector3 Vector3::get_any_perpendicular() const {
	// Return the any perpendicular vector by cross product with the Vector3.RIGHT or Vector3.UP,
	// whichever has the greater angle to the current vector with the sign of each element positive.
	// The only essence is "to avoid being parallel to the current vector", and there is no mathematical basis for using Vector3.RIGHT and Vector3.UP,
	// since it could be a different vector depending on the prior branching code Math::abs(x) <= Math::abs(y) && Math::abs(x) <= Math::abs(z).
	// However, it would be reasonable to use any of the axes of the basis, as it is simpler to calculate.
	RETURN_VALUE_IF_MSG(is_zero_approx(), Vector3(0, 0, 0), "The Vector3 must not be zero.");
	return cross((Math::abs(x) <= Math::abs(y) && Math::abs(x) <= Math::abs(z)) ? Vector3::RIGHT : Vector3::UP).normalized();
}

/* Operators */

constexpr Vector3 &Vector3::operator+=(const Vector3 &in_v_arg) {
	x += in_v_arg.x;
	y += in_v_arg.y;
	z += in_v_arg.z;
	return *this;
}

constexpr Vector3 Vector3::operator+(const Vector3 &in_v_arg) const {
	return Vector3(x + in_v_arg.x, y + in_v_arg.y, z + in_v_arg.z);
}

constexpr Vector3 &Vector3::operator-=(const Vector3 &in_v_arg) {
	x -= in_v_arg.x;
	y -= in_v_arg.y;
	z -= in_v_arg.z;
	return *this;
}

constexpr Vector3 Vector3::operator-(const Vector3 &in_v_arg) const {
	return Vector3(x - in_v_arg.x, y - in_v_arg.y, z - in_v_arg.z);
}

constexpr Vector3 &Vector3::operator*=(const Vector3 &in_v_arg) {
	x *= in_v_arg.x;
	y *= in_v_arg.y;
	z *= in_v_arg.z;
	return *this;
}

constexpr Vector3 Vector3::operator*(const Vector3 &in_v_arg) const {
	return Vector3(x * in_v_arg.x, y * in_v_arg.y, z * in_v_arg.z);
}

constexpr Vector3 &Vector3::operator/=(const Vector3 &in_v_arg) {
	x /= in_v_arg.x;
	y /= in_v_arg.y;
	z /= in_v_arg.z;
	return *this;
}

constexpr Vector3 Vector3::operator/(const Vector3 &in_v_arg) const {
	return Vector3(x / in_v_arg.x, y / in_v_arg.y, z / in_v_arg.z);
}

constexpr Vector3 &Vector3::operator*=(real_t in_scalar) {
	x *= in_scalar;
	y *= in_scalar;
	z *= in_scalar;
	return *this;
}

// Multiplication operators required to workaround issues with LLVM using implicit conversion
// to Vector3i instead for integers where it should not.

constexpr Vector3 operator*(float in_scalar, const Vector3 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector3 operator*(double in_scalar, const Vector3 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector3 operator*(int32_t in_scalar, const Vector3 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector3 operator*(int64_t in_scalar, const Vector3 &in_vec_arg) {
	return in_vec_arg * in_scalar;
}

constexpr Vector3 Vector3::operator*(real_t in_scalar) const {
	return Vector3(x * in_scalar, y * in_scalar, z * in_scalar);
}

constexpr Vector3 &Vector3::operator/=(real_t in_scalar) {
	x /= in_scalar;
	y /= in_scalar;
	z /= in_scalar;
	return *this;
}

constexpr Vector3 Vector3::operator/(real_t in_scalar) const {
	return Vector3(x / in_scalar, y / in_scalar, z / in_scalar);
}

constexpr Vector3 Vector3::operator-() const {
	return Vector3(-x, -y, -z);
}

constexpr bool Vector3::operator==(const Vector3 &in_v_arg) const {
	return x == in_v_arg.x && y == in_v_arg.y && z == in_v_arg.z;
}

constexpr bool Vector3::operator!=(const Vector3 &in_v_arg) const {
	return x != in_v_arg.x || y != in_v_arg.y || z != in_v_arg.z;
}

constexpr bool Vector3::operator<(const Vector3 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z < in_v_arg.z;
		}
		return y < in_v_arg.y;
	}
	return x < in_v_arg.x;
}

constexpr bool Vector3::operator>(const Vector3 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z > in_v_arg.z;
		}
		return y > in_v_arg.y;
	}
	return x > in_v_arg.x;
}

constexpr bool Vector3::operator<=(const Vector3 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z <= in_v_arg.z;
		}
		return y < in_v_arg.y;
	}
	return x < in_v_arg.x;
}

constexpr bool Vector3::operator>=(const Vector3 &in_v_arg) const {
	if (x == in_v_arg.x) {
		if (y == in_v_arg.y) {
			return z >= in_v_arg.z;
		}
		return y > in_v_arg.y;
	}
	return x > in_v_arg.x;
}

_FORCE_INLINE_ Vector3 vec3_cross(const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return in_a_arg.cross(in_b_arg);
}

_FORCE_INLINE_ real_t vec3_dot(const Vector3 &in_a_arg, const Vector3 &in_b_arg) {
	return in_a_arg.dot(in_b_arg);
}

real_t Vector3::length() const {
	real_t x2 = x * x;
	real_t y2 = y * y;
	real_t z2 = z * z;

	return Math::sqrt(x2 + y2 + z2);
}

real_t Vector3::length_squared() const {
	real_t x2 = x * x;
	real_t y2 = y * y;
	real_t z2 = z * z;

	return x2 + y2 + z2;
}

void Vector3::normalize() {
	if (!is_finite()) {
#ifdef MATH_CHECKS
		PRINT_WARNING("Vector3 cannot be normalized, the elements must be finite. Making (0, 0, 0) as a fallback.");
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
	}
}

Vector3 Vector3::normalized() const {
	Vector3 v = *this;
	v.normalize();
	return v;
}

bool Vector3::is_normalized() const {
	// use length_squared() instead of length() to avoid sqrt(), makes it more stringent.
	return Math::is_equal_approx(length_squared(), 1, (real_t)UNIT_EPSILON);
}

Vector3 Vector3::inverse() const {
	return Vector3(1.0f / x, 1.0f / y, 1.0f / z);
}

void Vector3::zero() {
	x = y = z = 0;
}

// slide returns the component of the vector along the given plane, specified by its normal vector.
Vector3 Vector3::slide(const Vector3 &in_normal) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_normal.is_normalized(), Vector3(), "The normal Vector3 " + in_normal.operator String() + " must be normalized.");
#endif
	return *this - in_normal * dot(in_normal);
}

Vector3 Vector3::bounce(const Vector3 &in_normal) const {
	return -reflect(in_normal);
}

Vector3 Vector3::reflect(const Vector3 &in_normal) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!in_normal.is_normalized(), Vector3(), "The normal Vector3 " + in_normal.operator String() + " must be normalized.");
#endif
	return 2.0f * in_normal * dot(in_normal) - *this;
}

template <>
struct is_zero_constructible<Vector3> : std::true_type {};
