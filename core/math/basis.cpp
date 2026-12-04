/**************************************************************************/
/*  basis.cpp                                                             */

#include "basis.h"

#include "core/math/math_funcs.h"
#include "core/string/ustring.h"

namespace basis_parts {

constexpr real_t kHalfPi = Math::PI / 2.0;

// An Euler decomposition has a pole when the sine of its middle angle is within this
// distance of -1 or 1. It is the widest band that does not make the snapping visible
// in the editor. The band is about 0.04 degrees wide.
constexpr real_t kPoleEpsilon = 0.00000025;

enum class Pole {
	None,
	Negative,
	Positive,
};

// Tells whether the sine of the middle Euler angle sits at one of the two poles.
// A NaN counts as the positive pole, like in the comparisons it replaces.
Pole find_pole(real_t in_middle_sine) {
	if (!(in_middle_sine < 1.0f - kPoleEpsilon)) {
		return Pole::Positive;
	}
	return in_middle_sine > -(1.0f - kPoleEpsilon) ? Pole::None : Pole::Negative;
}

// Determinant of the 2x2 block taken from two rows and two columns.
real_t block_determinant(const Basis &in_basis, int in_row_a, int in_col_a, int in_row_b, int in_col_b) {
	return in_basis.rows[in_row_a][in_col_a] * in_basis.rows[in_row_b][in_col_b] - in_basis.rows[in_row_a][in_col_b] * in_basis.rows[in_row_b][in_col_a];
}

// Rotation part of a matrix that is a rotation times a scale. A mirrored matrix gets
// its sign flipped, so the result is a proper rotation and the sign stays with the scale.
Basis proper_rotation_of(Basis in_matrix) {
	in_matrix.orthonormalize();
	if (in_matrix.determinant() < 0) {
		in_matrix.scale(Vector3(-1, -1, -1));
	}
	return in_matrix;
}

// Removes the part of `in_vector` that points along the unit vector `in_unit`.
Vector3 reject_from(const Vector3 &in_vector, const Vector3 &in_unit) {
	return in_vector - in_unit * in_unit.dot(in_vector);
}

// Picks the largest off-diagonal element of a symmetric matrix, as a row and a column.
void find_jacobi_pivot(const Basis &in_matrix, int &out_row, int &out_col) {
	const real_t square_01 = in_matrix.rows[0][1] * in_matrix.rows[0][1];
	const real_t square_02 = in_matrix.rows[0][2] * in_matrix.rows[0][2];
	const real_t square_12 = in_matrix.rows[1][2] * in_matrix.rows[1][2];
	if (square_01 > square_02) {
		const bool is_12_largest = square_12 > square_01;
		out_row = is_12_largest ? 1 : 0;
		out_col = is_12_largest ? 2 : 1;
	} else {
		const bool is_12_largest = square_12 > square_02;
		out_row = is_12_largest ? 1 : 0;
		out_col = 2;
	}
}

Vector3 euler_xyz(const Basis &in_basis) {
	// Matrix layout for this order, with c and s for cosine and sine of x, y and z:
	//   cy*cz            -cy*sz           sy
	//   cz*sx*sy+cx*sz    cx*cz-sx*sy*sz  -cy*sx
	//  -cx*cz*sy+sx*sz    cz*sx+cx*sy*sz   cx*cy
	const auto &m = in_basis.rows;
	const real_t sin_y = m[0][2];
	switch (find_pole(sin_y)) {
		case Pole::None: {
			const bool is_pure_y_turn = m[1][0] == 0 && m[0][1] == 0 && m[1][2] == 0 && m[2][1] == 0 && m[1][1] == 1;
			if (is_pure_y_turn) {
				// Report the plain angle, which reads better in the editor and in scripts.
				return Vector3(0, std::atan2(m[0][2], m[0][0]), 0);
			}
			return Vector3(Math::atan2(-m[1][2], m[2][2]), Math::asin(sin_y), Math::atan2(-m[0][1], m[0][0]));
		}
		case Pole::Negative:
			return Vector3(Math::atan2(m[2][1], m[1][1]), -kHalfPi, 0);
		case Pole::Positive:
			break;
	}
	return Vector3(Math::atan2(m[2][1], m[1][1]), kHalfPi, 0);
}

Vector3 euler_xzy(const Basis &in_basis) {
	//   cz*cy             -sz             cz*sy
	//   sx*sy+cx*cy*sz     cx*cz          cx*sz*sy-cy*sx
	//   cy*sx*sz           cz*sx          cx*cy+sx*sz*sy
	const auto &m = in_basis.rows;
	const real_t sin_z = m[0][1];
	switch (find_pole(sin_z)) {
		case Pole::None:
			return Vector3(Math::atan2(m[2][1], m[1][1]), Math::atan2(m[0][2], m[0][0]), Math::asin(-sin_z));
		case Pole::Negative:
			return Vector3(-Math::atan2(m[1][2], m[2][2]), 0, kHalfPi);
		case Pole::Positive:
			break;
	}
	return Vector3(-Math::atan2(m[1][2], m[2][2]), 0, -kHalfPi);
}

Vector3 euler_yxz(const Basis &in_basis) {
	//   cy*cz+sy*sx*sz    cz*sy*sx-cy*sz    cx*sy
	//   cx*sz             cx*cz            -sx
	//   cy*sx*sz-cz*sy    cy*cz*sx+sy*sz    cy*cx
	const auto &m = in_basis.rows;
	const real_t minus_sin_x = m[1][2];
	switch (find_pole(minus_sin_x)) {
		case Pole::None: {
			const bool is_pure_x_turn = m[1][0] == 0 && m[0][1] == 0 && m[0][2] == 0 && m[2][0] == 0 && m[0][0] == 1;
			if (is_pure_x_turn) {
				return Vector3(std::atan2(-minus_sin_x, m[1][1]), 0, 0);
			}
			return Vector3(std::asin(-minus_sin_x), std::atan2(m[0][2], m[2][2]), std::atan2(m[1][0], m[1][1]));
		}
		case Pole::Negative:
			return Vector3(kHalfPi, std::atan2(m[0][1], m[0][0]), 0);
		case Pole::Positive:
			break;
	}
	return Vector3(-kHalfPi, -std::atan2(m[0][1], m[0][0]), 0);
}

Vector3 euler_yzx(const Basis &in_basis) {
	//   cy*cz             sy*sx-cy*cx*sz    cx*sy+cy*sz*sx
	//   sz                cz*cx            -cz*sx
	//  -cz*sy             cy*sx+cx*sy*sz    cy*cx-sy*sz*sx
	const auto &m = in_basis.rows;
	const real_t sin_z = m[1][0];
	switch (find_pole(sin_z)) {
		case Pole::None:
			return Vector3(Math::atan2(-m[1][2], m[1][1]), Math::atan2(-m[2][0], m[0][0]), Math::asin(sin_z));
		case Pole::Negative:
			return Vector3(Math::atan2(m[2][1], m[2][2]), 0, -kHalfPi);
		case Pole::Positive:
			break;
	}
	return Vector3(Math::atan2(m[2][1], m[2][2]), 0, kHalfPi);
}

Vector3 euler_zxy(const Basis &in_basis) {
	//   cz*cy-sz*sx*sy   -cx*sz             cz*sy+cy*sz*sx
	//   cy*sz+cz*sx*sy    cz*cx             sz*sy-cz*cy*sx
	//  -cx*sy             sx                cx*cy
	const auto &m = in_basis.rows;
	const real_t sin_x = m[2][1];
	switch (find_pole(sin_x)) {
		case Pole::None:
			return Vector3(Math::asin(sin_x), Math::atan2(-m[2][0], m[2][2]), Math::atan2(-m[0][1], m[1][1]));
		case Pole::Negative:
			return Vector3(-kHalfPi, Math::atan2(m[0][2], m[0][0]), 0);
		case Pole::Positive:
			break;
	}
	return Vector3(kHalfPi, Math::atan2(m[0][2], m[0][0]), 0);
}

Vector3 euler_zyx(const Basis &in_basis) {
	//   cz*cy             cz*sy*sx-cx*sz    sz*sx+cz*cx*cy
	//   cy*sz             cz*cx+sz*sy*sx    cx*sz*sy-cz*sx
	//  -sy                cy*sx             cy*cx
	const auto &m = in_basis.rows;
	const real_t minus_sin_y = m[2][0];
	switch (find_pole(minus_sin_y)) {
		case Pole::None:
			return Vector3(Math::atan2(m[2][1], m[2][2]), Math::asin(-minus_sin_y), Math::atan2(m[1][0], m[0][0]));
		case Pole::Negative:
			return Vector3(0, kHalfPi, -Math::atan2(m[0][1], m[1][1]));
		case Pole::Positive:
			break;
	}
	return Vector3(0, -kHalfPi, -Math::atan2(m[0][1], m[1][1]));
}

Basis turn_about_x(real_t in_angle) {
	const real_t cosine = Math::cos(in_angle);
	const real_t sine = Math::sin(in_angle);
	return Basis(1, 0, 0, 0, cosine, -sine, 0, sine, cosine);
}

Basis turn_about_y(real_t in_angle) {
	const real_t cosine = Math::cos(in_angle);
	const real_t sine = Math::sin(in_angle);
	return Basis(cosine, 0, sine, 0, 1, 0, -sine, 0, cosine);
}

Basis turn_about_z(real_t in_angle) {
	const real_t cosine = Math::cos(in_angle);
	const real_t sine = Math::sin(in_angle);
	return Basis(cosine, -sine, 0, sine, cosine, 0, 0, 0, 1);
}

// Axis of a half turn. A half turn is symmetric, so the usual formula built from the
// skew part is zero and the axis has to come from the diagonal instead.
Vector3 half_turn_axis(const Basis &in_basis) {
	const auto &m = in_basis.rows;
	const real_t xx = (m[0][0] + 1) / 2;
	const real_t yy = (m[1][1] + 1) / 2;
	const real_t zz = (m[2][2] + 1) / 2;
	const real_t xy = (m[0][1] + m[1][0]) / 4;
	const real_t xz = (m[0][2] + m[2][0]) / 4;
	const real_t yz = (m[1][2] + m[2][1]) / 4;

	real_t x, y, z;
	if ((xx > yy) && (xx > zz)) {
		// The x component is the largest, so divide by it.
		if (xx < CMP_EPSILON) {
			x = 0;
			y = Math::SQRT12;
			z = Math::SQRT12;
		} else {
			x = Math::sqrt(xx);
			y = xy / x;
			z = xz / x;
		}
	} else if (yy > zz) {
		if (yy < CMP_EPSILON) {
			x = Math::SQRT12;
			y = 0;
			z = Math::SQRT12;
		} else {
			y = Math::sqrt(yy);
			x = xy / y;
			z = yz / y;
		}
	} else {
		if (zz < CMP_EPSILON) {
			x = Math::SQRT12;
			y = Math::SQRT12;
			z = 0;
		} else {
			z = Math::sqrt(zz);
			x = xz / z;
			y = yz / z;
		}
	}
	return Vector3(x, y, z);
}

// The factors of the spherical harmonics rotation. See rotate_sh().
constexpr real_t kBand2Weight = 0.94617469575; // 3*sqrt(5) / (4*sqrt(pi))
constexpr real_t kBand2Bias = -0.31539156525; // -sqrt(5) / (4*sqrt(pi))
constexpr real_t kBand2Spread = 0.54627421529; // sqrt(15) / (4*sqrt(pi))
constexpr real_t kNormalizeUp = 1.0 / 0.91529123286551084;
constexpr real_t kNormalizeDown = 0.91529123286551084;
constexpr real_t kCoupling = 1.5853309190550713 * kNormalizeUp;
constexpr real_t kBiasRatio = kBand2Bias / kBand2Weight;
constexpr real_t kBiasRatioDoubled = (kBand2Bias / kBand2Weight) * 2.0;
constexpr real_t kScaleOutput6 = kBand2Weight * kNormalizeDown;
constexpr real_t kScaleOutput8 = kBand2Spread * kNormalizeDown;

// One of the five columns of the dense matrix product used by the band 2 rotation.
// The axis is the matrix column the column is rotated by, and the bias is a per column constant.
struct ShColumn {
	real_t weight;
	real_t x;
	real_t y;
	real_t z;
	real_t bias;
};

// The five band 2 results that a column adds to.
struct ShTerms {
	real_t d0;
	real_t d1;
	real_t d2;
	real_t d3;
	real_t d4;

