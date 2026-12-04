/**************************************************************************/
/*  projection.cpp                                                        */
/**************************************************************************/

#include "projection.h"

#include "core/math/aabb.h"
#include "core/math/math_funcs.h"
#include "core/math/plane.h"
#include "core/math/rect2.h"
#include "core/math/transform_spatial.h"
#include "core/string/ustring.h"

#include <utility>

namespace projection_parts {

// One term of the 4x4 determinant takes a single entry from every column and no two from the same row.
// rows[c] is the row used in column c. The sign is the parity of that row order. The terms are added in
// table order, and that order fixes how the result rounds.
struct DeterminantTerm {
	int rows[4];
	real_t sign;
};

constexpr DeterminantTerm kDeterminantTerms[24] = {
	{ { 3, 2, 1, 0 }, 1 },
	{ { 2, 3, 1, 0 }, -1 },
	{ { 3, 1, 2, 0 }, -1 },
	{ { 1, 3, 2, 0 }, 1 },
	{ { 2, 1, 3, 0 }, 1 },
	{ { 1, 2, 3, 0 }, -1 },
	{ { 3, 2, 0, 1 }, -1 },
	{ { 2, 3, 0, 1 }, 1 },
	{ { 3, 0, 2, 1 }, 1 },
	{ { 0, 3, 2, 1 }, -1 },
	{ { 2, 0, 3, 1 }, -1 },
	{ { 0, 2, 3, 1 }, 1 },
	{ { 3, 1, 0, 2 }, 1 },
	{ { 1, 3, 0, 2 }, -1 },
	{ { 3, 0, 1, 2 }, -1 },
	{ { 0, 3, 1, 2 }, 1 },
	{ { 1, 0, 3, 2 }, 1 },
	{ { 0, 1, 3, 2 }, -1 },
	{ { 2, 1, 0, 3 }, -1 },
	{ { 1, 2, 0, 3 }, 1 },
	{ { 2, 0, 1, 3 }, 1 },
	{ { 0, 2, 1, 3 }, -1 },
	{ { 1, 0, 2, 3 }, -1 },
	{ { 0, 1, 2, 3 }, 1 },
};

// The row of the matrix, dotted with the vector. The matrix is stored by column, so the entries of a
// row are found at the same index in each column.
real_t row_dot(const Vector4 (&in_columns)[4], int in_row, const Vector4 &in_vec) {
	return in_columns[0][in_row] * in_vec.x + in_columns[1][in_row] * in_vec.y + in_columns[2][in_row] * in_vec.z + in_columns[3][in_row] * in_vec.w;
}

// A frustum plane is the last matrix row plus or minus one other row. The row says which one and the
// sign says whether to add or subtract it. The entries are in the order of the Planes enum.
struct PlaneRecipe {
	int row;
	real_t sign;
};

constexpr PlaneRecipe kPlaneRecipes[6] = {
	{ 2, 1 }, // near
	{ 2, -1 }, // far
	{ 0, 1 }, // left
	{ 1, -1 }, // top
	{ 0, -1 }, // right
	{ 1, 1 }, // bottom
};

// The work matrix of the inversion holds the matrix in its left half and the identity in its right half.
// Row operations turn the left half into the identity, and the right half into the inverse.
constexpr int kSize = 4;
constexpr int kWorkWidth = 8;
using WorkMatrix = real_t[kSize][kWorkWidth];

void load_work_matrix(const Vector4 (&in_columns)[4], WorkMatrix &out_work) {
	for (int row = 0; row < kSize; row++) {
		for (int column = 0; column < kSize; column++) {
			out_work[row][column] = in_columns[column][row];
			out_work[row][kSize + column] = (row == column) ? 1.0 : 0.0;
		}
	}
}

// Moves the row with the largest entry in the column up to the diagonal. A single pass from the bottom
// does it, and rows of equal size stay in place. The rows it pushes down end up in a different order than
// a plain swap would leave them in, which changes how later steps round.
void bring_up_pivot(WorkMatrix &io_work, int in_column) {
	for (int row = kSize - 1; row > in_column; row--) {
		if (Math::abs(io_work[row][in_column]) > Math::abs(io_work[row - 1][in_column])) {
			std::swap(io_work[row], io_work[row - 1]);
		}
	}
}

// target -= factor * pivot, for the columns in [in_first, in_end).
void subtract_scaled_row(real_t (&io_target)[kWorkWidth], const real_t (&in_pivot)[kWorkWidth], real_t in_factor, int in_first, int in_end) {
	for (int column = in_first; column < in_end; column++) {
		io_target[column] -= in_factor * in_pivot[column];
	}
}

// Same as subtract_scaled_row, but skips the columns where the pivot row is zero. The right half of the
// work matrix starts out mostly zero, so this saves work and keeps a negative zero from turning positive.
void subtract_scaled_row_skipping_zeros(real_t (&io_target)[kWorkWidth], const real_t (&in_pivot)[kWorkWidth], real_t in_factor, int in_first, int in_end) {
	for (int column = in_first; column < in_end; column++) {
		if (in_pivot[column] != 0.0) {
			io_target[column] -= in_factor * in_pivot[column];
		}
	}
}

// Clears the entries below the diagonal. Returns false when a pivot is zero, which means the matrix has
// no inverse. The last column has only one row left to clear and uses the plain subtraction on the right half.
bool eliminate_below_diagonal(WorkMatrix &io_work) {
	for (int column = 0; column < kSize; column++) {
		bring_up_pivot(io_work, column);
		if (io_work[column][column] == 0.0) {
			return false;
		}
		const bool is_last_clearing_step = column == kSize - 2;
		for (int row = column + 1; row < kSize; row++) {
			const real_t factor = io_work[row][column] / io_work[column][column];
			subtract_scaled_row(io_work[row], io_work[column], factor, column + 1, kSize);
			if (is_last_clearing_step) {
				subtract_scaled_row(io_work[row], io_work[column], factor, kSize, kWorkWidth);
			} else {
				subtract_scaled_row_skipping_zeros(io_work[row], io_work[column], factor, kSize, kWorkWidth);
			}
		}
	}
	return true;
}

// Clears the entries above the diagonal and scales every row to a pivot of one, working upwards from the
// last row. The row just above the current pivot is scaled in the same step that clears its entry.
void eliminate_above_diagonal(WorkMatrix &io_work) {
	const real_t last_scale = 1.0 / io_work[kSize - 1][kSize - 1];
	for (int column = kSize; column < kWorkWidth; column++) {
		io_work[kSize - 1][column] *= last_scale;
	}

	for (int pivot = kSize - 1; pivot > 0; pivot--) {
		for (int row = 0; row < pivot; row++) {
			const real_t factor = io_work[row][pivot];
			if (row == pivot - 1) {
				const real_t scale = 1.0 / io_work[row][row];
				for (int column = kSize; column < kWorkWidth; column++) {
					io_work[row][column] = scale * (io_work[row][column] - io_work[pivot][column] * factor);
				}
			} else {
				for (int column = kSize; column < kWorkWidth; column++) {
					io_work[row][column] -= io_work[pivot][column] * factor;
				}
			}
		}
	}
}

// Two planes per eye whose meeting point with a cutting plane is one corner of that eye's view.
struct EyePlanePair {
	Plane first;
	Plane second;
};

// Which way a corner is picked from the two eyes: the point with the largest or the smallest value on
// one axis. The label names the corner in error messages.
struct CornerRule {
	int axis;
	bool keep_largest;
	const char *label;
};

// Cuts both eyes' plane pairs with in_cut and returns the more extreme point under the rule.
bool find_stereo_corner(const Plane &in_cut, const EyePlanePair (&in_pairs)[2], const CornerRule &in_rule, Vector3 &out_corner) {
	static const char *const eye_names[2] = { "left", "right" };
	Vector3 points[2];
	for (int eye = 0; eye < 2; eye++) {
		if (!in_cut.intersect_3(in_pairs[eye].first, in_pairs[eye].second, &points[eye])) {
			PRINT_ERROR(String("Can't determine ") + eye_names[eye] + " camera " + in_rule.label + " vector");
			return false;
		}
	}
	const real_t first = points[0][in_rule.axis];
	const real_t second = points[1][in_rule.axis];
	const bool second_wins = in_rule.keep_largest ? first < second : second < first;
	out_corner = second_wins ? points[1] : points[0];
	return true;
}

// A plane facing along -z through the midpoint of the two eyes' planes of the given kind.
Plane average_depth_plane(const Vector<Plane> (&in_eye_planes)[2], Projection::Planes in_kind) {
	const Vector3 center = (in_eye_planes[0][in_kind].get_center() + in_eye_planes[1][in_kind].get_center()) * 0.5;
	return Plane(Vector3(0.0, 0.0, -1.0), center);
}

struct FarCorner {
	Projection::Planes side;
	Projection::Planes edge;
	CornerRule rule;
};

// Top corners keep the highest point, bottom corners the lowest.
constexpr FarCorner kFarCorners[4] = {
	{ Projection::PLANE_LEFT, Projection::PLANE_TOP, { 1, true, "far/left/top" } },
	{ Projection::PLANE_LEFT, Projection::PLANE_BOTTOM, { 1, false, "far/left/bottom" } },
	{ Projection::PLANE_RIGHT, Projection::PLANE_TOP, { 1, true, "far/right/top" } },
	{ Projection::PLANE_RIGHT, Projection::PLANE_BOTTOM, { 1, false, "far/right/bottom" } },
};

} // namespace projection_parts

