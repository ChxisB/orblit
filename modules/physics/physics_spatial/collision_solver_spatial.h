/**************************************************************************/
/*  collision_solver_spatial.h                                                 */

#pragma once

#include "shape_spatial.h"

class OrblitCollisionSolver3D {
public:
	typedef void (*CallbackResult)(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata);

private:
	static bool soft_body_query_callback(uint32_t in_node_index, void *in_userdata);
	static void soft_body_contact_callback(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata);
	static bool soft_body_concave_callback(void *in_userdata, OrblitShape3D *in_convex);
	static bool concave_callback(void *in_userdata, OrblitShape3D *in_convex);
	static bool solve_static_world_boundary(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, real_t in_margin = 0, real_t in_plane_margin = 0);
	static bool solve_separation_ray(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, real_t in_margin = 0);
	static bool solve_soft_body(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result);
	static bool solve_concave(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, real_t in_margin_A = 0, real_t in_margin_B = 0);
	static bool concave_distance_callback(void *in_userdata, OrblitShape3D *in_convex);
	static bool solve_distance_world_boundary(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, Vector3 &out_point_A, Vector3 &out_point_B);

public:
	static bool solve_static(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, Vector3 *out_sep_axis = nullptr, real_t in_margin_A = 0, real_t in_margin_B = 0);
	static bool solve_distance(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, Vector3 &out_point_A, Vector3 &out_point_B, const AABB &in_concave_hint, Vector3 *out_sep_axis = nullptr);
};