	static ShTerms of(const ShColumn &in_column) {
		const real_t weight_x = in_column.weight * in_column.x;
		const real_t weight_y = in_column.weight * in_column.y;
		return ShTerms{
			weight_x * in_column.y,
			weight_y * in_column.z,
			in_column.weight * (in_column.z * in_column.z + in_column.bias),
			weight_x * in_column.z,
			weight_x * in_column.x - weight_y * in_column.y,
		};
	}

	void add(const ShTerms &in_other) {
		d0 += in_other.d0;
		d1 += in_other.d1;
		d2 += in_other.d2;
		d3 += in_other.d3;
		d4 += in_other.d4;
	}
};

} // namespace basis_parts

void Basis::invert() {
	using namespace basis_parts;
	// Cofactors of the first row. They also give the determinant.
	const real_t cofactors[3] = {
		block_determinant(*this, 1, 1, 2, 2),
		block_determinant(*this, 1, 2, 2, 0),
		block_determinant(*this, 1, 0, 2, 1),
	};
	const real_t det = rows[0][0] * cofactors[0] +
			rows[0][1] * cofactors[1] +
			rows[0][2] * cofactors[2];
#ifdef MATH_CHECKS
	RETURN_IF(det == 0);
#endif
	const real_t inverse_det = 1.0f / det;

	set(cofactors[0] * inverse_det, block_determinant(*this, 0, 2, 2, 1) * inverse_det, block_determinant(*this, 0, 1, 1, 2) * inverse_det,
			cofactors[1] * inverse_det, block_determinant(*this, 0, 0, 2, 2) * inverse_det, block_determinant(*this, 0, 2, 1, 0) * inverse_det,
			cofactors[2] * inverse_det, block_determinant(*this, 0, 1, 2, 0) * inverse_det, block_determinant(*this, 0, 0, 1, 1) * inverse_det);
}

