/**************************************************************************/
/*  transform_spatial.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/math/aabb.h"
#include "core/math/basis.h"
#include "core/math/plane.h"

struct [[nodiscard]] Transform3D {
	static const Transform3D FLIP_X;
	static const Transform3D FLIP_Y;
	static const Transform3D FLIP_Z;

	Basis basis;
	Vector3 origin;

	void invert();
	Transform3D inverse() const;

	void affine_invert();
	Transform3D affine_inverse() const;

	Transform3D rotated(const Vector3 &in_axis, real_t in_angle) const;
	Transform3D rotated_local(const Vector3 &in_axis, real_t in_angle) const;

	void rotate(const Vector3 &in_axis, real_t in_angle);
	void rotate_basis(const Vector3 &in_axis, real_t in_angle);

	void set_look_at(const Vector3 &in_eye, const Vector3 &in_target, const Vector3 &in_up = Vector3::UP, bool in_use_model_front = false);
	Transform3D looking_at(const Vector3 &in_target, const Vector3 &in_up = Vector3::UP, bool in_use_model_front = false) const;

	void scale(const Vector3 &in_scale);
	Transform3D scaled(const Vector3 &in_scale) const;
	Transform3D scaled_local(const Vector3 &in_scale) const;
	void scale_basis(const Vector3 &in_scale);
	void translate_local(real_t in_tx, real_t in_ty, real_t in_tz);
	void translate_local(const Vector3 &in_translation);
	Transform3D translated(const Vector3 &in_translation) const;
	Transform3D translated_local(const Vector3 &in_translation) const;

	const Basis &get_basis() const { return basis; }
	void set_basis(const Basis &in_basis) { basis = in_basis; }

	const Vector3 &get_origin() const { return origin; }
	void set_origin(const Vector3 &in_origin) { origin = in_origin; }

	void orthonormalize();
	Transform3D orthonormalized() const;
	void orthogonalize();
	Transform3D orthogonalized() const;
	bool is_equal_approx(const Transform3D &in_transform) const;
	bool is_same(const Transform3D &in_transform) const;
	bool is_finite() const;

	constexpr bool operator==(const Transform3D &in_transform) const;
	constexpr bool operator!=(const Transform3D &in_transform) const;

	_FORCE_INLINE_ Vector3 xform(const Vector3 &in_vector) const;
	_FORCE_INLINE_ AABB xform(const AABB &in_aabb_arg) const;
	_FORCE_INLINE_ Vector<Vector3> xform(const Vector<Vector3> &in_array) const;

	// NOTE: These are UNSAFE with non-uniform scaling, and will produce incorrect results.
	// They use the transpose.
	// For safe inverse transforms, xform by the affine_inverse.
	_FORCE_INLINE_ Vector3 xform_inv(const Vector3 &in_vector) const;
	_FORCE_INLINE_ AABB xform_inv(const AABB &in_aabb_arg) const;
	_FORCE_INLINE_ Vector<Vector3> xform_inv(const Vector<Vector3> &in_array) const;

	// Safe with non-uniform scaling (uses affine_inverse).
	_FORCE_INLINE_ Plane xform(const Plane &in_plane) const;
	_FORCE_INLINE_ Plane xform_inv(const Plane &in_plane) const;

	// These fast versions use precomputed affine inverse, and should be used in bottleneck areas where
	// multiple planes are to be transformed.
	_FORCE_INLINE_ Plane xform_fast(const Plane &in_plane, const Basis &in_basis_inverse_transpose) const;
	static _FORCE_INLINE_ Plane xform_inv_fast(const Plane &in_plane, const Transform3D &in_inverse, const Basis &in_basis_transpose);

	void operator*=(const Transform3D &in_transform);
	Transform3D operator*(const Transform3D &in_transform) const;
	constexpr void operator*=(real_t in_val);
	constexpr Transform3D operator*(real_t in_val) const;
	constexpr void operator/=(real_t in_val);
	constexpr Transform3D operator/(real_t in_val) const;

	Transform3D interpolate_with(const Transform3D &in_transform, real_t in_c) const;

	_FORCE_INLINE_ Transform3D inverse_xform(const Transform3D &in_transform) const {
		Vector3 v = in_transform.origin - origin;
		return Transform3D(basis.transpose_xform(in_transform.basis),
				basis.xform(v));
	}

	void set(real_t in_xx, real_t in_xy, real_t in_xz, real_t in_yx, real_t in_yy, real_t in_yz, real_t in_zx, real_t in_zy, real_t in_zz, real_t in_tx, real_t in_ty, real_t in_tz) {
		basis.set(in_xx, in_xy, in_xz, in_yx, in_yy, in_yz, in_zx, in_zy, in_zz);
		origin.x = in_tx;
		origin.y = in_ty;
		origin.z = in_tz;
	}

	explicit operator String() const;

	Transform3D() = default;
	constexpr Transform3D(const Basis &in_basis, const Vector3 &in_origin = Vector3()) :
			basis(in_basis),
			origin(in_origin) {}
	constexpr Transform3D(const Vector3 &in_x_arg, const Vector3 &in_y_arg, const Vector3 &in_z, const Vector3 &in_origin) :
			basis(in_x_arg, in_y_arg, in_z),
			origin(in_origin) {}
	constexpr Transform3D(real_t in_xx, real_t in_xy, real_t in_xz, real_t in_yx, real_t in_yy, real_t in_yz, real_t in_zx, real_t in_zy, real_t in_zz, real_t in_ox, real_t in_oy, real_t in_oz) :
			basis(in_xx, in_xy, in_xz, in_yx, in_yy, in_yz, in_zx, in_zy, in_zz),
			origin(in_ox, in_oy, in_oz) {}
};

inline constexpr Transform3D Transform3D::FLIP_X = { Basis::FLIP_X };
inline constexpr Transform3D Transform3D::FLIP_Y = { Basis::FLIP_Y };
inline constexpr Transform3D Transform3D::FLIP_Z = { Basis::FLIP_Z };

constexpr bool Transform3D::operator==(const Transform3D &in_transform) const {
	return (basis == in_transform.basis && origin == in_transform.origin);
}

constexpr bool Transform3D::operator!=(const Transform3D &in_transform) const {
	return (basis != in_transform.basis || origin != in_transform.origin);
}

constexpr void Transform3D::operator*=(real_t in_val) {
	origin *= in_val;
	basis *= in_val;
}

constexpr Transform3D Transform3D::operator*(real_t in_val) const {
	Transform3D ret(*this);
	ret *= in_val;
	return ret;
}

constexpr void Transform3D::operator/=(real_t in_val) {
	basis /= in_val;
	origin /= in_val;
}

constexpr Transform3D Transform3D::operator/(real_t in_val) const {
	Transform3D ret(*this);
	ret /= in_val;
	return ret;
}

_FORCE_INLINE_ Vector3 Transform3D::xform(const Vector3 &in_vector) const {
	return Vector3(
			basis[0].dot(in_vector) + origin.x,
			basis[1].dot(in_vector) + origin.y,
			basis[2].dot(in_vector) + origin.z);
}

_FORCE_INLINE_ Vector3 Transform3D::xform_inv(const Vector3 &in_vector) const {
	Vector3 v = in_vector - origin;

	return Vector3(
			(basis.rows[0][0] * v.x) + (basis.rows[1][0] * v.y) + (basis.rows[2][0] * v.z),
			(basis.rows[0][1] * v.x) + (basis.rows[1][1] * v.y) + (basis.rows[2][1] * v.z),
			(basis.rows[0][2] * v.x) + (basis.rows[1][2] * v.y) + (basis.rows[2][2] * v.z));
}

// Neither the plane regular xform or xform_inv are particularly efficient,
// as they do a basis inverse. For xforming a large number
// of planes it is better to pre-calculate the inverse transpose basis once
// and reuse it for each plane, by using the 'fast' version of the functions.
_FORCE_INLINE_ Plane Transform3D::xform(const Plane &in_plane) const {
	Basis b = basis.inverse();
	b.transpose();
	return xform_fast(in_plane, b);
}

_FORCE_INLINE_ Plane Transform3D::xform_inv(const Plane &in_plane) const {
	Transform3D inv = affine_inverse();
	Basis basis_transpose = basis.transposed();
	return xform_inv_fast(in_plane, inv, basis_transpose);
}

_FORCE_INLINE_ AABB Transform3D::xform(const AABB &in_aabb_arg) const {
	/* https://dev.theomader.com/transform-bounding-boxes/ */
	Vector3 min = in_aabb_arg.position;
	Vector3 max = in_aabb_arg.position + in_aabb_arg.size;
	Vector3 tmin, tmax;
	for (int i = 0; i < 3; i++) {
		tmin[i] = tmax[i] = origin[i];
		for (int j = 0; j < 3; j++) {
			real_t e = basis[i][j] * min[j];
			real_t f = basis[i][j] * max[j];
			if (e < f) {
				tmin[i] += e;
				tmax[i] += f;
			} else {
				tmin[i] += f;
				tmax[i] += e;
			}
		}
	}
	AABB out_aabb;
	out_aabb.position = tmin;
	out_aabb.size = tmax - tmin;
	return out_aabb;
}

