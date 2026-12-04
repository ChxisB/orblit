/**************************************************************************/
/*  projection.h                                                          */
/**************************************************************************/

#pragma once

#include "core/math/vector3.h"
#include "core/math/vector4.h"

// Vector only appears as the result of get_projection_planes.
template <typename T>
class Vector;

// The shapes the fitting and plane functions take.
struct AABB;
struct Plane;
struct Rect2;

// The transform and the 2D vector only appear in signatures.
struct Transform3D;
struct Vector2;

// A 4x4 matrix for projections and other clip space math. It is stored as four column vectors, so the
// entry in row r of column c is columns[c][r]. The default value is the identity.
struct [[nodiscard]] Projection {
	// The six sides of the view frustum. The value is the index into the planes that
	// get_projection_planes returns.
	enum Planes {
		PLANE_NEAR, // The side closest to the eye.
		PLANE_FAR, // The side furthest from the eye.
		PLANE_LEFT, // The left side of the view.
		PLANE_TOP, // The top side of the view.
		PLANE_RIGHT, // The right side of the view.
		PLANE_BOTTOM, // The bottom side of the view.
	};

	Vector4 columns[4] = {
		{ 1, 0, 0, 0 },
		{ 0, 1, 0, 0 },
		{ 0, 0, 1, 0 },
		{ 0, 0, 0, 1 },
	};

