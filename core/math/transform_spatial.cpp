/**************************************************************************/
/*  transform_spatial.cpp                                                      */

#include "transform_spatial.h"

#include "core/string/ustring.h"

void Transform3D::affine_invert() {
	basis.invert();
	origin = basis.xform(-origin);
}

Transform3D Transform3D::affine_inverse() const {
	Transform3D ret = *this;
	ret.affine_invert();
	return ret;
}

void Transform3D::invert() {
	basis.transpose();
	origin = basis.xform(-origin);
}

Transform3D Transform3D::inverse() const {
	// FIXME: this function assumes the basis is a rotation matrix, with no scaling.
	// Transform3D::affine_inverse can handle matrices with scaling, so scripts should eventually use that.
	Transform3D ret = *this;
	ret.invert();
	return ret;
}

void Transform3D::rotate(const Vector3 &in_axis, real_t in_angle) {
	*this = rotated(in_axis, in_angle);
}

Transform3D Transform3D::rotated(const Vector3 &in_axis, real_t in_angle) const {
	// Equivalent to left multiplication
	Basis in_basis(in_axis, in_angle);
	return Transform3D(in_basis * basis, in_basis.xform(origin));
}

Transform3D Transform3D::rotated_local(const Vector3 &in_axis, real_t in_angle) const {
	// Equivalent to right multiplication
	Basis in_basis(in_axis, in_angle);
	return Transform3D(basis * in_basis, origin);
}

void Transform3D::rotate_basis(const Vector3 &in_axis, real_t in_angle) {
	basis.rotate(in_axis, in_angle);
}

Transform3D Transform3D::looking_at(const Vector3 &in_target, const Vector3 &in_up, bool in_use_model_front) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(origin.is_equal_approx(in_target), Transform3D(), "The transform's origin and target can't be equal.");
#endif
	Transform3D t = *this;
	t.basis = Basis::looking_at(in_target - origin, in_up, in_use_model_front);
	return t;
}

void Transform3D::set_look_at(const Vector3 &in_eye, const Vector3 &in_target, const Vector3 &in_up, bool in_use_model_front) {
#ifdef MATH_CHECKS
	RETURN_IF_MSG(in_eye.is_equal_approx(in_target), "The eye and target vectors can't be equal.");
#endif
	basis = Basis::looking_at(in_target - in_eye, in_up, in_use_model_front);
	origin = in_eye;
}

Transform3D Transform3D::interpolate_with(const Transform3D &in_transform, real_t in_c) const {
	Transform3D interp;

	Vector3 src_scale = basis.get_scale();
	Quaternion src_rot = basis.get_rotation_quaternion();
	Vector3 src_loc = origin;

	Vector3 dst_scale = in_transform.basis.get_scale();
	Quaternion dst_rot = in_transform.basis.get_rotation_quaternion();
	Vector3 dst_loc = in_transform.origin;

	interp.basis.set_quaternion_scale(src_rot.slerp(dst_rot, in_c).normalized(), src_scale.lerp(dst_scale, in_c));
	interp.origin = src_loc.lerp(dst_loc, in_c);

	return interp;
}

void Transform3D::scale(const Vector3 &in_scale) {
	basis.scale(in_scale);
	origin *= in_scale;
}

Transform3D Transform3D::scaled(const Vector3 &in_scale) const {
	// Equivalent to left multiplication
	return Transform3D(basis.scaled(in_scale), origin * in_scale);
}

Transform3D Transform3D::scaled_local(const Vector3 &in_scale) const {
	// Equivalent to right multiplication
	return Transform3D(basis.scaled_local(in_scale), origin);
}

void Transform3D::scale_basis(const Vector3 &in_scale) {
	basis.scale(in_scale);
}

void Transform3D::translate_local(real_t in_tx, real_t in_ty, real_t in_tz) {
	translate_local(Vector3(in_tx, in_ty, in_tz));
}

void Transform3D::translate_local(const Vector3 &in_translation) {
	for (int i = 0; i < 3; i++) {
		origin[i] += basis[i].dot(in_translation);
	}
}

Transform3D Transform3D::translated(const Vector3 &in_translation) const {
	// Equivalent to left multiplication
	return Transform3D(basis, origin + in_translation);
}

Transform3D Transform3D::translated_local(const Vector3 &in_translation) const {
	// Equivalent to right multiplication
	return Transform3D(basis, origin + basis.xform(in_translation));
}

void Transform3D::orthonormalize() {
	// Orthonormalizable check is done in Basis class below.
	basis.orthonormalize();
}

Transform3D Transform3D::orthonormalized() const {
	Transform3D _copy = *this;
	_copy.orthonormalize();
	return _copy;
}

void Transform3D::orthogonalize() {
	basis.orthogonalize();
}

Transform3D Transform3D::orthogonalized() const {
	Transform3D _copy = *this;
	_copy.orthogonalize();
	return _copy;
}

bool Transform3D::is_equal_approx(const Transform3D &in_transform) const {
	return basis.is_equal_approx(in_transform.basis) && origin.is_equal_approx(in_transform.origin);
}

bool Transform3D::is_same(const Transform3D &in_transform) const {
	return basis.is_same(in_transform.basis) && origin.is_same(in_transform.origin);
}

bool Transform3D::is_finite() const {
	return basis.is_finite() && origin.is_finite();
}

void Transform3D::operator*=(const Transform3D &in_transform) {
	origin = xform(in_transform.origin);
	basis *= in_transform.basis;
}

Transform3D Transform3D::operator*(const Transform3D &in_transform) const {
	Transform3D t = *this;
	t *= in_transform;
	return t;
}

Transform3D::operator String() const {
	return "[X: " + basis.get_column(0).operator String() +
			", Y: " + basis.get_column(1).operator String() +
			", Z: " + basis.get_column(2).operator String() +
			", O: " + origin.operator String() + "]";
}
