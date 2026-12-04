/**************************************************************************/
/*  jolt_math_funcs.h                                                     */

#pragma once

#include "core/math/transform_spatial.h"

class JoltMath {
public:
	// Note that `in_basis` is mutated to be right-handed orthonormal.
	static void decompose(Basis &in_basis, Vector3 &out_scale);

	// Note that `in_transform` is mutated to be right-handed orthonormal.
	static _FORCE_INLINE_ void decompose(Transform3D &in_transform, Vector3 &out_scale) {
		decompose(in_transform.basis, out_scale);
	}

	static _FORCE_INLINE_ void decomposed(const Basis &in_basis, Basis &out_new_basis, Vector3 &out_scale) {
		Basis new_basis = in_basis;
		decompose(new_basis, out_scale);
		out_new_basis = new_basis;
	}

	static _FORCE_INLINE_ void decomposed(const Transform3D &in_transform, Transform3D &out_new_transform, Vector3 &out_scale) {
		Transform3D new_transform;
		decompose(new_transform, out_scale);
		out_new_transform = new_transform;
	}
};