Basis Basis::inverse() const {
	Basis result = *this;
	result.invert();
	return result;
}

void Basis::transpose() {
	SWAP(rows[0][1], rows[1][0]);
	SWAP(rows[0][2], rows[2][0]);
	SWAP(rows[1][2], rows[2][1]);
}

Basis Basis::transposed() const {
	Basis result = *this;
	result.transpose();
	return result;
}

void Basis::orthonormalize() {
	// Gram-Schmidt. Vector3 handles the case where a column has no length.
	Vector3 x = get_column(0);
	Vector3 y = get_column(1);
	Vector3 z = get_column(2);

	x.normalize();
	y = basis_parts::reject_from(y, x);
	y.normalize();
	// The dot product with y uses the original z, so the two parts are removed in one step.
	const Vector3 z_without_x = z - x * x.dot(z);
	z = z_without_x - y * y.dot(z);
	z.normalize();

	set_column(0, x);
	set_column(1, y);
	set_column(2, z);
}

Basis Basis::orthonormalized() const {
	Basis result = *this;
	result.orthonormalize();
	return result;
}

void Basis::orthogonalize() {
	const Vector3 original_scale = get_scale();
	orthonormalize();
	scale_local(original_scale);
}

Basis Basis::orthogonalized() const {
	Basis result = *this;
	result.orthogonalize();
	return result;
}

