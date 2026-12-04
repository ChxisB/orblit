/**************************************************************************/
/*  collision_solver_planar.h                                                 */

#pragma once

#include "shape_planar.h"

class OrblitCollisionSolver2D {
public:
	typedef void (*CallbackResult)(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata);

private:
	static bool solve_static_world_boundary(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, real_t in_margin = 0);
	static bool concave_callback(void *in_userdata, OrblitShape2D *in_convex);
	static bool solve_concave(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const Vector2 &in_motion_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, Vector2 *out_sep_axis = nullptr, real_t in_margin_A = 0, real_t in_margin_B = 0);
	static bool solve_separation_ray(const OrblitShape2D *in_shape_A, const Vector2 &in_motion_A, const Transform2D &in_transform_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, Vector2 *out_sep_axis = nullptr, real_t in_margin = 0);

public:
	static bool solve(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const Vector2 &in_motion_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, Vector2 *out_sep_axis = nullptr, real_t in_margin_A = 0, real_t in_margin_B = 0);
};