real_t Projection::determinant() const {
	// Starting from negative zero keeps the sign of a zero sum the same as adding the terms directly.
	real_t sum = -0.0f;
	for (const projection_parts::DeterminantTerm &term : projection_parts::kDeterminantTerms) {
		const real_t product = columns[0][term.rows[0]] * columns[1][term.rows[1]] * columns[2][term.rows[2]] * columns[3][term.rows[3]];
		sum += term.sign * product;
	}
	return sum;
}

void Projection::set_identity() {
	*this = Projection();
}

void Projection::set_zero() {
	*this = Projection(Vector4(0, 0, 0, 0), Vector4(0, 0, 0, 0), Vector4(0, 0, 0, 0), Vector4(0, 0, 0, 0));
}

Plane Projection::xform4(const Plane &in_vec4) const {
	const Vector4 result = xform(Vector4(in_vec4.normal.x, in_vec4.normal.y, in_vec4.normal.z, in_vec4.d));
	return Plane(result.x, result.y, result.z, result.w);
}

Vector4 Projection::xform(const Vector4 &in_vec4) const {
	return Vector4(
			projection_parts::row_dot(columns, 0, in_vec4),
			projection_parts::row_dot(columns, 1, in_vec4),
			projection_parts::row_dot(columns, 2, in_vec4),
			projection_parts::row_dot(columns, 3, in_vec4));
}

