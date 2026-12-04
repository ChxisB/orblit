/**************************************************************************/
/*  transform_planar.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/math/math_funcs.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"

class String;

struct [[nodiscard]] Transform2D {
	// WARNING: The basis of Transform2D is stored differently from Basis.
	// In terms of columns array, the basis matrix looks like "on paper":
	// M = (columns[0][0] columns[1][0])
	//     (columns[0][1] columns[1][1])
	// This is such that the columns, which can be interpreted as basis vectors
	// of the coordinate system "painted" on the object, can be accessed as columns[i].
	// NOTE: This is the opposite of the indices in mathematical texts,
	// meaning: $M_{12}$ in a math book corresponds to columns[1][0] here.
	// This requires additional care when working with explicit indices.
	// See https://en.wikipedia.org/wiki/Row-_and_column-major_order for further reading.

	// WARNING: Be aware that unlike 3D code, 2D code uses a left-handed coordinate system:
	// Y-axis points down, and angle is measure from +X to +Y in a clockwise-fashion.

	static const Transform2D FLIP_X;
	static const Transform2D FLIP_Y;

	Vector2 columns[3] = {
		{ 1, 0 },
		{ 0, 1 },
		{ 0, 0 },
	};

	_FORCE_INLINE_ real_t tdotx(const Vector2 &in_v_arg) const { return columns[0][0] * in_v_arg.x + columns[1][0] * in_v_arg.y; }
	_FORCE_INLINE_ real_t tdoty(const Vector2 &in_v_arg) const { return columns[0][1] * in_v_arg.x + columns[1][1] * in_v_arg.y; }

	constexpr const Vector2 &operator[](int in_idx_arg) const { return columns[in_idx_arg]; }
	constexpr Vector2 &operator[](int in_idx_arg) { return columns[in_idx_arg]; }

	void invert();
	Transform2D inverse() const;

	void affine_invert();
	Transform2D affine_inverse() const;

	void set_rotation(real_t in_rot);
	real_t get_rotation() const;
	real_t get_skew() const;
	void set_skew(real_t in_angle);
	_FORCE_INLINE_ void set_rotation_and_scale(real_t in_rot, const Size2 &in_scale);
	_FORCE_INLINE_ void set_rotation_scale_and_skew(real_t in_rot, const Size2 &in_scale, real_t in_skew);
	void rotate(real_t in_angle);

	void scale(const Size2 &in_scale);
	void scale_basis(const Size2 &in_scale);
	void translate_local(real_t in_tx, real_t in_ty);
	void translate_local(const Vector2 &in_translation);

	real_t determinant() const;

	Size2 get_scale() const;
	void set_scale(const Size2 &in_scale);

	_FORCE_INLINE_ const Vector2 &get_origin() const { return columns[2]; }
	_FORCE_INLINE_ void set_origin(const Vector2 &in_origin) { columns[2] = in_origin; }

	Transform2D scaled(const Size2 &in_scale) const;
	Transform2D scaled_local(const Size2 &in_scale) const;
	Transform2D translated(const Vector2 &in_offset_arg) const;
	Transform2D translated_local(const Vector2 &in_offset_arg) const;
	Transform2D rotated(real_t in_angle) const;
	Transform2D rotated_local(real_t in_angle) const;

	Transform2D untranslated() const;

	void orthonormalize();
	Transform2D orthonormalized() const;
	bool is_conformal() const;
	bool is_equal_approx(const Transform2D &in_transform) const;
	bool is_same(const Transform2D &in_transform) const;
	bool is_finite() const;

	Transform2D looking_at(const Vector2 &in_target) const;

	constexpr bool operator==(const Transform2D &in_transform) const;
	constexpr bool operator!=(const Transform2D &in_transform) const;

	void operator*=(const Transform2D &in_transform);
	Transform2D operator*(const Transform2D &in_transform) const;
	constexpr void operator*=(real_t in_val);
	constexpr Transform2D operator*(real_t in_val) const;
	constexpr void operator/=(real_t in_val);
	constexpr Transform2D operator/(real_t in_val) const;

	Transform2D interpolate_with(const Transform2D &in_transform, real_t in_c) const;

	_FORCE_INLINE_ Vector2 basis_xform(const Vector2 &in_vec_arg) const;
	_FORCE_INLINE_ Vector2 basis_xform_inv(const Vector2 &in_vec_arg) const;
	_FORCE_INLINE_ Vector2 xform(const Vector2 &in_vec_arg) const;
	_FORCE_INLINE_ Vector2 xform_inv(const Vector2 &in_vec_arg) const;
	_FORCE_INLINE_ Rect2 xform(const Rect2 &in_rect_arg) const;
	_FORCE_INLINE_ Rect2 xform_inv(const Rect2 &in_rect_arg) const;
	_FORCE_INLINE_ Vector<Vector2> xform(const Vector<Vector2> &in_array) const;
	_FORCE_INLINE_ Vector<Vector2> xform_inv(const Vector<Vector2> &in_array) const;

	explicit operator String() const;

	constexpr Transform2D(real_t in_xx, real_t in_xy, real_t in_yx, real_t in_yy, real_t in_ox, real_t in_oy) :
			columns{
				{ in_xx, in_xy },
				{ in_yx, in_yy },
				{ in_ox, in_oy },
			} {}

	constexpr Transform2D(const Vector2 &in_x_arg, const Vector2 &in_y_arg, const Vector2 &in_origin) :
			columns{ in_x_arg, in_y_arg, in_origin } {}

	Transform2D(real_t in_rot, const Vector2 &in_pos_arg);

	Transform2D(real_t in_rot, const Size2 &in_scale, real_t in_skew, const Vector2 &in_pos_arg);

	Transform2D() = default;
};

inline constexpr Transform2D Transform2D::FLIP_X = { { -1, 0 }, { 0, 1 }, { 0, 0 } };
inline constexpr Transform2D Transform2D::FLIP_Y = { { 1, 0 }, { 0, -1 }, { 0, 0 } };

constexpr bool Transform2D::operator==(const Transform2D &in_transform) const {
	for (int i = 0; i < 3; i++) {
		if (columns[i] != in_transform.columns[i]) {
			return false;
		}
	}

	return true;
}

constexpr bool Transform2D::operator!=(const Transform2D &in_transform) const {
	for (int i = 0; i < 3; i++) {
		if (columns[i] != in_transform.columns[i]) {
			return true;
		}
	}

	return false;
}

constexpr void Transform2D::operator*=(real_t in_val) {
	columns[0] *= in_val;
	columns[1] *= in_val;
	columns[2] *= in_val;
}

constexpr Transform2D Transform2D::operator*(real_t in_val) const {
	Transform2D ret(*this);
	ret *= in_val;
	return ret;
}

constexpr void Transform2D::operator/=(real_t in_val) {
	columns[0] /= in_val;
	columns[1] /= in_val;
	columns[2] /= in_val;
}

constexpr Transform2D Transform2D::operator/(real_t in_val) const {
	Transform2D ret(*this);
	ret /= in_val;
	return ret;
}

Vector2 Transform2D::basis_xform(const Vector2 &in_vec_arg) const {
	return Vector2(
			tdotx(in_vec_arg),
			tdoty(in_vec_arg));
}

Vector2 Transform2D::basis_xform_inv(const Vector2 &in_vec_arg) const {
	return Vector2(
			columns[0].dot(in_vec_arg),
			columns[1].dot(in_vec_arg));
}

Vector2 Transform2D::xform(const Vector2 &in_vec_arg) const {
	return Vector2(
				   tdotx(in_vec_arg),
				   tdoty(in_vec_arg)) +
			columns[2];
}

Vector2 Transform2D::xform_inv(const Vector2 &in_vec_arg) const {
	Vector2 v = in_vec_arg - columns[2];

	return Vector2(
			columns[0].dot(v),
			columns[1].dot(v));
}

Rect2 Transform2D::xform(const Rect2 &in_rect_arg) const {
	Vector2 x = columns[0] * in_rect_arg.size.x;
	Vector2 y = columns[1] * in_rect_arg.size.y;
	Vector2 pos = xform(in_rect_arg.position);

	Rect2 new_rect;
	new_rect.position = pos;
	new_rect.expand_to(pos + x);
	new_rect.expand_to(pos + y);
	new_rect.expand_to(pos + x + y);
	return new_rect;
}

void Transform2D::set_rotation_and_scale(real_t in_rot, const Size2 &in_scale) {
	columns[0][0] = Math::cos(in_rot) * in_scale.x;
	columns[1][1] = Math::cos(in_rot) * in_scale.y;
	columns[1][0] = -Math::sin(in_rot) * in_scale.y;
	columns[0][1] = Math::sin(in_rot) * in_scale.x;
}

void Transform2D::set_rotation_scale_and_skew(real_t in_rot, const Size2 &in_scale, real_t in_skew) {
	columns[0][0] = Math::cos(in_rot) * in_scale.x;
	columns[1][1] = Math::cos(in_rot + in_skew) * in_scale.y;
	columns[1][0] = -Math::sin(in_rot + in_skew) * in_scale.y;
	columns[0][1] = Math::sin(in_rot) * in_scale.x;
}

Rect2 Transform2D::xform_inv(const Rect2 &in_rect_arg) const {
	Vector2 ends[4] = {
		xform_inv(in_rect_arg.position),
		xform_inv(Vector2(in_rect_arg.position.x, in_rect_arg.position.y + in_rect_arg.size.y)),
		xform_inv(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y + in_rect_arg.size.y)),
		xform_inv(Vector2(in_rect_arg.position.x + in_rect_arg.size.x, in_rect_arg.position.y))
	};

	Rect2 new_rect;
	new_rect.position = ends[0];
	new_rect.expand_to(ends[1]);
	new_rect.expand_to(ends[2]);
	new_rect.expand_to(ends[3]);

	return new_rect;
}

Vector<Vector2> Transform2D::xform(const Vector<Vector2> &in_array) const {
	Vector<Vector2> array;
	array.resize(in_array.size());

	const Vector2 *r = in_array.ptr();
	Vector2 *w = array.ptrw();

	for (int i = 0; i < in_array.size(); ++i) {
		w[i] = xform(r[i]);
	}
	return array;
}

Vector<Vector2> Transform2D::xform_inv(const Vector<Vector2> &in_array) const {
	Vector<Vector2> array;
	array.resize(in_array.size());

	const Vector2 *r = in_array.ptr();
	Vector2 *w = array.ptrw();

	for (int i = 0; i < in_array.size(); ++i) {
		w[i] = xform_inv(r[i]);
	}
	return array;
}
