/**************************************************************************/
/*  transform_planar.cpp                                                      */

#include "transform_planar.h"

#include "core/string/ustring.h"

void Transform2D::invert() {
	// FIXME: this function assumes the basis is a rotation matrix, with no scaling.
	// Transform2D::affine_inverse can handle matrices with scaling, so scripts should eventually use that.
	SWAP(columns[0][1], columns[1][0]);
	columns[2] = basis_xform(-columns[2]);
}

Transform2D Transform2D::inverse() const {
	Transform2D inv = *this;
	inv.invert();
	return inv;
}

void Transform2D::affine_invert() {
	real_t det = determinant();
#ifdef MATH_CHECKS
	RETURN_IF(det == 0);
#endif
	real_t idet = 1.0f / det;

	SWAP(columns[0][0], columns[1][1]);
	columns[0] *= Vector2(idet, -idet);
	columns[1] *= Vector2(-idet, idet);

	columns[2] = basis_xform(-columns[2]);
}

Transform2D Transform2D::affine_inverse() const {
	Transform2D inv = *this;
	inv.affine_invert();
	return inv;
}

void Transform2D::rotate(real_t in_angle) {
	*this = Transform2D(in_angle, Vector2()) * (*this);
}

real_t Transform2D::get_skew() const {
	real_t det = determinant();
	return Math::acos(columns[0].normalized().dot(SIGN(det) * columns[1].normalized())) - (real_t)Math::PI * 0.5f;
}

void Transform2D::set_skew(real_t in_angle) {
	real_t det = determinant();
	columns[1] = SIGN(det) * columns[0].rotated(((real_t)Math::PI * 0.5f + in_angle)).normalized() * columns[1].length();
}

real_t Transform2D::get_rotation() const {
	return Math::atan2(columns[0].y, columns[0].x);
}

void Transform2D::set_rotation(real_t in_rot) {
	Size2 scale = get_scale();
	real_t cr = Math::cos(in_rot);
	real_t sr = Math::sin(in_rot);
	columns[0][0] = cr;
	columns[0][1] = sr;
	columns[1][0] = -sr;
	columns[1][1] = cr;
	set_scale(scale);
}

Transform2D::Transform2D(real_t in_rot, const Vector2 &in_pos_arg) {
	real_t cr = Math::cos(in_rot);
	real_t sr = Math::sin(in_rot);
	columns[0][0] = cr;
	columns[0][1] = sr;
	columns[1][0] = -sr;
	columns[1][1] = cr;
	columns[2] = in_pos_arg;
}

Transform2D::Transform2D(real_t in_rot, const Size2 &in_scale, real_t in_skew, const Vector2 &in_pos_arg) {
	columns[0][0] = Math::cos(in_rot) * in_scale.x;
	columns[1][1] = Math::cos(in_rot + in_skew) * in_scale.y;
	columns[1][0] = -Math::sin(in_rot + in_skew) * in_scale.y;
	columns[0][1] = Math::sin(in_rot) * in_scale.x;
	columns[2] = in_pos_arg;
}

Size2 Transform2D::get_scale() const {
	real_t det_sign = SIGN(determinant());
	return Size2(columns[0].length(), det_sign * columns[1].length());
}

void Transform2D::set_scale(const Size2 &in_scale) {
	columns[0].normalize();
	columns[1].normalize();
	columns[0] *= in_scale.x;
	columns[1] *= in_scale.y;
}

void Transform2D::scale(const Size2 &in_scale) {
	scale_basis(in_scale);
	columns[2] *= in_scale;
}

void Transform2D::scale_basis(const Size2 &in_scale) {
	columns[0][0] *= in_scale.x;
	columns[0][1] *= in_scale.y;
	columns[1][0] *= in_scale.x;
	columns[1][1] *= in_scale.y;
}

void Transform2D::translate_local(real_t in_tx, real_t in_ty) {
	translate_local(Vector2(in_tx, in_ty));
}

void Transform2D::translate_local(const Vector2 &in_translation) {
	columns[2] += basis_xform(in_translation);
}

void Transform2D::orthonormalize() {
	// Orthonormalizable check is done in Vector2 class below.
	// Gram-Schmidt Process:

	Vector2 x = columns[0];
	Vector2 y = columns[1];

	x.normalize();
	y = y - x * x.dot(y);
	y.normalize();

	columns[0] = x;
	columns[1] = y;
}