Vector4 Projection::xform_inv(const Vector4 &in_vec4) const {
	return Vector4(columns[0].dot(in_vec4), columns[1].dot(in_vec4), columns[2].dot(in_vec4), columns[3].dot(in_vec4));
}

void Projection::adjust_perspective_znear(real_t in_new_znear) {
	const real_t z_far = get_z_far();
	const real_t depth_range = z_far - in_new_znear;
	columns[2][2] = -(z_far + in_new_znear) / depth_range;
	columns[3][2] = -2 * in_new_znear * z_far / depth_range;
}

Projection Projection::create_depth_correction(bool in_flip_y) {
	Projection result;
	result.set_depth_correction(in_flip_y);
	return result;
}

Projection Projection::create_light_atlas_rect(const Rect2 &in_rect) {
	Projection result;
	result.set_light_atlas_rect(in_rect);
	return result;
}

Projection Projection::create_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov) {
	Projection result;
	result.set_perspective(in_fovy_degrees, in_aspect, in_z_near, in_z_far, in_flip_fov);
	return result;
}

Projection Projection::create_perspective_hmd(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov, int in_eye, real_t in_intraocular_dist, real_t in_convergence_dist) {
	Projection result;
	result.set_perspective(in_fovy_degrees, in_aspect, in_z_near, in_z_far, in_flip_fov, in_eye, in_intraocular_dist, in_convergence_dist);
	return result;
}

