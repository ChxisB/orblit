/**************************************************************************/
/*  gjk_epa.h                                                             */

#pragma once

#include "collision_solver_spatial.h"
#include "shape_spatial.h"

bool gjk_epa_calculate_penetration(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, OrblitCollisionSolver3D::CallbackResult in_result_callback, void *in_userdata, bool in_swap = false, real_t in_margin_A = 0.0, real_t in_margin_B = 0.0);
bool gjk_epa_calculate_distance(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, Vector3 &out_result_A, Vector3 &out_result_B);