Transform2D Transform2D::orthonormalized() const {
	Transform2D ortho = *this;
	ortho.orthonormalize();
	return ortho;
}

bool Transform2D::is_conformal() const {
	// Non-flipped case.
	if (Math::is_equal_approx(columns[0][0], columns[1][1]) && Math::is_equal_approx(columns[0][1], -columns[1][0])) {
		return true;
	}
	// Flipped case.
	if (Math::is_equal_approx(columns[0][0], -columns[1][1]) && Math::is_equal_approx(columns[0][1], columns[1][0])) {
		return true;
	}
	return false;
}

bool Transform2D::is_equal_approx(const Transform2D &in_transform) const {
	return columns[0].is_equal_approx(in_transform.columns[0]) && columns[1].is_equal_approx(in_transform.columns[1]) && columns[2].is_equal_approx(in_transform.columns[2]);
}

bool Transform2D::is_same(const Transform2D &in_transform) const {
	return columns[0].is_same(in_transform.columns[0]) && columns[1].is_same(in_transform.columns[1]) && columns[2].is_same(in_transform.columns[2]);
}

bool Transform2D::is_finite() const {
	return columns[0].is_finite() && columns[1].is_finite() && columns[2].is_finite();
}

Transform2D Transform2D::looking_at(const Vector2 &in_target) const {
	Transform2D return_trans = Transform2D(get_rotation(), get_origin());
	Vector2 target_position = affine_inverse().xform(in_target);
	return_trans.set_rotation(return_trans.get_rotation() + (target_position * get_scale()).angle());
	return return_trans;
}

void Transform2D::operator*=(const Transform2D &in_transform) {
	columns[2] = xform(in_transform.columns[2]);

	real_t x0, x1, y0, y1;

	x0 = tdotx(in_transform.columns[0]);
	x1 = tdoty(in_transform.columns[0]);
	y0 = tdotx(in_transform.columns[1]);
	y1 = tdoty(in_transform.columns[1]);

	columns[0][0] = x0;
	columns[0][1] = x1;
	columns[1][0] = y0;
	columns[1][1] = y1;
}

Transform2D Transform2D::operator*(const Transform2D &in_transform) const {
	Transform2D t = *this;
	t *= in_transform;
	return t;
}

Transform2D Transform2D::scaled(const Size2 &in_scale) const {
	// Equivalent to left multiplication
	Transform2D copy = *this;
	copy.scale(in_scale);
	return copy;
}

Transform2D Transform2D::scaled_local(const Size2 &in_scale) const {
	// Equivalent to right multiplication
	return Transform2D(columns[0] * in_scale.x, columns[1] * in_scale.y, columns[2]);
}

Transform2D Transform2D::untranslated() const {
	Transform2D copy = *this;
	copy.columns[2] = Vector2();
	return copy;
}

Transform2D Transform2D::translated(const Vector2 &in_offset_arg) const {
	// Equivalent to left multiplication
	return Transform2D(columns[0], columns[1], columns[2] + in_offset_arg);
}

Transform2D Transform2D::translated_local(const Vector2 &in_offset_arg) const {
	// Equivalent to right multiplication
	return Transform2D(columns[0], columns[1], columns[2] + basis_xform(in_offset_arg));
}

Transform2D Transform2D::rotated(real_t in_angle) const {
	// Equivalent to left multiplication
	return Transform2D(in_angle, Vector2()) * (*this);
}

Transform2D Transform2D::rotated_local(real_t in_angle) const {
	// Equivalent to right multiplication
	return (*this) * Transform2D(in_angle, Vector2()); // Could be optimized, because origin transform can be skipped.
}

real_t Transform2D::determinant() const {
	return columns[0].x * columns[1].y - columns[0].y * columns[1].x;
}

Transform2D Transform2D::interpolate_with(const Transform2D &in_transform, real_t in_weight) const {
	return Transform2D(
			Math::lerp_angle(get_rotation(), in_transform.get_rotation(), in_weight),
			get_scale().lerp(in_transform.get_scale(), in_weight),
			Math::lerp_angle(get_skew(), in_transform.get_skew(), in_weight),
			get_origin().lerp(in_transform.get_origin(), in_weight));
}

Transform2D::operator String() const {
	return "[X: " + columns[0].operator String() +
			", Y: " + columns[1].operator String() +
			", O: " + columns[2].operator String() + "]";
}