Projection Projection::create_for_hmd(int in_eye, real_t in_aspect, real_t in_intraocular_dist, real_t in_display_width, real_t in_display_to_lens, real_t in_oversample, real_t in_z_near, real_t in_z_far) {
	Projection result;
	result.set_for_hmd(in_eye, in_aspect, in_intraocular_dist, in_display_width, in_display_to_lens, in_oversample, in_z_near, in_z_far);
	return result;
}

Projection Projection::create_orthogonal(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_znear, real_t in_zfar) {
	Projection result;
	result.set_orthogonal(in_left, in_right, in_bottom, in_top, in_znear, in_zfar);
	return result;
}

Projection Projection::create_orthogonal_aspect(real_t in_size, real_t in_aspect, real_t in_znear, real_t in_zfar, bool in_flip_fov) {
	Projection result;
	result.set_orthogonal(in_size, in_aspect, in_znear, in_zfar, in_flip_fov);
	return result;
}

Projection Projection::create_frustum(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_near, real_t in_far) {
	Projection result;
	result.set_frustum(in_left, in_right, in_bottom, in_top, in_near, in_far);
	return result;
}

Projection Projection::create_frustum_aspect(real_t in_size, real_t in_aspect, Vector2 in_offset, real_t in_near, real_t in_far, bool in_flip_fov) {
	Projection result;
	result.set_frustum(in_size, in_aspect, in_offset, in_near, in_far, in_flip_fov);
	return result;
}

Projection Projection::create_fit_aabb(const AABB &in_aabb) {
	Projection result;
	result.scale_translate_to_fit(in_aabb);
	return result;
}

Projection Projection::create_combined_projection(const Projection &in_projection_a, const Transform3D &in_offset_a, const Projection &in_projection_b, const Transform3D &in_offset_b) {
	using namespace projection_parts;

	// The identity is what callers get back when a step below fails.
	Projection combined;

	const Vector<Plane> eye_planes[2] = {
		in_projection_a.get_projection_planes(in_offset_a),
		in_projection_b.get_projection_planes(in_offset_b),
	};

	// The combined camera sits where the horizon meets the left eye's left plane and the right eye's right plane.
	const Plane horizon(Vector3(0.0, 1.0, 0.0), Vector3());
	Vector3 origin;
	RETURN_VALUE_IF_MSG(
			!horizon.intersect_3(eye_planes[0][PLANE_LEFT], eye_planes[1][PLANE_RIGHT], &origin), combined, "Can't determine camera origin");

	// The depth planes sit halfway between the two eyes' planes. The far plane may end up closer than it
	// could be, because it is only an average.
	const Plane near_plane = average_depth_plane(eye_planes, PLANE_NEAR);
	const Plane far_plane = average_depth_plane(eye_planes, PLANE_FAR);

	// The top and bottom planes pass through the origin and the extreme far corners of both eyes.
	Vector3 far_corners[4];
	for (int i = 0; i < 4; i++) {
		const FarCorner &corner = kFarCorners[i];
		const EyePlanePair pairs[2] = {
			{ eye_planes[0][corner.side], eye_planes[0][corner.edge] },
			{ eye_planes[1][corner.side], eye_planes[1][corner.edge] },
		};
		if (!find_stereo_corner(far_plane, pairs, corner.rule, far_corners[i])) {
			return combined;
		}
	}
	const Plane top(origin, far_corners[0], far_corners[2]);
	const Plane bottom(origin, far_corners[1], far_corners[3]);

	// The near plane cut with the bottom and left planes gives the smallest x, and with the top and right
	// planes the largest x. Together with the extreme y values these bound the combined near rectangle.
	const EyePlanePair bottom_left_pairs[2] = {
		{ bottom, eye_planes[0][PLANE_LEFT] },
		{ bottom, eye_planes[1][PLANE_LEFT] },
	};
	const EyePlanePair top_right_pairs[2] = {
		{ top, eye_planes[0][PLANE_RIGHT] },
		{ top, eye_planes[1][PLANE_RIGHT] },
	};
	Vector3 min_vec;
	Vector3 max_vec;
	if (!find_stereo_corner(near_plane, bottom_left_pairs, { 0, false, "near/left/bottom" }, min_vec) ||
			!find_stereo_corner(near_plane, top_right_pairs, { 0, true, "near/right/top" }, max_vec)) {
		return combined;
	}

	// Held as float, like the original, so a double build rounds the clip distances the same way.
	float z_near = -near_plane.distance_to(origin);
	float z_far = -far_plane.distance_to(origin);
	z_near = MAX(z_near, origin.z + 0.01);
	z_far = MAX(z_far, z_near + 1.0);

	combined.set_frustum(min_vec.x, max_vec.x, min_vec.y, max_vec.y, z_near, z_far);

	// The frustum was built around the origin, so move the world by the opposite amount.
	const Transform3D move_to_origin(Basis(), -origin);
	combined = combined * Projection(move_to_origin);

	return combined;
}

