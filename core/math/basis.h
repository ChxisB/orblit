/**************************************************************************/
/*  basis.h                                                               */

#pragma once

#include "core/math/quaternion.h"
#include "core/math/vector3.h"

struct [[nodiscard]] Basis {
	// Mirrors across the plane perpendicular to one axis.
	static const Basis FLIP_X;
	static const Basis FLIP_Y;
	static const Basis FLIP_Z;

	// The matrix is stored by rows. The identity is the default value.
	Vector3 rows[3] = {
		Vector3(1, 0, 0),
		Vector3(0, 1, 0),
		Vector3(0, 0, 1)
	};

	constexpr const Vector3 &operator[](int in_row_arg) const {
		return rows[in_row_arg];
	}
	constexpr Vector3 &operator[](int in_row_arg) {
		return rows[in_row_arg];
	}

	// Inverts or transposes this matrix in place.
	void invert();
	void transpose();

	// Same as above, but returns a new matrix and leaves this one alone.
	Basis inverse() const;
	Basis transposed() const;

	// The signed volume of the unit cube after this matrix has been applied to it.
	_FORCE_INLINE_ real_t determinant() const;

	// Turns by an angle in radians around a unit axis. The turn is applied after the current matrix.
	void rotate(const Vector3 &in_axis, real_t in_angle);
	Basis rotated(const Vector3 &in_axis, real_t in_angle) const;

	// The same turn, but around an axis given in this matrix's own frame.
	void rotate_local(const Vector3 &in_axis, real_t in_angle);
	Basis rotated_local(const Vector3 &in_axis, real_t in_angle) const;

	// Turns by Euler angles in radians, composed in the given order.
	void rotate(const Vector3 &in_euler, EulerOrder in_order_arg = EulerOrder::YXZ);
	Basis rotated(const Vector3 &in_euler, EulerOrder in_order_arg = EulerOrder::YXZ) const;

	// Turns by the rotation a quaternion stands for.
	void rotate(const Quaternion &in_quaternion);
	Basis rotated(const Quaternion &in_quaternion) const;

	// These getters read the rotation part only, so a scale or a mirror does not disturb the result.
	Vector3 get_euler_normalized(EulerOrder in_order_arg = EulerOrder::YXZ) const;
	void get_rotation_axis_angle(Vector3 &in_axis, real_t &in_angle) const;
	void get_rotation_axis_angle_local(Vector3 &in_axis, real_t &in_angle) const;
	Quaternion get_rotation_quaternion() const;

	// Turns the matrix so that the start direction ends up pointing along the end direction.
	void rotate_to_align(Vector3 in_start_direction, Vector3 in_end_direction);

	// Splits the matrix into a rotation or reflection (written to the output) and a positive scale (returned).
	Vector3 rotref_posscale_decomposition(Basis &out_rotref) const;

	// Euler angles in radians. The matrix must be a pure rotation. set_euler and from_euler go the other way.
	Vector3 get_euler(EulerOrder in_order_arg = EulerOrder::YXZ) const;
	void set_euler(const Vector3 &in_euler, EulerOrder in_order_arg = EulerOrder::YXZ);
	static Basis from_euler(const Vector3 &in_euler, EulerOrder in_order_arg = EulerOrder::YXZ) {
		Basis b;
		b.set_euler(in_euler, in_order_arg);
		return b;
	}

	// The matrix must be a pure rotation. Use get_rotation_quaternion() when it may carry scale.
	Quaternion get_quaternion() const;
	void set_quaternion(const Quaternion &in_quaternion);

	// Axis and angle of the turn. Scaled matrices are accepted.
	void get_axis_angle(Vector3 &out_axis, real_t &out_angle) const;
	void set_axis_angle(const Vector3 &in_axis, real_t in_angle);

	// Scales along the global axes, which multiplies each row.
	void scale(const Vector3 &in_scale);
	Basis scaled(const Vector3 &in_scale) const;

	// Scales along this matrix's own axes, which multiplies each column.
	void scale_local(const Vector3 &in_scale);
	Basis scaled_local(const Vector3 &in_scale) const;

	// Scales along the axes of the orthonormalized matrix, so a skewed matrix stays consistent.
	void scale_orthogonal(const Vector3 &in_scale);
	Basis scaled_orthogonal(const Vector3 &in_scale) const;
	// The mean of the three row lengths.
	real_t get_uniform_scale() const;