bool Basis::is_orthogonal() const {
	const Vector3 x = get_column(0);
	const Vector3 y = get_column(1);
	const Vector3 z = get_column(2);
	return Math::is_zero_approx(x.dot(y)) && Math::is_zero_approx(x.dot(z)) && Math::is_zero_approx(y.dot(z));
}

bool Basis::is_orthonormal() const {
	const Vector3 x = get_column(0);
	const Vector3 y = get_column(1);
	const Vector3 z = get_column(2);
	const bool has_unit_axes = Math::is_equal_approx(x.length_squared(), 1) && Math::is_equal_approx(y.length_squared(), 1) && Math::is_equal_approx(z.length_squared(), 1);
	return has_unit_axes && Math::is_zero_approx(x.dot(y)) && Math::is_zero_approx(x.dot(z)) && Math::is_zero_approx(y.dot(z));
}

bool Basis::is_conformal() const {
	const Vector3 x = get_column(0);
	const Vector3 y = get_column(1);
	const Vector3 z = get_column(2);
	const real_t x_length_squared = x.length_squared();
	const bool has_equal_axis_lengths = Math::is_equal_approx(x_length_squared, y.length_squared()) && Math::is_equal_approx(x_length_squared, z.length_squared());
	return has_equal_axis_lengths && Math::is_zero_approx(x.dot(y)) && Math::is_zero_approx(x.dot(z)) && Math::is_zero_approx(y.dot(z));
}

bool Basis::is_diagonal() const {
	for (int row = 0; row < 3; row++) {
		for (int col = 0; col < 3; col++) {
			if (row != col && !Math::is_zero_approx(rows[row][col])) {
				return false;
			}
		}
	}
	return true;
}

bool Basis::is_rotation() const {
	return is_conformal() && Math::is_equal_approx(determinant(), 1, (real_t)UNIT_EPSILON);
}

#ifdef MATH_CHECKS
bool Basis::is_symmetric() const {
	return Math::is_equal_approx(rows[0][1], rows[1][0]) &&
			Math::is_equal_approx(rows[0][2], rows[2][0]) &&
			Math::is_equal_approx(rows[1][2], rows[2][1]);
}
#endif

Basis Basis::diagonalize() {
	// Jacobi iteration. It only works on symmetric matrices.
#ifdef MATH_CHECKS
	RETURN_VALUE_IF(!is_symmetric(), Basis());
#endif
	constexpr int kMaxSweeps = 1024;

	real_t off_diagonal_energy = rows[0][1] * rows[0][1] + rows[0][2] * rows[0][2] + rows[1][2] * rows[1][2];

	int sweeps = 0;
	Basis accumulated_rotation;
	while (off_diagonal_energy > (real_t)CMP_EPSILON2 && sweeps++ < kMaxSweeps) {
		int i, j;
		basis_parts::find_jacobi_pivot(*this, i, j);

		real_t angle;
		if (Math::is_equal_approx(rows[j][j], rows[i][i])) {
			angle = Math::PI / 4;
		} else {
			angle = 0.5f * Math::atan(2 * rows[i][j] / (rows[j][j] - rows[i][i]));
		}

		const real_t cosine = Math::cos(angle);
		const real_t sine = Math::sin(angle);
		Basis rotation;
		rotation.rows[i][i] = cosine;
		rotation.rows[j][j] = cosine;
		rotation.rows[j][i] = sine;
		rotation.rows[i][j] = -sine;

		// The pivot is cleared by this rotation, so its energy leaves the sum.
		off_diagonal_energy -= rows[i][j] * rows[i][j];

		*this = rotation * *this * rotation.transposed();
		accumulated_rotation = rotation * accumulated_rotation;
	}

	return accumulated_rotation;
}

Basis Basis::from_scale(const Vector3 &in_scale) {
	return Basis(in_scale.x, 0, 0, 0, in_scale.y, 0, 0, 0, in_scale.z);
}

void Basis::scale(const Vector3 &in_scale) {
	// Left multiplication by the scale matrix: M becomes S.M, so each row is scaled.
	rows[0] *= in_scale.x;
	rows[1] *= in_scale.y;
	rows[2] *= in_scale.z;
}

