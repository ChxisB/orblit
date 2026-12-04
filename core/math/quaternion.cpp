/**************************************************************************/
/*  quaternion.cpp                                                        */

#include "quaternion.h"

#include "core/math/basis.h"
#include "core/string/ustring.h"

real_t Quaternion::angle_to(const Quaternion &in_to) const {
	real_t d = dot(in_to);
	// acos does clamping.
	return Math::acos(d * d * 2 - 1);
}

Vector3 Quaternion::get_euler(EulerOrder in_order_arg) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Vector3(0, 0, 0), "The quaternion " + operator String() + " must be normalized.");
#endif
	return Basis(*this).get_euler(in_order_arg);
}

bool Quaternion::is_equal_approx(const Quaternion &in_quaternion) const {
	return Math::is_equal_approx(x, in_quaternion.x) && Math::is_equal_approx(y, in_quaternion.y) && Math::is_equal_approx(z, in_quaternion.z) && Math::is_equal_approx(w, in_quaternion.w);
}

bool Quaternion::is_same(const Quaternion &in_quaternion) const {
	return Math::is_same(x, in_quaternion.x) && Math::is_same(y, in_quaternion.y) && Math::is_same(z, in_quaternion.z) && Math::is_same(w, in_quaternion.w);
}

bool Quaternion::is_finite() const {
	return Math::is_finite(x) && Math::is_finite(y) && Math::is_finite(z) && Math::is_finite(w);
}

real_t Quaternion::length() const {
	return Math::sqrt(length_squared());
}

void Quaternion::normalize() {
#ifdef MATH_CHECKS
	if (!is_finite()) {
		PRINT_WARNING("Quaternion cannot be normalized, the elements should be finite.");
	}
#endif // MATH_CHECKS
	*this /= length();
}

Quaternion Quaternion::normalized() const {
	return *this / length();
}

bool Quaternion::is_normalized() const {
	return Math::is_equal_approx(length_squared(), 1, (real_t)UNIT_EPSILON); //use less epsilon
}

Quaternion Quaternion::inverse() const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Quaternion(), "The quaternion " + operator String() + " must be normalized.");
#endif
	return Quaternion(-x, -y, -z, w);
}

Quaternion Quaternion::log() const {
	if (Math::abs(w) > 1 - CMP_EPSILON) {
		// The axis is not defined near the identity and get_axis() returns the unnormalized xyz.
		// For a normalized quaternion, xyz = axis * sin(angle / 2) and sin(x) is nearly x for the tiny angle
		// by the Maclaurin expansion, xyz is nearly axis * angle / 2, so the log is nearly 2 * xyz.
		return Quaternion(x * 2, y * 2, z * 2, 0);
	}
	Quaternion src = *this;
	Vector3 src_v = src.get_axis() * src.get_angle();
	return Quaternion(src_v.x, src_v.y, src_v.z, 0);
}

Quaternion Quaternion::exp() const {
	Quaternion src = *this;
	Vector3 src_v = Vector3(src.x, src.y, src.z);
	real_t theta = src_v.length();
	src_v = src_v.normalized();
	if (theta < CMP_EPSILON || !src_v.is_normalized()) {
		return Quaternion(0, 0, 0, 1);
	}
	return Quaternion(src_v, theta);
}

// The expmap is derived from axis and angle, so it is not limited to +-360 deg, but log() makes it only within +-360 deg (the singularity)
// and loses the continuity with the neighboring keys beyond it. Makes the expmap from a wider range (the log() result shifted by multiples of 720 deg,
// which keeps the sign of the quaternion) and picks the point closest to in_ln_neighbor.
// The shift is a multiple of two phases of the singularity reparameterization of the expmap (section 3.2.1): https://www.cs.cmu.edu/~spiff/moedit99/expmap.pdf
// Both the quaternion itself and in_ln_neighbor should be relative to the same base quaternion.
Quaternion Quaternion::get_nearest_log(const Quaternion &in_ln_neighbor) const {
	Quaternion in_q = *this;
	constexpr real_t PHASE = 2 * (real_t)Math::TAU;
	constexpr real_t INV_PHASE = 1.0 / PHASE;
	Vector3 neighbor = Vector3(in_ln_neighbor.x, in_ln_neighbor.y, in_ln_neighbor.z);
	Vector3 axis = Vector3(in_q.x, in_q.y, in_q.z);
	real_t angle = 2 * Math::atan2(axis.length(), in_q.w);
	axis = axis.is_zero_approx() ? neighbor.normalized() : axis.normalized();
	// As described above, the expmap is derived from axis and angle, so comparing the angles along the axis tells which phase (the multiple of 720 deg) in_ln_neighbor is in.
	// The angle of in_ln_neighbor is projected onto the axis, so it is used as-is when the axes match, has less effect as they differ, and no effect when they are orthogonal.
	real_t phases = Math::round((neighbor.dot(axis) - angle) * INV_PHASE);
	Vector3 nearest = axis * (angle + phases * PHASE);
	return Quaternion(nearest.x, nearest.y, nearest.z, 0);
}