Projection Projection::perspective_znear_adjusted(real_t in_new_znear) const {
	Projection result = *this;
	result.adjust_perspective_znear(in_new_znear);
	return result;
}

Plane Projection::get_projection_plane(Planes in_plane) const {
	if (in_plane < 0 || in_plane >= PLANE_BOTTOM + 1) {
		return Plane();
	}

	// Fast plane extraction from a combined view and projection matrix. See Gribb and Hartmann, "Fast
	// Extraction of Viewing Frustum Planes from the World-View-Projection Matrix".
	const projection_parts::PlaneRecipe &recipe = projection_parts::kPlaneRecipes[in_plane];
	Plane plane(
			columns[0][3] + recipe.sign * columns[0][recipe.row],
			columns[1][3] + recipe.sign * columns[1][recipe.row],
			columns[2][3] + recipe.sign * columns[2][recipe.row],
			columns[3][3] + recipe.sign * columns[3][recipe.row]);

	// The raw plane faces into the frustum. The planes are returned facing out.
	plane.normal = -plane.normal;
	plane.normalize();
	return plane;
}

Vector<Plane> Projection::get_projection_planes(const Transform3D &in_transform) const {
	Vector<Plane> planes;
	planes.resize(PLANE_BOTTOM + 1);
	Plane *out = planes.ptrw();
	for (int i = 0; i <= PLANE_BOTTOM; i++) {
		out[i] = in_transform.xform(get_projection_plane(Planes(i)));
	}
	return planes;
}

bool Projection::get_endpoints(const Transform3D &in_transform, Vector3 *out_points) const {
	// Going through an identity transform is deliberate: it is how the planes were always computed here.
	Plane planes[PLANE_BOTTOM + 1];
	const Transform3D identity;
	for (int i = 0; i <= PLANE_BOTTOM; i++) {
		planes[i] = identity.xform(get_projection_plane(Planes(i)));
	}

	// Corner i takes its depth plane from the first or second group of four, its side from the second
	// bit and its height from the first bit, which gives the order documented in the header.
	for (int i = 0; i < 8; i++) {
		const Planes depth = i < 4 ? PLANE_FAR : PLANE_NEAR;
		const Planes side = (i / 2) % 2 == 0 ? PLANE_LEFT : PLANE_RIGHT;
		const Planes height = i % 2 == 0 ? PLANE_TOP : PLANE_BOTTOM;

		Vector3 point;
		const bool meet = planes[depth].intersect_3(planes[side], planes[height], &point);
		RETURN_VALUE_IF(!meet, false);
		out_points[i] = in_transform.xform(point);
	}

	return true;
}

Projection Projection::flipped_y() const {
	Projection result = *this;
	result.flip_y();
	return result;
}

Projection Projection::jitter_offseted(const Vector2 &in_offset) const {
	Projection result = *this;
	result.add_jitter_offset(in_offset);
	return result;
}