Basis Basis::scaled(const Vector3 &in_scale) const {
	Basis result = *this;
	result.scale(in_scale);
	return result;
}

void Basis::scale_local(const Vector3 &in_scale) {
	// Right multiplication by the scale matrix: M becomes M.S, so each column is scaled.
	rows[0] *= in_scale;
	rows[1] *= in_scale;
	rows[2] *= in_scale;
}

Basis Basis::scaled_local(const Vector3 &in_scale) const {
	Basis result = *this;
	result.scale_local(in_scale);
	return result;
}

void Basis::scale_orthogonal(const Vector3 &in_scale) {
	*this = scaled_orthogonal(in_scale);
}

Basis Basis::scaled_orthogonal(const Vector3 &in_scale) const {
	Basis result = *this;
	Vector3 growth = Vector3(-1, -1, -1) + in_scale;
	const bool is_shrinking = std::signbit(growth.x + growth.y + growth.z);
	const Basis axes = result.orthonormalized();
	growth = axes.xform_inv(growth);

	// Spread the growth over the local axes by how well each current axis lines up with them.
	Vector3 local_growth;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			local_growth[j] += growth[i] * Math::abs(result.get_column(i).normalized().dot(axes.get_column(j)));
		}
	}
	if (is_shrinking != std::signbit(local_growth.x + local_growth.y + local_growth.z)) {
		local_growth = -local_growth;
	}
	result.scale_local(Vector3(1, 1, 1) + local_growth);
	return result;
}

real_t Basis::get_uniform_scale() const {
	return (rows[0].length() + rows[1].length() + rows[2].length()) / 3.0f;
}

Vector3 Basis::get_scale_abs() const {
	return Vector3(
			get_column(0).length(),
			get_column(1).length(),
			get_column(2).length());
}

Vector3 Basis::get_scale_global() const {
	const real_t det_sign = SIGN(determinant());
	return det_sign * Vector3(rows[0].length(), rows[1].length(), rows[2].length());
}

Vector3 Basis::get_scale() const {
	// This reads the scale S of the split M = R.S, where R is a proper rotation.
	// A mirrored matrix cannot be split in a unique way. The mirror is always put on the
	// scale, so the signs here agree with the rotation getters such as get_euler_normalized().
	// A true fix would store the signs next to the matrix, which would close off direct
	// access to its elements.
	const real_t det_sign = SIGN(determinant());
	return det_sign * get_scale_abs();
}

Vector3 Basis::rotref_posscale_decomposition(Basis &out_rotref) const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF(determinant() == 0, Vector3());

	const Basis gram = transposed() * (*this);
	RETURN_VALUE_IF(!gram.is_diagonal(), Vector3());
#endif
	const Vector3 signed_scale = get_scale();
	// Dividing by the signed scale moves the mirror into the rotation part.
	const Basis inverse_scale = Basis().scaled(signed_scale.inverse());
	out_rotref = (*this) * inverse_scale;

#ifdef MATH_CHECKS
	RETURN_VALUE_IF(!out_rotref.is_orthogonal(), Vector3());
#endif
	return signed_scale.abs();
}

Basis Basis::rotated(const Vector3 &in_axis, real_t in_angle) const {
	// The turn is applied after the current matrix. It turns the object the matrix
	// describes, it does not conjugate the matrix.
	return Basis(in_axis, in_angle) * (*this);
}

void Basis::rotate(const Vector3 &in_axis, real_t in_angle) {
	*this = rotated(in_axis, in_angle);
}

Basis Basis::rotated_local(const Vector3 &in_axis, real_t in_angle) const {
	return (*this) * Basis(in_axis, in_angle);
}

void Basis::rotate_local(const Vector3 &in_axis, real_t in_angle) {
	*this = rotated_local(in_axis, in_angle);
}

Basis Basis::rotated(const Vector3 &in_euler, EulerOrder in_order_arg) const {
	return Basis::from_euler(in_euler, in_order_arg) * (*this);
}

void Basis::rotate(const Vector3 &in_euler, EulerOrder in_order_arg) {
	*this = rotated(in_euler, in_order_arg);
}

Basis Basis::rotated(const Quaternion &in_quaternion) const {
	return Basis(in_quaternion) * (*this);
}

void Basis::rotate(const Quaternion &in_quaternion) {
	*this = rotated(in_quaternion);
}

Vector3 Basis::get_euler_normalized(EulerOrder in_order_arg) const {
	return basis_parts::proper_rotation_of(*this).get_euler(in_order_arg);
}

Quaternion Basis::get_rotation_quaternion() const {
	return basis_parts::proper_rotation_of(*this).get_quaternion();
}

