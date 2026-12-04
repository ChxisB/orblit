/**************************************************************************/
/*  vector3.cpp                                                           */

#include "vector3.h"

#include "core/math/basis.h"
#include "core/math/vector2.h"
#include "core/math/vector3i.h"
#include "core/string/ustring.h"

void Vector3::rotate(const Vector3 &in_axis, real_t in_angle) {
	*this = Basis(in_axis, in_angle).xform(*this);
}

Vector3 Vector3::rotated(const Vector3 &in_axis, real_t in_angle) const {
	Vector3 r = *this;
	r.rotate(in_axis, in_angle);
	return r;
}

void Vector3::snap(const Vector3 &in_step_arg) {
	x = Math::snapped(x, in_step_arg.x);
	y = Math::snapped(y, in_step_arg.y);
	z = Math::snapped(z, in_step_arg.z);
}

Vector3 Vector3::snapped(const Vector3 &in_step_arg) const {
	Vector3 v = *this;
	v.snap(in_step_arg);
	return v;
}

void Vector3::snapf(real_t in_step_arg) {
	x = Math::snapped(x, in_step_arg);
	y = Math::snapped(y, in_step_arg);
	z = Math::snapped(z, in_step_arg);
}

Vector3 Vector3::snappedf(real_t in_step_arg) const {
	Vector3 v = *this;
	v.snapf(in_step_arg);
	return v;
}

Vector3 Vector3::limit_length(real_t in_len_arg) const {
	const real_t l = length();
	Vector3 v = *this;
	if (l > 0 && in_len_arg < l) {
		v /= l;
		v *= in_len_arg;
	}

	return v;
}

Vector3 Vector3::move_toward(const Vector3 &in_to, real_t in_delta_arg) const {
	Vector3 v = *this;
	Vector3 vd = in_to - v;
	real_t len = vd.length();
	return len <= in_delta_arg || len < (real_t)CMP_EPSILON ? in_to : v + vd / len * in_delta_arg;
}

Vector2 Vector3::octahedron_encode() const {
	Vector3 n = *this;
	n /= Math::abs(n.x) + Math::abs(n.y) + Math::abs(n.z);
	Vector2 o;
	if (n.z >= 0.0f) {
		o.x = n.x;
		o.y = n.y;
	} else {
		o.x = (1.0f - Math::abs(n.y)) * (n.x >= 0.0f ? 1.0f : -1.0f);
		o.y = (1.0f - Math::abs(n.x)) * (n.y >= 0.0f ? 1.0f : -1.0f);
	}
	o.x = o.x * 0.5f + 0.5f;
	o.y = o.y * 0.5f + 0.5f;
	return o;
}

Vector3 Vector3::octahedron_decode(const Vector2 &in_oct) {
	Vector2 f(in_oct.x * 2.0f - 1.0f, in_oct.y * 2.0f - 1.0f);
	Vector3 n(f.x, f.y, 1.0f - Math::abs(f.x) - Math::abs(f.y));
	const real_t t = CLAMP(-n.z, 0.0f, 1.0f);
	n.x += n.x >= 0 ? -t : t;
	n.y += n.y >= 0 ? -t : t;
	return n.normalized();
}

Vector2 Vector3::octahedron_tangent_encode(float in_sign) const {
	const real_t bias = 1.0f / (real_t)32767.0f;
	Vector2 res = octahedron_encode();
	res.y = MAX(res.y, bias);
	res.y = res.y * 0.5f + 0.5f;
	res.y = in_sign >= 0.0f ? res.y : 1 - res.y;
	return res;
}

Vector3 Vector3::octahedron_tangent_decode(const Vector2 &in_oct, float *out_sign) {
	Vector2 oct_compressed = in_oct;
	oct_compressed.y = oct_compressed.y * 2 - 1;
	*out_sign = oct_compressed.y >= 0.0f ? 1.0f : -1.0f;
	oct_compressed.y = Math::abs(oct_compressed.y);
	Vector3 res = Vector3::octahedron_decode(oct_compressed);
	return res;
}

Basis Vector3::outer(const Vector3 &in_with) const {
	Basis basis;
	basis.rows[0] = Vector3(x * in_with.x, x * in_with.y, x * in_with.z);
	basis.rows[1] = Vector3(y * in_with.x, y * in_with.y, y * in_with.z);
	basis.rows[2] = Vector3(z * in_with.x, z * in_with.y, z * in_with.z);
	return basis;
}

bool Vector3::is_equal_approx(const Vector3 &in_v_arg) const {
	return Math::is_equal_approx(x, in_v_arg.x) && Math::is_equal_approx(y, in_v_arg.y) && Math::is_equal_approx(z, in_v_arg.z);
}

bool Vector3::is_same(const Vector3 &in_v_arg) const {
	return Math::is_same(x, in_v_arg.x) && Math::is_same(y, in_v_arg.y) && Math::is_same(z, in_v_arg.z);
}

bool Vector3::is_zero_approx() const {
	return Math::is_zero_approx(x) && Math::is_zero_approx(y) && Math::is_zero_approx(z);
}

bool Vector3::is_finite() const {
	return Math::is_finite(x) && Math::is_finite(y) && Math::is_finite(z);
}

Vector3::operator String() const {
	return "(" + String::num_real(x, true) + ", " + String::num_real(y, true) + ", " + String::num_real(z, true) + ")";
}

Vector3::operator Vector3i() const {
	return Vector3i(x, y, z);
}