	// Per axis scale. get_scale reads the column lengths and gives a mirrored matrix a negative scale.
	// get_scale_abs never has a sign. get_scale_global reads the row lengths instead of the columns.
	Vector3 get_scale() const;
	Vector3 get_scale_abs() const;
	Vector3 get_scale_global() const;

	// Rebuild the matrix from a rotation and a scale. The scale is applied before the turn.
	void set_axis_angle_scale(const Vector3 &in_axis, real_t in_angle, const Vector3 &in_scale);
	void set_euler_scale(const Vector3 &in_euler, const Vector3 &in_scale, EulerOrder in_order_arg = EulerOrder::YXZ);
	void set_quaternion_scale(const Quaternion &in_quaternion, const Vector3 &in_scale);

	// Dot product of a vector with one column of the matrix.
	_FORCE_INLINE_ real_t tdotx(const Vector3 &in_v_arg) const {
		return rows[0][0] * in_v_arg[0] + rows[1][0] * in_v_arg[1] + rows[2][0] * in_v_arg[2];
	}
	_FORCE_INLINE_ real_t tdoty(const Vector3 &in_v_arg) const {
		return rows[0][1] * in_v_arg[0] + rows[1][1] * in_v_arg[1] + rows[2][1] * in_v_arg[2];
	}
	_FORCE_INLINE_ real_t tdotz(const Vector3 &in_v_arg) const {
		return rows[0][2] * in_v_arg[0] + rows[1][2] * in_v_arg[1] + rows[2][2] * in_v_arg[2];
	}

	// Comparison within a tolerance, comparison element by element, and a test for infinite or NaN elements.
	bool is_equal_approx(const Basis &in_basis) const;
	bool is_same(const Basis &in_basis) const;
	bool is_finite() const;

	constexpr bool operator==(const Basis &in_matrix) const;
	constexpr bool operator!=(const Basis &in_matrix) const;

	_FORCE_INLINE_ Vector3 xform(const Vector3 &in_vector) const;
	_FORCE_INLINE_ Vector3 xform_inv(const Vector3 &in_vector) const;
	_FORCE_INLINE_ void operator*=(const Basis &in_matrix);
	_FORCE_INLINE_ Basis operator*(const Basis &in_matrix) const;
	constexpr void operator+=(const Basis &in_matrix);
	constexpr Basis operator+(const Basis &in_matrix) const;
	constexpr void operator-=(const Basis &in_matrix);
	constexpr Basis operator-(const Basis &in_matrix) const;
	constexpr void operator*=(real_t in_val);
	constexpr Basis operator*(real_t in_val) const;
	constexpr void operator/=(real_t in_val);
	constexpr Basis operator/(real_t in_val) const;

	// Shape tests. Orthogonal: axes at right angles. Orthonormal: also of length one.
	// Conformal: at right angles and all the same length. Rotation: conformal with a determinant of one.
	bool is_orthogonal() const;
	bool is_orthonormal() const;
	bool is_conformal() const;
	bool is_diagonal() const;
	bool is_rotation() const;

	// Blends two matrices. lerp mixes the elements. slerp turns smoothly and mixes the scales on their own.
	Basis lerp(const Basis &in_to, real_t in_weight) const;
	Basis slerp(const Basis &in_to, real_t in_weight) const;
	// Rotates nine spherical harmonics coefficients (bands 0 to 2) by this matrix.
	void rotate_sh(real_t *in_values_arg);

	explicit operator String() const;

	/* create / set */

	_FORCE_INLINE_ void set(real_t in_xx, real_t in_xy, real_t in_xz, real_t in_yx, real_t in_yy, real_t in_yz, real_t in_zx, real_t in_zy, real_t in_zz) {
		rows[0][0] = in_xx;
		rows[0][1] = in_xy;
		rows[0][2] = in_xz;
		rows[1][0] = in_yx;
		rows[1][1] = in_yy;
		rows[1][2] = in_yz;
		rows[2][0] = in_zx;
		rows[2][1] = in_zy;
		rows[2][2] = in_zz;
	}
	_FORCE_INLINE_ void set_columns(const Vector3 &in_x_arg, const Vector3 &in_y_arg, const Vector3 &in_z) {
		set_column(0, in_x_arg);
		set_column(1, in_y_arg);
		set_column(2, in_z);
	}