Quaternion Quaternion::slerp(const Quaternion &in_to, real_t in_weight) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Quaternion(), "The start quaternion " + operator String() + " must be normalized.");
	RETURN_VALUE_IF_MSG(!in_to.is_normalized(), Quaternion(), "The end quaternion " + in_to.operator String() + " must be normalized.");
#endif
	Quaternion to1;
	real_t omega, cosom, sinom, scale0, scale1;

	// calc cosine
	cosom = dot(in_to);

	// adjust signs (if necessary)
	if (cosom < 0.0f) {
		cosom = -cosom;
		to1 = -in_to;
	} else {
		to1 = in_to;
	}

	// calculate coefficients

	if ((1.0f - cosom) > (real_t)CMP_EPSILON) {
		// standard case (slerp)
		omega = Math::acos(cosom);
		sinom = Math::sin(omega);
		scale0 = Math::sin((1.0 - in_weight) * omega) / sinom;
		scale1 = Math::sin(in_weight * omega) / sinom;
	} else {
		// "from" and "to" quaternions are very close
		//  ... so we can do a linear interpolation
		scale0 = 1.0f - in_weight;
		scale1 = in_weight;
	}
	// calculate final values
	return Quaternion(
			scale0 * x + scale1 * to1.x,
			scale0 * y + scale1 * to1.y,
			scale0 * z + scale1 * to1.z,
			scale0 * w + scale1 * to1.w);
}

Quaternion Quaternion::slerpni(const Quaternion &in_to, real_t in_weight) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Quaternion(), "The start quaternion " + operator String() + " must be normalized.");
	RETURN_VALUE_IF_MSG(!in_to.is_normalized(), Quaternion(), "The end quaternion " + in_to.operator String() + " must be normalized.");
#endif
	const Quaternion &from = *this;

	real_t dot = from.dot(in_to);

	if (Math::abs(dot) > 0.9999f) {
		return from;
	}

	real_t theta = Math::acos(dot),
		   sinT = 1.0f / Math::sin(theta),
		   newFactor = Math::sin(in_weight * theta) * sinT,
		   invFactor = Math::sin((1.0f - in_weight) * theta) * sinT;

	return Quaternion(invFactor * from.x + newFactor * in_to.x,
			invFactor * from.y + newFactor * in_to.y,
			invFactor * from.z + newFactor * in_to.z,
			invFactor * from.w + newFactor * in_to.w);
}

Quaternion Quaternion::spherical_cubic_interpolate(const Quaternion &in_b_arg, const Quaternion &in_pre_a, const Quaternion &in_post_b, real_t in_weight) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Quaternion(), "The start quaternion " + operator String() + " must be normalized.");
	RETURN_VALUE_IF_MSG(!in_b_arg.is_normalized(), Quaternion(), "The end quaternion " + in_b_arg.operator String() + " must be normalized.");
#endif
	Quaternion from_q = *this;
	Quaternion pre_q = in_pre_a;
	Quaternion to_q = in_b_arg;
	Quaternion post_q = in_post_b;

	// Align flip phases.
	from_q = Basis(from_q).get_rotation_quaternion();
	pre_q = Basis(pre_q).get_rotation_quaternion();
	to_q = Basis(to_q).get_rotation_quaternion();
	post_q = Basis(post_q).get_rotation_quaternion();

	// Flip quaternions to shortest path if necessary.
	bool flip1 = std::signbit(from_q.dot(pre_q));
	pre_q = flip1 ? -pre_q : pre_q;
	bool flip2 = std::signbit(from_q.dot(to_q));
	to_q = flip2 ? -to_q : to_q;
	bool flip3 = flip2 ? to_q.dot(post_q) <= 0 : std::signbit(to_q.dot(post_q));
	post_q = flip3 ? -post_q : post_q;

	// Pre-blend.
	Quaternion blend_q = from_q.slerp(to_q, in_weight).normalized();

	// Calc by Expmap in blend_q space.
	Quaternion ln_from = (blend_q.inverse() * from_q).log();
	Quaternion ln_to = (blend_q.inverse() * to_q).log();
	Quaternion ln_pre = (blend_q.inverse() * pre_q).log();
	Quaternion ln_post = (blend_q.inverse() * post_q).log();
	Quaternion ln = Quaternion(0, 0, 0, 0);
	ln.x = Math::cubic_interpolate(ln_from.x, ln_to.x, ln_pre.x, ln_post.x, in_weight);
	ln.y = Math::cubic_interpolate(ln_from.y, ln_to.y, ln_pre.y, ln_post.y, in_weight);
	ln.z = Math::cubic_interpolate(ln_from.z, ln_to.z, ln_pre.z, ln_post.z, in_weight);
	return blend_q * ln.exp();
}

Quaternion Quaternion::spherical_cubic_interpolate_in_time(const Quaternion &in_b_arg, const Quaternion &in_pre_a, const Quaternion &in_post_b, real_t in_weight,
		real_t in_b_t, real_t in_pre_a_t, real_t in_post_b_t) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_normalized(), Quaternion(), "The start quaternion " + operator String() + " must be normalized.");
	RETURN_VALUE_IF_MSG(!in_b_arg.is_normalized(), Quaternion(), "The end quaternion " + in_b_arg.operator String() + " must be normalized.");