void Projection::set_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov) {
	if (in_flip_fov) {
		in_fovy_degrees = get_fovy(in_fovy_degrees, 1.0 / in_aspect);
	}

	const real_t depth_range = in_z_far - in_z_near;
	const real_t half_angle = Math::deg_to_rad(in_fovy_degrees / 2.0);
	const real_t sine = Math::sin(half_angle);

	if ((depth_range == 0) || (sine == 0) || (in_aspect == 0)) {
		return;
	}
	const real_t cotangent = Math::cos(half_angle) / sine;

	*this = Projection(
			Vector4(cotangent / in_aspect, 0, 0, 0),
			Vector4(0, cotangent, 0, 0),
			Vector4(0, 0, -(in_z_far + in_z_near) / depth_range, -1),
			Vector4(0, 0, -2 * in_z_near * in_z_far / depth_range, 0));
}

void Projection::set_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov, int in_eye, real_t in_intraocular_dist, real_t in_convergence_dist) {
	if (in_flip_fov) {
		in_fovy_degrees = get_fovy(in_fovy_degrees, 1.0 / in_aspect);
	}

	const real_t y_max = in_z_near * std::tan(Math::deg_to_rad(in_fovy_degrees / 2.0));
	const real_t x_max = y_max * in_aspect;

	// Each eye looks at the same point, so its frustum slides sideways by an amount that grows with the
	// near distance, and the eye itself moves half the eye distance the other way. The center view has neither.
	const real_t frustum_shift = (in_intraocular_dist / 2.0) * in_z_near / in_convergence_dist;
	real_t eye_shift = 0.0;
	real_t eye_offset = 0.0;
	if (in_eye == 1) {
		eye_shift = frustum_shift;
		eye_offset = in_intraocular_dist / 2.0;
	} else if (in_eye == 2) {
		eye_shift = -frustum_shift;
		eye_offset = -in_intraocular_dist / 2.0;
	}

	set_frustum(-x_max + eye_shift, x_max + eye_shift, -y_max, y_max, in_z_near, in_z_far);

	Projection move_eye;
	move_eye.columns[3][0] = eye_offset;
	*this = *this * move_eye;
}

void Projection::set_for_hmd(int in_eye, real_t in_aspect, real_t in_intraocular_dist, real_t in_display_width, real_t in_display_to_lens, real_t in_oversample, real_t in_z_near, real_t in_z_far) {
	// Tangents of the view angles on the nose side, the outer side and above or below the eye. They
	// come from the display geometry alone, before the lens magnifies anything.
	real_t nose_tangent = (in_intraocular_dist * 0.5) / in_display_to_lens;
	real_t outer_tangent = ((in_display_width - in_intraocular_dist) * 0.5) / in_display_to_lens;
	real_t vertical_tangent = (in_display_width / 4.0) / in_display_to_lens;

	// Oversampling widens the view. How much is a trade between speed and the field of view given up.
	const real_t widening = ((nose_tangent + outer_tangent) * (in_oversample - 1.0)) / 2.0;
	nose_tangent += widening;
	outer_tangent += widening;
	vertical_tangent *= in_oversample;

	// The height always follows the width.
	vertical_tangent /= in_aspect;

	const real_t top = vertical_tangent * in_z_near;
	if (in_eye == 1) {
		set_frustum(-outer_tangent * in_z_near, nose_tangent * in_z_near, -top, top, in_z_near, in_z_far);
	} else if (in_eye == 2) {
		set_frustum(-nose_tangent * in_z_near, outer_tangent * in_z_near, -top, top, in_z_near, in_z_far);
	}
}

void Projection::set_orthogonal(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_znear, real_t in_zfar) {
	*this = Projection(
			Vector4(2.0 / (in_right - in_left), 0, 0, 0),
			Vector4(0, 2.0 / (in_top - in_bottom), 0, 0),
			Vector4(0, 0, -2.0 / (in_zfar - in_znear), 0),
			Vector4(-((in_right + in_left) / (in_right - in_left)), -((in_top + in_bottom) / (in_top - in_bottom)), -((in_zfar + in_znear) / (in_zfar - in_znear)), 1.0));
}