	_FORCE_INLINE_ Vector3 get_column(int in_index) const {
		// Get actual basis axis column (we store transposed as rows for performance).
		return Vector3(rows[0][in_index], rows[1][in_index], rows[2][in_index]);
	}

	_FORCE_INLINE_ void set_column(int in_index, const Vector3 &in_value) {
		// Set actual basis axis column (we store transposed as rows for performance).
		rows[0][in_index] = in_value.x;
		rows[1][in_index] = in_value.y;
		rows[2][in_index] = in_value.z;
	}

	_FORCE_INLINE_ Vector3 get_main_diagonal() const {
		return Vector3(rows[0][0], rows[1][1], rows[2][2]);
	}

	_FORCE_INLINE_ void set_zero() {
		rows[0].zero();
		rows[1].zero();
		rows[2].zero();
	}

	_FORCE_INLINE_ Basis transpose_xform(const Basis &in_m) const {
		return Basis(
				rows[0].x * in_m[0].x + rows[1].x * in_m[1].x + rows[2].x * in_m[2].x,
				rows[0].x * in_m[0].y + rows[1].x * in_m[1].y + rows[2].x * in_m[2].y,
				rows[0].x * in_m[0].z + rows[1].x * in_m[1].z + rows[2].x * in_m[2].z,
				rows[0].y * in_m[0].x + rows[1].y * in_m[1].x + rows[2].y * in_m[2].x,
				rows[0].y * in_m[0].y + rows[1].y * in_m[1].y + rows[2].y * in_m[2].y,
				rows[0].y * in_m[0].z + rows[1].y * in_m[1].z + rows[2].y * in_m[2].z,
				rows[0].z * in_m[0].x + rows[1].z * in_m[1].x + rows[2].z * in_m[2].x,
				rows[0].z * in_m[0].y + rows[1].z * in_m[1].y + rows[2].z * in_m[2].y,
				rows[0].z * in_m[0].z + rows[1].z * in_m[1].z + rows[2].z * in_m[2].z);
	}
	constexpr Basis(real_t in_xx, real_t in_xy, real_t in_xz, real_t in_yx, real_t in_yy, real_t in_yz, real_t in_zx, real_t in_zy, real_t in_zz) :
			rows{
				{ in_xx, in_xy, in_xz },
				{ in_yx, in_yy, in_yz },
				{ in_zx, in_zy, in_zz },
			} {}

	// Orthonormalize gives perpendicular axes of length one. Orthogonalize gives perpendicular axes that keep their scale.
	void orthonormalize();
	Basis orthonormalized() const;

	void orthogonalize();
	Basis orthogonalized() const;

#ifdef MATH_CHECKS
	bool is_symmetric() const;
#endif
	// Jacobi iteration on a symmetric matrix. This matrix becomes diagonal and the rotation that did it is returned.
	Basis diagonalize();

	operator Quaternion() const { return get_quaternion(); }

	// A rotation that aims the -Z axis at the target, or +Z when the model front is wanted. Up picks the roll.
	static Basis looking_at(const Vector3 &in_target, const Vector3 &in_up = Vector3::UP, bool in_use_model_front = false);

	Basis(const Quaternion &in_quaternion) { set_quaternion(in_quaternion); }
	Basis(const Quaternion &in_quaternion, const Vector3 &in_scale) { set_quaternion_scale(in_quaternion, in_scale); }

	Basis(const Vector3 &in_axis, real_t in_angle) { set_axis_angle(in_axis, in_angle); }
	Basis(const Vector3 &in_axis, real_t in_angle, const Vector3 &in_scale) { set_axis_angle_scale(in_axis, in_angle, in_scale); }
	// A matrix with the scale on the diagonal.
	static Basis from_scale(const Vector3 &in_scale);

	constexpr Basis(const Vector3 &in_x_axis, const Vector3 &in_y_axis, const Vector3 &in_z_axis) :
			rows{
				{ in_x_axis.x, in_y_axis.x, in_z_axis.x },
				{ in_x_axis.y, in_y_axis.y, in_z_axis.y },
				{ in_x_axis.z, in_y_axis.z, in_z_axis.z },
			} {}

