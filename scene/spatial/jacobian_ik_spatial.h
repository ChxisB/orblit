/**************************************************************************/
/*  jacobian_ik_spatial.h                                                      */

#pragma once

#include "scene/spatial/iterate_ik_spatial.h"

class JacobianIK3D : public IterateIK3D {
	ORBLIT_CLASS(JacobianIK3D, IterateIK3D);

protected:
	virtual void _solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) override;
};