	constexpr const Vector4 &operator[](int in_axis) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return columns[in_axis];
	}

	constexpr Vector4 &operator[](int in_axis) {
		ASSERT_IN_DEV_BUILD((unsigned int)in_axis < 4);
		return columns[in_axis];
	}

	// The set_ functions overwrite the whole matrix. The perspective and frustum ones leave it as it
	// was when the arguments describe nothing: no depth range, no aspect ratio or reversed bounds.
	void set_identity();
	void set_zero();

	// Scale and offset that map clip space from -1..1 to 0..1, for looking up a shadow map.
	void set_light_bias();

	// Fixes up the depth range and orientation of the renderer. in_flip_y negates y. in_reverse_z
	// makes the near plane 1 and the far plane 0. in_remap_z moves depth from -1..1 to 0..1.
	void set_depth_correction(bool in_flip_y = true, bool in_reverse_z = true, bool in_remap_z = true);

	// Scales and moves a unit square to the given rectangle of a light atlas.
	void set_light_atlas_rect(const Rect2 &in_rect);

	// Perspective from a vertical field of view in degrees. in_flip_fov reads the angle as horizontal.
	void set_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov = false);

	// Stereo perspective. in_eye 1 is the left eye and 2 is the right eye, anything else gives the center view.
	void set_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov, int in_eye, real_t in_intraocular_dist, real_t in_convergence_dist);

	// Frustum of a headset eye, from the lens geometry. Only eyes 1 (left) and 2 (right) change the matrix.
	void set_for_hmd(int in_eye, real_t in_aspect, real_t in_intraocular_dist, real_t in_display_width, real_t in_display_to_lens, real_t in_oversample, real_t in_z_near, real_t in_z_far);

	void set_orthogonal(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_znear, real_t in_zfar);

	// Orthogonal view of the given height, or width when in_flip_fov is set.
	void set_orthogonal(real_t in_size, real_t in_aspect, real_t in_znear, real_t in_zfar, bool in_flip_fov = false);

	void set_frustum(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_near, real_t in_far);

	// Frustum of the given height, or width when in_flip_fov is set, moved sideways by in_offset.
	void set_frustum(real_t in_size, real_t in_aspect, Vector2 in_offset, real_t in_near, real_t in_far, bool in_flip_fov = false);

	// Replaces the near plane of a perspective matrix and keeps the far plane.
	void adjust_perspective_znear(real_t in_new_znear);

	// Each create_ function builds a new matrix with the set_ function of the same name.
	static Projection create_depth_correction(bool in_flip_y);
	static Projection create_light_atlas_rect(const Rect2 &in_rect);
	static Projection create_perspective(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov = false);
	static Projection create_perspective_hmd(real_t in_fovy_degrees, real_t in_aspect, real_t in_z_near, real_t in_z_far, bool in_flip_fov, int in_eye, real_t in_intraocular_dist, real_t in_convergence_dist);
	static Projection create_for_hmd(int in_eye, real_t in_aspect, real_t in_intraocular_dist, real_t in_display_width, real_t in_display_to_lens, real_t in_oversample, real_t in_z_near, real_t in_z_far);
	static Projection create_orthogonal(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_znear, real_t in_zfar);
	static Projection create_orthogonal_aspect(real_t in_size, real_t in_aspect, real_t in_znear, real_t in_zfar, bool in_flip_fov = false);
	static Projection create_frustum(real_t in_left, real_t in_right, real_t in_bottom, real_t in_top, real_t in_near, real_t in_far);
	static Projection create_frustum_aspect(real_t in_size, real_t in_aspect, Vector2 in_offset, real_t in_near, real_t in_far, bool in_flip_fov = false);

	// Scales and moves the box to fill clip space.
	static Projection create_fit_aabb(const AABB &in_aabb);

	// One frustum that contains the views of two eyes, used to cull and shade a stereo pair once.
	// Returns the identity when the eye frusta do not intersect in a usable way.
	static Projection create_combined_projection(const Projection &in_projection_a, const Transform3D &in_offset_a, const Projection &in_projection_b, const Transform3D &in_offset_b);

	Projection perspective_znear_adjusted(real_t in_new_znear) const;
	Projection flipped_y() const;
	Projection jitter_offseted(const Vector2 &in_offset) const;

	// Vertical field of view in degrees that matches a horizontal one at the given aspect ratio.
	static real_t get_fovy(real_t in_fovx, real_t in_aspect) {
		return Math::rad_to_deg(Math::atan(in_aspect * Math::tan(Math::deg_to_rad(in_fovx) * 0.5)) * 2.0);
	}

	// The getters in this group read single matrix entries instead of solving the matrix. They are
	// right for the matrices the set_ functions build: a projection along the z axis with
	// z-facing near and far planes. Only the half extents also need a symmetric frustum.

	// Distance from the eye to the far plane.
	real_t get_z_far() const;

	// Distance from the eye to the near plane.
	real_t get_z_near() const;

	// Width of the view divided by its height.
	real_t get_aspect() const;

	// Horizontal field of view in degrees.
	real_t get_fov() const;

	// True when the matrix has no perspective divide.
	bool is_orthogonal() const;

	// Half the width and half the height of the view where the near plane cuts it.
	Vector2 get_viewport_half_extents() const;

	// Half the width and half the height of the view where the far plane cuts it.
	Vector2 get_far_plane_half_extents() const;

	// How many pixels cover one meter at the near plane when the view is in_for_pixel_width pixels
	// wide. The result is cut to a whole number.
	int get_pixels_per_meter(int in_for_pixel_width) const;

	// Two divided by the x scale of the matrix. A wider view gives a larger value.
	real_t get_lod_multiplier() const;

	// One side of the view frustum, facing out of it. Any other value gives a zero plane.
	Plane get_projection_plane(Planes in_plane) const;

	// All six frustum planes in the order of the Planes enum, moved by in_transform.
	Vector<Plane> get_projection_planes(const Transform3D &in_transform) const;

	// Writes the eight frustum corners moved by in_transform: the four far corners first, then the
	// four near ones, each as left top, left bottom, right top, right bottom. Returns false when two
	// planes do not meet.
	bool get_endpoints(const Transform3D &in_transform, Vector3 *out_points) const;

	// Inversion leaves the matrix unchanged and prints an error when it is singular.
	void invert();
	Projection inverse() const;
	real_t determinant() const;

	constexpr Projection operator*(const Projection &in_matrix) const;

	Plane xform4(const Plane &in_vec4) const;
	_FORCE_INLINE_ Vector3 xform(const Vector3 &in_vec3) const;

	Vector4 xform(const Vector4 &in_vec4) const;

	// Multiplies by the transpose.
	Vector4 xform_inv(const Vector4 &in_vec4) const;

	explicit operator String() const;

	void scale_translate_to_fit(const AABB &in_aabb);
	void add_jitter_offset(const Vector2 &in_offset);
	void make_scale(const Vector3 &in_scale);

	// Keeps the upper 3x3 block and the translation column, and drops the last row.
	operator Transform3D() const;

	void flip_y();

	// Exact equality of every entry, except that two NaN entries count as equal.
	bool is_same(const Projection &in_cam) const;

	constexpr bool operator==(const Projection &in_cam) const {
		for (uint32_t i = 0; i < 4; i++) {
			for (uint32_t j = 0; j < 4; j++) {
				if (columns[i][j] != in_cam.columns[i][j]) {
					return false;
				}
			}
		}
		return true;
	}

	constexpr bool operator!=(const Projection &in_cam) const {
		return !(*this == in_cam);
	}

	Projection() = default;
	constexpr Projection(const Vector4 &in_x, const Vector4 &in_y, const Vector4 &in_z, const Vector4 &in_w) :
			columns{ in_x, in_y, in_z, in_w } {}
	constexpr Projection(real_t in_xx, real_t in_xy, real_t in_xz, real_t in_xw, real_t in_yx, real_t in_yy, real_t in_yz, real_t in_yw, real_t in_zx, real_t in_zy, real_t in_zz, real_t in_zw, real_t in_wx, real_t in_wy, real_t in_wz, real_t in_ww) :
			columns{
				{ in_xx, in_xy, in_xz, in_xw },
				{ in_yx, in_yy, in_yz, in_yw },
				{ in_zx, in_zy, in_zz, in_zw },
				{ in_wx, in_wy, in_wz, in_ww },
			} {}

	// The transform becomes the upper 3x3 block and the translation column of a matrix whose last row is 0, 0, 0, 1.
	Projection(const Transform3D &in_transform);
};

constexpr Projection Projection::operator*(const Projection &in_matrix) const {
	Projection product;

	for (int out_column = 0; out_column < 4; out_column++) {
		for (int out_row = 0; out_row < 4; out_row++) {
			real_t sum = 0;
			for (int k = 0; k < 4; k++) {
				sum += columns[k][out_row] * in_matrix.columns[out_column][k];
			}
			product.columns[out_column][out_row] = sum;
		}
	}

	return product;
}

Vector3 Projection::xform(const Vector3 &in_vec3) const {
	const Vector3 transformed(
			columns[0][0] * in_vec3.x + columns[1][0] * in_vec3.y + columns[2][0] * in_vec3.z + columns[3][0],
			columns[0][1] * in_vec3.x + columns[1][1] * in_vec3.y + columns[2][1] * in_vec3.z + columns[3][1],
			columns[0][2] * in_vec3.x + columns[1][2] * in_vec3.y + columns[2][2] * in_vec3.z + columns[3][2]);
	const real_t w = columns[0][3] * in_vec3.x + columns[1][3] * in_vec3.y + columns[2][3] * in_vec3.z + columns[3][3];
	return transformed / w;
}