	Basis() = default;

private:
	// Resets the matrix to a pure scale: the scale on the diagonal and zero everywhere else.
	void set_pure_scale(const Vector3 &in_scale);
};

inline constexpr Basis Basis::FLIP_X = { { -1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
inline constexpr Basis Basis::FLIP_Y = { { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, 1 } };
inline constexpr Basis Basis::FLIP_Z = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } };

constexpr bool Basis::operator==(const Basis &in_matrix) const {
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			if (rows[i][j] != in_matrix.rows[i][j]) {
				return false;
			}
		}
	}

	return true;
}

constexpr bool Basis::operator!=(const Basis &in_matrix) const {
	return (!(*this == in_matrix));
}

_FORCE_INLINE_ void Basis::operator*=(const Basis &in_matrix) {
	set(
			in_matrix.tdotx(rows[0]), in_matrix.tdoty(rows[0]), in_matrix.tdotz(rows[0]),
			in_matrix.tdotx(rows[1]), in_matrix.tdoty(rows[1]), in_matrix.tdotz(rows[1]),
			in_matrix.tdotx(rows[2]), in_matrix.tdoty(rows[2]), in_matrix.tdotz(rows[2]));
}

_FORCE_INLINE_ Basis Basis::operator*(const Basis &in_matrix) const {
	return Basis(
			in_matrix.tdotx(rows[0]), in_matrix.tdoty(rows[0]), in_matrix.tdotz(rows[0]),
			in_matrix.tdotx(rows[1]), in_matrix.tdoty(rows[1]), in_matrix.tdotz(rows[1]),
			in_matrix.tdotx(rows[2]), in_matrix.tdoty(rows[2]), in_matrix.tdotz(rows[2]));
}

constexpr void Basis::operator+=(const Basis &in_matrix) {
	rows[0] += in_matrix.rows[0];
	rows[1] += in_matrix.rows[1];
	rows[2] += in_matrix.rows[2];
}

constexpr Basis Basis::operator+(const Basis &in_matrix) const {
	Basis ret(*this);
	ret += in_matrix;
	return ret;
}

constexpr void Basis::operator-=(const Basis &in_matrix) {
	rows[0] -= in_matrix.rows[0];
	rows[1] -= in_matrix.rows[1];
	rows[2] -= in_matrix.rows[2];
}

constexpr Basis Basis::operator-(const Basis &in_matrix) const {
	Basis ret(*this);
	ret -= in_matrix;
	return ret;
}

constexpr void Basis::operator*=(real_t in_val) {
	rows[0] *= in_val;
	rows[1] *= in_val;
	rows[2] *= in_val;
}

constexpr Basis Basis::operator*(real_t in_val) const {
	Basis ret(*this);
	ret *= in_val;
	return ret;
}

constexpr void Basis::operator/=(real_t in_val) {
	rows[0] /= in_val;
	rows[1] /= in_val;
	rows[2] /= in_val;
}

constexpr Basis Basis::operator/(real_t in_val) const {
	Basis ret(*this);
	ret /= in_val;
	return ret;
}

Vector3 Basis::xform(const Vector3 &in_vector) const {
	return Vector3(
			rows[0].dot(in_vector),
			rows[1].dot(in_vector),
			rows[2].dot(in_vector));
}

Vector3 Basis::xform_inv(const Vector3 &in_vector) const {
	return Vector3(
			(rows[0][0] * in_vector.x) + (rows[1][0] * in_vector.y) + (rows[2][0] * in_vector.z),
			(rows[0][1] * in_vector.x) + (rows[1][1] * in_vector.y) + (rows[2][1] * in_vector.z),
			(rows[0][2] * in_vector.x) + (rows[1][2] * in_vector.y) + (rows[2][2] * in_vector.z));
}

real_t Basis::determinant() const {
	return rows[0][0] * (rows[1][1] * rows[2][2] - rows[2][1] * rows[1][2]) -
			rows[1][0] * (rows[0][1] * rows[2][2] - rows[2][1] * rows[0][2]) +
			rows[2][0] * (rows[0][1] * rows[1][2] - rows[1][1] * rows[0][2]);
}