_FORCE_INLINE_ AABB Transform3D::xform_inv(const AABB &in_aabb_arg) const {
	/* define vertices */
	Vector3 vertices[8] = {
		Vector3(in_aabb_arg.position.x + in_aabb_arg.size.x, in_aabb_arg.position.y + in_aabb_arg.size.y, in_aabb_arg.position.z + in_aabb_arg.size.z),
		Vector3(in_aabb_arg.position.x + in_aabb_arg.size.x, in_aabb_arg.position.y + in_aabb_arg.size.y, in_aabb_arg.position.z),
		Vector3(in_aabb_arg.position.x + in_aabb_arg.size.x, in_aabb_arg.position.y, in_aabb_arg.position.z + in_aabb_arg.size.z),
		Vector3(in_aabb_arg.position.x + in_aabb_arg.size.x, in_aabb_arg.position.y, in_aabb_arg.position.z),
		Vector3(in_aabb_arg.position.x, in_aabb_arg.position.y + in_aabb_arg.size.y, in_aabb_arg.position.z + in_aabb_arg.size.z),
		Vector3(in_aabb_arg.position.x, in_aabb_arg.position.y + in_aabb_arg.size.y, in_aabb_arg.position.z),
		Vector3(in_aabb_arg.position.x, in_aabb_arg.position.y, in_aabb_arg.position.z + in_aabb_arg.size.z),
		Vector3(in_aabb_arg.position.x, in_aabb_arg.position.y, in_aabb_arg.position.z)
	};

	AABB ret;

	ret.position = xform_inv(vertices[0]);

	for (int i = 1; i < 8; i++) {
		ret.expand_to(xform_inv(vertices[i]));
	}

	return ret;
}