#endif
	Quaternion from_q = *this;
	Quaternion pre_q = in_pre_a;
	Quaternion to_q = in_b_arg;
	Quaternion post_q = in_post_b;

	// Align flip phases.
	from_q = Basis(from_q).get_rotation_quaternion();
	pre_q = Basis(pre_q).get_rotation_quaternion();
	to_q = Basis(to_q).get_rotation_quaternion();
	post_q = Basis(post_q).get_rotation_quaternion();

	// Flip quaternions to shortest path if necessary.
	bool flip1 = std::signbit(from_q.dot(pre_q));
	pre_q = flip1 ? -pre_q : pre_q;
	bool flip2 = std::signbit(from_q.dot(to_q));
	to_q = flip2 ? -to_q : to_q;
	bool flip3 = flip2 ? to_q.dot(post_q) <= 0 : std::signbit(to_q.dot(post_q));
	post_q = flip3 ? -post_q : post_q;

	// Pre-blend.
	Quaternion blend_q = from_q.slerp(to_q, in_weight).normalized();

	// Calc by Expmap in blend_q space.
	Quaternion ln_from = (blend_q.inverse() * from_q).log();
	Quaternion ln_to = (blend_q.inverse() * to_q).log();
	Quaternion ln_pre = (blend_q.inverse() * pre_q).log();
	Quaternion ln_post = (blend_q.inverse() * post_q).log();
	Quaternion ln = Quaternion(0, 0, 0, 0);
	ln.x = Math::cubic_interpolate_in_time(ln_from.x, ln_to.x, ln_pre.x, ln_post.x, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	ln.y = Math::cubic_interpolate_in_time(ln_from.y, ln_to.y, ln_pre.y, ln_post.y, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	ln.z = Math::cubic_interpolate_in_time(ln_from.z, ln_to.z, ln_pre.z, ln_post.z, in_weight, in_b_t, in_pre_a_t, in_post_b_t);
	return blend_q * ln.exp();
}

Quaternion::operator String() const {
	return "(" + String::num_real(x, false) + ", " + String::num_real(y, false) + ", " + String::num_real(z, false) + ", " + String::num_real(w, false) + ")";
}

Vector3 Quaternion::get_axis() const {
	if (Math::abs(w) > 1 - CMP_EPSILON) {
		return Vector3(x, y, z);
	}
	real_t r = ((real_t)1) / Math::sqrt(1 - w * w);
	return Vector3(x * r, y * r, z * r);
}

real_t Quaternion::get_angle() const {
	return 2 * Math::acos(w);
}

Quaternion::Quaternion(const Vector3 &in_axis, real_t in_angle) {
#ifdef MATH_CHECKS
	RETURN_IF_MSG(!in_axis.is_normalized(), "The axis Vector3 " + in_axis.operator String() + " must be normalized.");
#endif
	real_t d = in_axis.length();
	if (d == 0) {
		x = 0;
		y = 0;
		z = 0;
		w = 0;
	} else {
		real_t sin_angle = Math::sin(in_angle * 0.5f);
		real_t cos_angle = Math::cos(in_angle * 0.5f);
		real_t s = sin_angle / d;
		x = in_axis.x * s;
		y = in_axis.y * s;
		z = in_axis.z * s;
		w = cos_angle;
	}
}

// Euler constructor expects a vector containing the Euler angles in the format
// (ax, ay, az), where ax is the angle of rotation around x axis,
// and similar for other axes.
// This implementation uses YXZ convention (Z is the first rotation).
Quaternion Quaternion::from_euler(const Vector3 &in_euler) {
	real_t half_a1 = in_euler.y * 0.5f;
	real_t half_a2 = in_euler.x * 0.5f;
	real_t half_a3 = in_euler.z * 0.5f;

	// R = Y(a1).X(a2).Z(a3) convention for Euler angles.
	// Conversion to quaternion as listed in https://ntrs.nasa.gov/archive/nasa/casi.ntrs.nasa.gov/19770024290.pdf (page A-6)
	// a3 is the angle of the first rotation, following the notation in this reference.

	real_t cos_a1 = Math::cos(half_a1);
	real_t sin_a1 = Math::sin(half_a1);
	real_t cos_a2 = Math::cos(half_a2);
	real_t sin_a2 = Math::sin(half_a2);
	real_t cos_a3 = Math::cos(half_a3);
	real_t sin_a3 = Math::sin(half_a3);

	return Quaternion(
			sin_a1 * cos_a2 * sin_a3 + cos_a1 * sin_a2 * cos_a3,
			sin_a1 * cos_a2 * cos_a3 - cos_a1 * sin_a2 * sin_a3,
			-sin_a1 * sin_a2 * cos_a3 + cos_a1 * cos_a2 * sin_a3,
			sin_a1 * sin_a2 * sin_a3 + cos_a1 * cos_a2 * cos_a3);
}