void Basis::rotate_to_align(Vector3 in_start_direction, Vector3 in_end_direction) {
	// Turns the basis so that the start direction ends up on the end direction.
	const Vector3 axis = in_start_direction.cross(in_end_direction).normalized();
	if (axis.length_squared() == 0) {
		return;
	}
	const real_t cosine = CLAMP(in_start_direction.dot(in_end_direction), -1.0f, 1.0f);
	*this = Basis(axis, Math::acos(cosine)) * (*this);
}

void Basis::get_rotation_axis_angle(Vector3 &in_axis, real_t &in_angle) const {
	basis_parts::proper_rotation_of(*this).get_axis_angle(in_axis, in_angle);
}

void Basis::get_rotation_axis_angle_local(Vector3 &in_axis, real_t &in_angle) const {
	basis_parts::proper_rotation_of(transposed()).get_axis_angle(in_axis, in_angle);
	in_angle = -in_angle;
}

Vector3 Basis::get_euler(EulerOrder in_order_arg) const {
	using namespace basis_parts;
	switch (in_order_arg) {
		case EulerOrder::XYZ:
			return euler_xyz(*this);
		case EulerOrder::XZY:
			return euler_xzy(*this);
		case EulerOrder::YXZ:
			return euler_yxz(*this);
		case EulerOrder::YZX:
			return euler_yzx(*this);
		case EulerOrder::ZXY:
			return euler_zxy(*this);
		case EulerOrder::ZYX:
			return euler_zyx(*this);
		default:
			break;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(Vector3(), "Invalid parameter for get_euler(order)");
}

void Basis::set_euler(const Vector3 &in_euler, EulerOrder in_order_arg) {
	using namespace basis_parts;
	const Basis about_x = turn_about_x(in_euler.x);
	const Basis about_y = turn_about_y(in_euler.y);
	const Basis about_z = turn_about_z(in_euler.z);

	// The first axis in the name is the outermost turn.
	switch (in_order_arg) {
		case EulerOrder::XYZ:
			*this = about_x * (about_y * about_z);
			return;
		case EulerOrder::XZY:
			*this = about_x * about_z * about_y;
			return;
		case EulerOrder::YXZ:
			*this = about_y * about_x * about_z;
			return;
		case EulerOrder::YZX:
			*this = about_y * about_z * about_x;
			return;
		case EulerOrder::ZXY:
			*this = about_z * about_x * about_y;
			return;
		case EulerOrder::ZYX:
			*this = about_z * about_y * about_x;
			return;
		default:
			break;
	}
	RETURN_AFTER_ERROR_MSG("Invalid Euler order parameter.");
}

bool Basis::is_equal_approx(const Basis &in_basis) const {
	return rows[0].is_equal_approx(in_basis.rows[0]) && rows[1].is_equal_approx(in_basis.rows[1]) && rows[2].is_equal_approx(in_basis.rows[2]);
}

bool Basis::is_same(const Basis &in_basis) const {
	return rows[0].is_same(in_basis.rows[0]) && rows[1].is_same(in_basis.rows[1]) && rows[2].is_same(in_basis.rows[2]);
}

bool Basis::is_finite() const {
	return rows[0].is_finite() && rows[1].is_finite() && rows[2].is_finite();
}

Basis::operator String() const {
	return "[X: " + get_column(0).operator String() +
			", Y: " + get_column(1).operator String() +
			", Z: " + get_column(2).operator String() + "]";
}

Quaternion Basis::get_quaternion() const {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(!is_rotation(), Quaternion(), "Basis " + operator String() + " must be normalized in order to be casted to a Quaternion. Use get_rotation_quaternion() or call orthonormalized() if the Basis contains linearly independent vectors.");
#endif
	// A matrix that is slightly off a rotation still gives a usable result here.
	// Components are stored as x, y, z, w at the indices 0 to 3.
	const real_t trace = rows[0][0] + rows[1][1] + rows[2][2];
	real_t components[4];

	if (trace > 0.0f) {
		real_t root = Math::sqrt(trace + 1.0f);
		components[3] = root * 0.5f;
		root = 0.5f / root;

		components[0] = (rows[2][1] - rows[1][2]) * root;
		components[1] = (rows[0][2] - rows[2][0]) * root;
		components[2] = (rows[1][0] - rows[0][1]) * root;
	} else {
		// Work from the largest diagonal element so the square root stays well away from zero.
		const int major = rows[0][0] < rows[1][1]
				? (rows[1][1] < rows[2][2] ? 2 : 1)
				: (rows[0][0] < rows[2][2] ? 2 : 0);
		const int next = (major + 1) % 3;
		const int last = (major + 2) % 3;

		real_t root = Math::sqrt(rows[major][major] - rows[next][next] - rows[last][last] + 1.0f);
		components[major] = root * 0.5f;
		root = 0.5f / root;

		components[3] = (rows[last][next] - rows[next][last]) * root;
		components[next] = (rows[next][major] + rows[major][next]) * root;
		components[last] = (rows[last][major] + rows[major][last]) * root;
	}

	return Quaternion(components[0], components[1], components[2], components[3]);
}

void Basis::get_axis_angle(Vector3 &out_axis, real_t &out_angle) const {
	// Scaled matrices are valid input here, so there is no rotation check.
	// See https://www.euclideanspace.com/math/geometry/rotations/conversions/matrixToAngle/index.htm
	const bool has_no_skew = Math::is_zero_approx(rows[0][1] - rows[1][0]) && Math::is_zero_approx(rows[0][2] - rows[2][0]) && Math::is_zero_approx(rows[1][2] - rows[2][1]);
	if (has_no_skew) {
		// The turn is either none at all or a half turn.
		const bool is_identity = is_diagonal() && (Math::abs(rows[0][0] + rows[1][1] + rows[2][2] - 3) < 3 * CMP_EPSILON);
		if (is_identity) {
			out_axis = Vector3(0, 1, 0);
			out_angle = 0;
		} else {
			out_axis = basis_parts::half_turn_axis(*this);
			out_angle = Math::PI;
		}
		return;
	}

	// The skew part of the matrix points along the axis, and its length is the sine of the angle.
	const real_t skew_x = rows[2][1] - rows[1][2];
	const real_t skew_y = rows[0][2] - rows[2][0];
	const real_t skew_z = rows[1][0] - rows[0][1];
	// The division runs in double precision on purpose, to keep the axis stable.
	double skew_length = Math::sqrt(skew_x * skew_x + skew_y * skew_y + skew_z * skew_z);
	if (Math::abs(skew_length) < CMP_EPSILON) {
		// Not reachable for a rotation, it is caught by the check above. This avoids a division by zero.
		skew_length = 1;
	}

	const real_t x = skew_x / skew_length;
	const real_t y = skew_y / skew_length;
	const real_t z = skew_z / skew_length;
	out_axis = Vector3(x, y, z);
	// The cosine is (trace - 1) / 2. acos() clamps its input.
	out_angle = Math::acos((rows[0][0] + rows[1][1] + rows[2][2] - 1) / 2);
}

void Basis::set_quaternion(const Quaternion &in_quaternion) {
	// The scale factor 2 / |q|^2 makes the result a rotation even for a quaternion that is not a unit.
	const real_t two_over_norm = 2.0f / in_quaternion.length_squared();
	const real_t xs = in_quaternion.x * two_over_norm;
	const real_t ys = in_quaternion.y * two_over_norm;
	const real_t zs = in_quaternion.z * two_over_norm;
	const real_t wx = in_quaternion.w * xs, wy = in_quaternion.w * ys, wz = in_quaternion.w * zs;
	const real_t xx = in_quaternion.x * xs, xy = in_quaternion.x * ys, xz = in_quaternion.x * zs;
	const real_t yy = in_quaternion.y * ys, yz = in_quaternion.y * zs, zz = in_quaternion.z * zs;
	set(1.0f - (yy + zz), xy - wz, xz + wy,
			xy + wz, 1.0f - (xx + zz), yz - wx,
			xz - wy, yz + wx, 1.0f - (xx + yy));
}

void Basis::set_axis_angle(const Vector3 &in_axis, real_t in_angle) {
	// See https://en.wikipedia.org/wiki/Rotation_matrix#Rotation_matrix_from_axis_angle
#ifdef MATH_CHECKS
	RETURN_IF_MSG(!in_axis.is_normalized(), "The axis Vector3 " + in_axis.operator String() + " must be normalized.");
#endif
	const real_t cosine = Math::cos(in_angle);
	const real_t sine = Math::sin(in_angle);
	const real_t one_minus_cosine = 1 - cosine;

	// Diagonal: axis^2 + cos * (1 - axis^2).
	rows[0][0] = in_axis.x * in_axis.x + cosine * (1.0f - in_axis.x * in_axis.x);
	rows[1][1] = in_axis.y * in_axis.y + cosine * (1.0f - in_axis.y * in_axis.y);
	rows[2][2] = in_axis.z * in_axis.z + cosine * (1.0f - in_axis.z * in_axis.z);

	// Each off-diagonal pair is a symmetric part plus or minus an axis times the sine.
	const real_t symmetric_xy = in_axis.x * in_axis.y * one_minus_cosine;
	const real_t skew_z = in_axis.z * sine;
	rows[0][1] = symmetric_xy - skew_z;
	rows[1][0] = symmetric_xy + skew_z;

	const real_t symmetric_xz = in_axis.x * in_axis.z * one_minus_cosine;
	const real_t skew_y = in_axis.y * sine;
	rows[0][2] = symmetric_xz + skew_y;
	rows[2][0] = symmetric_xz - skew_y;

	const real_t symmetric_yz = in_axis.y * in_axis.z * one_minus_cosine;
	const real_t skew_x = in_axis.x * sine;
	rows[1][2] = symmetric_yz - skew_x;
	rows[2][1] = symmetric_yz + skew_x;
}

void Basis::set_axis_angle_scale(const Vector3 &in_axis, real_t in_angle, const Vector3 &in_scale) {
	set_pure_scale(in_scale);
	rotate(in_axis, in_angle);
}

void Basis::set_euler_scale(const Vector3 &in_euler, const Vector3 &in_scale, EulerOrder in_order_arg) {
	set_pure_scale(in_scale);
	rotate(in_euler, in_order_arg);
}

void Basis::set_quaternion_scale(const Quaternion &in_quaternion, const Vector3 &in_scale) {
	set_pure_scale(in_scale);
	rotate(in_quaternion);
}

void Basis::set_pure_scale(const Vector3 &in_scale) {
	rows[0] = Vector3(in_scale.x, 0, 0);
	rows[1] = Vector3(0, in_scale.y, 0);
	rows[2] = Vector3(0, 0, in_scale.z);
}

Basis Basis::lerp(const Basis &in_to, real_t in_weight) const {
	Basis result;
	for (int i = 0; i < 3; i++) {
		result.rows[i] = rows[i].lerp(in_to.rows[i], in_weight);
	}
	return result;
}

Basis Basis::slerp(const Basis &in_to, real_t in_weight) const {
	// The turn is blended as a quaternion and the row lengths are blended on their own.
	const Quaternion from(*this);
	const Quaternion to(in_to);

	Basis result(from.slerp(to, in_weight));
	for (int i = 0; i < 3; i++) {
		result.rows[i] *= Math::lerp(rows[i].length(), in_to.rows[i].length(), in_weight);
	}
	return result;
}

void Basis::rotate_sh(real_t *in_values_arg) {
	using namespace basis_parts;
	// Follows John Hable's article on simple and fast spherical harmonic rotation (public domain):
	// http://filmicworlds.com/blog/simple-and-fast-spherical-harmonic-rotation/
	// Bands 0 and 1 use the matrix directly. Band 2 is a dense product built from five columns.
	real_t src[9];
	for (int i = 0; i < 9; i++) {
		src[i] = in_values_arg[i];
	}

	const real_t m00 = rows[0][0];
	const real_t m01 = rows[0][1];
	const real_t m02 = rows[0][2];
	const real_t m10 = rows[1][0];
	const real_t m11 = rows[1][1];
	const real_t m12 = rows[1][2];
	const real_t m20 = rows[2][0];
	const real_t m21 = rows[2][1];
	const real_t m22 = rows[2][2];

	in_values_arg[0] = src[0];
	in_values_arg[1] = m11 * src[1] - m12 * src[2] + m10 * src[3];
	in_values_arg[2] = -m21 * src[1] + m22 * src[2] - m20 * src[3];
	in_values_arg[3] = m01 * src[1] - m02 * src[2] + m00 * src[3];

	// Pairs of matrix columns, added up, feed the last three band 2 columns.
	const real_t sum_01[3] = { m00 + m01, m10 + m11, m20 + m21 };
	const real_t sum_02[3] = { m00 + m02, m10 + m12, m20 + m22 };
	const real_t sum_12[3] = { m01 + m02, m11 + m12, m21 + m22 };

	const ShColumn columns[5] = {
		{ src[7] + src[8] + src[8] - src[5], m00, m10, m20, kBiasRatio },
		{ src[4] + kCoupling * src[6] + src[7] + src[8], m02, m12, m22, kBiasRatio },
		{ src[4], sum_01[0], sum_01[1], sum_01[2], kBiasRatioDoubled },
		{ -src[7], sum_02[0], sum_02[1], sum_02[2], kBiasRatioDoubled },
		{ -src[5], sum_12[0], sum_12[1], sum_12[2], kBiasRatioDoubled },
	};

	ShTerms terms = ShTerms::of(columns[0]);
	for (int i = 1; i < 5; i++) {
		terms.add(ShTerms::of(columns[i]));
	}

	in_values_arg[4] = terms.d0;
	in_values_arg[5] = -terms.d1;
	in_values_arg[6] = terms.d2 * kScaleOutput6;
	in_values_arg[7] = -terms.d3;
	in_values_arg[8] = terms.d4 * kScaleOutput8;
}

Basis Basis::looking_at(const Vector3 &in_target, const Vector3 &in_up, bool in_use_model_front) {
#ifdef MATH_CHECKS
	RETURN_VALUE_IF_MSG(in_target.is_zero_approx(), Basis(), "The target vector can't be zero.");
	RETURN_VALUE_IF_MSG(in_up.is_zero_approx(), Basis(), "The up vector can't be zero.");
#endif
	// Z points away from the target unless the model's front is its +Z side.
	Vector3 z_axis = in_target.normalized();
	if (!in_use_model_front) {
		z_axis = -z_axis;
	}
	Vector3 x_axis = in_up.cross(z_axis);
	if (x_axis.is_zero_approx()) {
		PRINT_WARNING("Target and up vectors are colinear. This is not advised as it may cause unwanted rotation around local Z axis.");
		x_axis = in_up.get_any_perpendicular();
	}
	x_axis.normalize();
	const Vector3 y_axis = z_axis.cross(x_axis);

	Basis result;
	result.set_columns(x_axis, y_axis, z_axis);
	return result;
}