Vector<Vector3> Transform3D::xform(const Vector<Vector3> &in_array) const {
	Vector<Vector3> array;
	array.resize(in_array.size());

	const Vector3 *r = in_array.ptr();
	Vector3 *w = array.ptrw();

	for (int i = 0; i < in_array.size(); ++i) {
		w[i] = xform(r[i]);
	}
	return array;
}

Vector<Vector3> Transform3D::xform_inv(const Vector<Vector3> &in_array) const {
	Vector<Vector3> array;
	array.resize(in_array.size());

	const Vector3 *r = in_array.ptr();
	Vector3 *w = array.ptrw();

	for (int i = 0; i < in_array.size(); ++i) {
		w[i] = xform_inv(r[i]);
	}
	return array;
}

_FORCE_INLINE_ Plane Transform3D::xform_fast(const Plane &in_plane, const Basis &in_basis_inverse_transpose) const {
	// Transform a single point on the plane.
	Vector3 point = in_plane.normal * in_plane.d;
	point = xform(point);

	// Use inverse transpose for correct normals with non-uniform scaling.
	Vector3 normal = in_basis_inverse_transpose.xform(in_plane.normal);
	normal.normalize();

	real_t d = normal.dot(point);
	return Plane(normal, d);
}

_FORCE_INLINE_ Plane Transform3D::xform_inv_fast(const Plane &in_plane, const Transform3D &in_inverse, const Basis &in_basis_transpose) {
	// Transform a single point on the plane.
	Vector3 point = in_plane.normal * in_plane.d;
	point = in_inverse.xform(point);

	// Note that instead of precalculating the transpose, an alternative
	// would be to use the transpose for the basis transform.
	// However that would be less SIMD friendly (requiring a swizzle).
	// So the cost is one extra precalced value in the calling code.
	// This is probably worth it, as this could be used in bottleneck areas. And
	// where it is not a bottleneck, the non-fast method is fine.

	// Use transpose for correct normals with non-uniform scaling.
	Vector3 normal = in_basis_transpose.xform(in_plane.normal);
	normal.normalize();

	real_t d = normal.dot(point);
	return Plane(normal, d);
}