void Projection::set_orthogonal(real_t in_size, real_t in_aspect, real_t in_znear, real_t in_zfar, bool in_flip_fov) {
	if (!in_flip_fov) {
		in_size *= in_aspect;
	}

	set_orthogonal(-in_size / 2, +in_size / 2, -in_size / in_aspect / 2, +in_size / in_aspect / 2, in_znear, in_zfar);
}

void Projection::set_frustum(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_near, real_t in_far) {
	RETURN_IF(in_right <= in_left);
	RETURN_IF(in_top <= in_bottom);
	RETURN_IF(in_far <= in_near);

	const real_t x_scale = 2 * in_near / (in_right - in_left);
	const real_t y_scale = 2 * in_near / (in_top - in_bottom);

	// How far the frustum leans sideways and up, and the depth mapping.
	const real_t x_lean = (in_right + in_left) / (in_right - in_left);
	const real_t y_lean = (in_top + in_bottom) / (in_top - in_bottom);
	const real_t z_scale = -(in_far + in_near) / (in_far - in_near);
	const real_t z_shift = -2 * in_far * in_near / (in_far - in_near);

	*this = Projection(
			Vector4(x_scale, 0, 0, 0),
			Vector4(0, y_scale, 0, 0),
			Vector4(x_lean, y_lean, z_scale, -1),
			Vector4(0, 0, z_shift, 0));
}

void Projection::set_frustum(real_t in_size, real_t in_aspect, Vector2 in_offset, real_t in_near, real_t in_far, bool in_flip_fov) {
	if (!in_flip_fov) {
		in_size *= in_aspect;
	}

	set_frustum(-in_size / 2 + in_offset.x, +in_size / 2 + in_offset.x, -in_size / in_aspect / 2 + in_offset.y, +in_size / in_aspect / 2 + in_offset.y, in_near, in_far);
}

real_t Projection::get_z_far() const {
	return (columns[3][3] - columns[3][2]) / (columns[2][3] - columns[2][2]);
}

real_t Projection::get_z_near() const {
	return (columns[3][3] + columns[3][2]) / (columns[2][3] + columns[2][2]);
}

Vector2 Projection::get_viewport_half_extents() const {
	const real_t w = -get_z_near() * columns[2][3] + columns[3][3];
	return Vector2(w / columns[0][0], w / columns[1][1]);
}

Vector2 Projection::get_far_plane_half_extents() const {
	const real_t w = -get_z_far() * columns[2][3] + columns[3][3];
	return Vector2(w / columns[0][0], w / columns[1][1]);
}

Projection Projection::inverse() const {
	Projection result = *this;
	result.invert();
	return result;
}

void Projection::invert() {
	// The method is Gauss-Jordan elimination with row pivoting, taken from Mesa's util_invert_mat4x4 in
	// src/util/u_math.c. That code is MIT licensed, Copyright 2008 VMware, Inc., authored by Jacques Leroy.
	// This version loops over the rows and columns where the original wrote every step out.
	projection_parts::WorkMatrix work;
	projection_parts::load_work_matrix(columns, work);

	RETURN_IF_MSG(!projection_parts::eliminate_below_diagonal(work), "Cannot invert a singular projection matrix.");
	projection_parts::eliminate_above_diagonal(work);

	for (int row = 0; row < projection_parts::kSize; row++) {
		for (int column = 0; column < projection_parts::kSize; column++) {
			columns[column][row] = work[row][projection_parts::kSize + column];
		}
	}
}

void Projection::flip_y() {
	columns[1] = -columns[1];
}

bool Projection::is_same(const Projection &in_cam) const {
	return columns[0].is_same(in_cam.columns[0]) && columns[1].is_same(in_cam.columns[1]) && columns[2].is_same(in_cam.columns[2]) && columns[3].is_same(in_cam.columns[3]);
}

void Projection::set_depth_correction(bool in_flip_y, bool in_reverse_z, bool in_remap_z) {
	// Remapping squeezes depth from -1..1 into 0..1: the scale halves and half a unit of w is added back.
	const real_t z_magnitude = in_remap_z ? 0.5 : 1.0;
	const real_t z_scale = in_reverse_z ? -z_magnitude : z_magnitude;
	const real_t z_shift = in_remap_z ? 0.5 : 0.0;

	*this = Projection(
			Vector4(1, 0, 0, 0),
			Vector4(0, in_flip_y ? -1 : 1, 0, 0),
			Vector4(0, 0, z_scale, 0),
			Vector4(0, 0, z_shift, 1.0));
}

