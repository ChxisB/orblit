/**************************************************************************/
/*  collision_solver_planar_sat.h                                             */

#pragma once

#include "collision_solver_planar.h"

bool sat_2d_calculate_penetration(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const Vector2 &in_motion_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, OrblitCollisionSolver2D::CallbackResult in_result_callback, void *in_userdata, bool in_swap = false, Vector2 *sep_axis = nullptr, real_t in_margin_A = 0, real_t in_margin_B = 0);
