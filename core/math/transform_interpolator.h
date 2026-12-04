/**************************************************************************/
/*  transform_interpolator.h                                              */

#pragma once

#include "core/math/math_defs.h"
#include "core/math/vector3.h"

// Keep all the functions for fixed timestep interpolation together.
// There are two stages involved:
// Finding a method, for determining the interpolation method between two
// keyframes (which are physics ticks).
// And applying that pre-determined method.

// Pre-determining the method makes sense because it is expensive and often
// several frames may occur between each physics tick, which will make it cheaper
// than performing every frame.

struct Transform2D;
struct Transform3D;
struct Basis;
struct Quaternion;

class TransformInterpolator {
public:
	enum Method {
		INTERP_LERP,
		INTERP_SLERP,
		INTERP_SCALED_SLERP,
	};

private:
	_FORCE_INLINE_ static bool _sign(real_t in_val) { return in_val >= 0; }
	static real_t _vec3_sum(const Vector3 &in_pt) { return in_pt.x + in_pt.y + in_pt.z; }
	static real_t _vec3_normalize(Vector3 &in_vec_arg);
	_FORCE_INLINE_ static bool _vec3_is_equal_approx(const Vector3 &in_a_arg, const Vector3 &in_b_arg, real_t in_tolerance) {
		return Math::is_equal_approx(in_a_arg.x, in_b_arg.x, in_tolerance) && Math::is_equal_approx(in_a_arg.y, in_b_arg.y, in_tolerance) && Math::is_equal_approx(in_a_arg.z, in_b_arg.z, in_tolerance);
	}
	static Vector3 _basis_orthonormalize(Basis &out_basis);
	static Method _test_basis(Basis in_basis, bool out_needed_normalize, Quaternion &out_quat);
	static Basis _basis_slerp_unchecked(Basis in_from, Basis in_to, real_t in_fraction);
	static Quaternion _quat_slerp_unchecked(const Quaternion &in_from, const Quaternion &in_to, real_t in_fraction);
	static Quaternion _basis_to_quat_unchecked(const Basis &in_basis);
	static bool _basis_is_orthogonal(const Basis &in_basis, real_t in_epsilon = 0.01f);
	static bool _basis_is_orthogonal_any_scale(const Basis &in_basis);

	static void interpolate_basis_linear(const Basis &in_prev, const Basis &in_curr, Basis &out_result, real_t in_fraction);
	static void interpolate_basis_scaled_slerp(Basis in_prev, Basis in_curr, Basis &out_result, real_t in_fraction);

public:
	static void interpolate_transform_2d(const Transform2D &in_prev, const Transform2D &in_curr, Transform2D &out_result, real_t in_fraction);

	// Generic functions, use when you don't know what method should be used, e.g. from a script.
	// These will be slower.
	static void interpolate_transform_3d(const Transform3D &in_prev, const Transform3D &in_curr, Transform3D &out_result, real_t in_fraction);
	static void interpolate_basis(const Basis &in_prev, const Basis &in_curr, Basis &out_result, real_t in_fraction);

	// Optimized function when you know ahead of time the method.
	static void interpolate_transform_3d_via_method(const Transform3D &in_prev, const Transform3D &in_curr, Transform3D &out_result, real_t in_fraction, Method in_method);
	static void interpolate_basis_via_method(const Basis &in_prev, const Basis &in_curr, Basis &out_result, real_t in_fraction, Method in_method);

	static real_t checksum_transform_3d(const Transform3D &in_transform);

	static Method find_method(const Basis &in_a_arg, const Basis &in_b_arg);
};