void Projection::set_light_bias() {
	*this = Projection(
			Vector4(0.5, 0, 0, 0),
			Vector4(0, 0.5, 0, 0),
			Vector4(0, 0, 0.5, 0),
			Vector4(0.5, 0.5, 0.5, 1.0));
}

void Projection::set_light_atlas_rect(const Rect2 &in_rect) {
	*this = Projection(
			Vector4(in_rect.size.width, 0, 0, 0),
			Vector4(0, in_rect.size.height, 0, 0),
			Vector4(0, 0, 1.0, 0),
			Vector4(in_rect.position.x, in_rect.position.y, 0, 1.0));
}

Projection::operator String() const {
	static const char *const column_names[4] = { "X", "Y", "Z", "W" };
	String text = "[";
	for (int i = 0; i < 4; i++) {
		if (i > 0) {
			text += ", ";
		}
		text += String(column_names[i]) + ": " + columns[i].operator String();
	}
	return text + "]";
}

real_t Projection::get_aspect() const {
	return columns[1][1] / columns[0][0];
}

int Projection::get_pixels_per_meter(int in_for_pixel_width) const {
	const real_t width = 2 * (-get_z_near() * columns[2][3] + columns[3][3]) / columns[0][0];
	// The result is cut to a whole number of pixels. A real number would be better, but callers expect an int.
	return in_for_pixel_width / width;
}

bool Projection::is_orthogonal() const {
	return columns[2][3] == 0.0;
}

real_t Projection::get_fov() const {
	if (columns[2][0] == 0) {
		return Math::rad_to_deg(2 * Math::atan2(1, columns[0][0]));
	}

	// With a sideways lean the left and right half angles differ, so they are measured separately.
	const real_t right = Math::atan2(columns[2][0] + 1, columns[0][0]);
	const real_t left = Math::atan2(columns[2][0] - 1, columns[0][0]);
	return Math::rad_to_deg(right - left);
}

real_t Projection::get_lod_multiplier() const {
	return 2 / columns[0][0];
}

void Projection::make_scale(const Vector3 &in_scale) {
	*this = Projection(
			Vector4(in_scale.x, 0, 0, 0),
			Vector4(0, in_scale.y, 0, 0),
			Vector4(0, 0, in_scale.z, 0),
			Vector4(0, 0, 0, 1));
}

void Projection::scale_translate_to_fit(const AABB &in_aabb) {
	const Vector3 min = in_aabb.position;
	const Vector3 max = in_aabb.position + in_aabb.size;

	*this = Projection(
			Vector4(2 / (max.x - min.x), 0, 0, 0),
			Vector4(0, 2 / (max.y - min.y), 0, 0),
			Vector4(0, 0, 2 / (max.z - min.z), 0),
			Vector4(-(max.x + min.x) / (max.x - min.x), -(max.y + min.y) / (max.y - min.y), -(max.z + min.z) / (max.z - min.z), 1));
}

void Projection::add_jitter_offset(const Vector2 &in_offset) {
	columns[3][0] += in_offset.x;
	columns[3][1] += in_offset.y;
}

Projection::operator Transform3D() const {
	Transform3D result;
	for (int column = 0; column < 3; column++) {
		for (int row = 0; row < 3; row++) {
			result.basis.rows[row][column] = columns[column][row];
		}
	}
	result.origin = Vector3(columns[3][0], columns[3][1], columns[3][2]);
	return result;
}

Projection::Projection(const Transform3D &in_transform) {
	const Basis &basis = in_transform.basis;
	for (int column = 0; column < 3; column++) {
		columns[column] = Vector4(basis.rows[0][column], basis.rows[1][column], basis.rows[2][column], 0.0);
	}
	columns[3] = Vector4(in_transform.origin.x, in_transform.origin.y, in_transform.origin.z, 1.0);
}
