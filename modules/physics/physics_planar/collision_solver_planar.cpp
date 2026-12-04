/**************************************************************************/
/*  collision_solver_planar.cpp                                               */

#include "collision_solver_planar.h"

#include "collision_solver_planar_sat.h"

#define collision_solver sat_2d_calculate_penetration
//#define collision_solver gjk_epa_calculate_penetration

bool OrblitCollisionSolver2D::solve_static_world_boundary(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, real_t in_margin) {
	const OrblitWorldBoundaryShape2D *world_boundary = static_cast<const OrblitWorldBoundaryShape2D *>(in_shape_A);
	if (in_shape_B->get_type() == PS2DE::SHAPE_WORLD_BOUNDARY) {
		return false;
	}

	Vector2 n = in_transform_A.basis_xform(world_boundary->get_normal()).normalized();
	Vector2 p = in_transform_A.xform(world_boundary->get_normal() * world_boundary->get_d());
	real_t d = n.dot(p);

	Vector2 supports[2];
	int support_count;

	in_shape_B->get_supports(in_transform_B.affine_inverse().basis_xform(-n).normalized(), supports, support_count);

	bool found = false;

	for (int i = 0; i < support_count; i++) {
		supports[i] += in_margin * supports[i].normalized();
		supports[i] = in_transform_B.xform(supports[i]);
		supports[i] += in_motion_B;
		real_t pd = n.dot(supports[i]);
		if (pd >= d) {
			continue;
		}
		found = true;

		Vector2 support_A = supports[i] - n * (pd - d);

		if (in_result_callback) {
			if (in_swap_result) {
				in_result_callback(supports[i], support_A, in_userdata);
			} else {
				in_result_callback(support_A, supports[i], in_userdata);
			}
		}
	}

	return found;
}

bool OrblitCollisionSolver2D::solve_separation_ray(const OrblitShape2D *in_shape_A, const Vector2 &in_motion_A, const Transform2D &in_transform_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, Vector2 *out_sep_axis, real_t in_margin) {
	const OrblitSeparationRayShape2D *ray = static_cast<const OrblitSeparationRayShape2D *>(in_shape_A);
	if (in_shape_B->get_type() == PS2DE::SHAPE_SEPARATION_RAY) {
		return false;
	}

	Vector2 from = in_transform_A.get_origin();
	Vector2 to = from + in_transform_A[1] * (ray->get_length() + in_margin);
	if (in_motion_A != Vector2()) {
		//not the best but should be enough
		Vector2 normal = (to - from).normalized();
		to += normal * MAX(0.0, normal.dot(in_motion_A));
	}
	Vector2 support_A = to;

	Transform2D invb = in_transform_B.affine_inverse();
	from = invb.xform(from);
	to = invb.xform(to);

	Vector2 p, n;
	if (!in_shape_B->intersect_segment(from, to, p, n)) {
		if (out_sep_axis) {
			*out_sep_axis = in_transform_A[1].normalized();
		}
		return false;
	}

	// Discard contacts when the ray is fully contained inside the shape.
	if (n == Vector2()) {
		if (out_sep_axis) {
			*out_sep_axis = in_transform_A[1].normalized();
		}
		return false;
	}

	// Discard contacts in the wrong direction.
	if (n.dot(from - to) < CMP_EPSILON) {
		if (out_sep_axis) {
			*out_sep_axis = in_transform_A[1].normalized();
		}
		return false;
	}

	Vector2 support_B = in_transform_B.xform(p);
	if (ray->get_slide_on_slope()) {
		Vector2 global_n = invb.basis_xform_inv(n).normalized();
		support_B = support_A + (support_B - support_A).length() * global_n;
	}

	if (in_result_callback) {
		if (in_swap_result) {
			in_result_callback(support_B, support_A, in_userdata);
		} else {
			in_result_callback(support_A, support_B, in_userdata);
		}
	}
	return true;
}

struct _ConcaveCollisionInfo2D {
	const Transform2D *transform_A = nullptr;
	const OrblitShape2D *shape_A = nullptr;
	const Transform2D *transform_B = nullptr;
	Vector2 motion_A;
	Vector2 motion_B;
	real_t margin_A = 0.0;
	real_t margin_B = 0.0;
	OrblitCollisionSolver2D::CallbackResult result_callback = nullptr;
	void *userdata = nullptr;
	bool swap_result = false;
	bool collided = false;
	int aabb_tests = 0;
	int collisions = 0;
	Vector2 *sep_axis = nullptr;
};

bool OrblitCollisionSolver2D::concave_callback(void *in_userdata, OrblitShape2D *in_convex) {
	_ConcaveCollisionInfo2D &cinfo = *(static_cast<_ConcaveCollisionInfo2D *>(in_userdata));
	cinfo.aabb_tests++;

	bool collided = collision_solver(cinfo.shape_A, *cinfo.transform_A, cinfo.motion_A, in_convex, *cinfo.transform_B, cinfo.motion_B, cinfo.result_callback, cinfo.userdata, cinfo.swap_result, cinfo.sep_axis, cinfo.margin_A, cinfo.margin_B);
	if (!collided) {
		return false;
	}

	cinfo.collided = true;
	cinfo.collisions++;

	// Stop at first collision if contacts are not needed.
	return !cinfo.result_callback;
}

bool OrblitCollisionSolver2D::solve_concave(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const Vector2 &in_motion_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, bool in_swap_result, Vector2 *out_sep_axis, real_t in_margin_A, real_t in_margin_B) {
	const OrblitConcaveShape2D *concave_B = static_cast<const OrblitConcaveShape2D *>(in_shape_B);

	_ConcaveCollisionInfo2D cinfo;
	cinfo.transform_A = &in_transform_A;
	cinfo.shape_A = in_shape_A;
	cinfo.transform_B = &in_transform_B;
	cinfo.motion_A = in_motion_A;
	cinfo.result_callback = in_result_callback;
	cinfo.userdata = in_userdata;
	cinfo.swap_result = in_swap_result;
	cinfo.collided = false;
	cinfo.collisions = 0;
	cinfo.sep_axis = out_sep_axis;
	cinfo.margin_A = in_margin_A;
	cinfo.margin_B = in_margin_B;

	cinfo.aabb_tests = 0;

	Transform2D rel_transform = in_transform_A;
	rel_transform.columns[2] -= in_transform_B.get_origin();

	// Quickly compute a local Rect2.
	Rect2 local_aabb;
	for (int i = 0; i < 2; i++) {
		Vector2 axis(in_transform_B.columns[i]);
		real_t axis_scale = 1.0 / axis.length();
		axis *= axis_scale;

		real_t smin = 0.0, smax = 0.0;
		in_shape_A->project_rangev(axis, rel_transform, smin, smax);
		smin *= axis_scale;
		smax *= axis_scale;

		local_aabb.position[i] = smin;
		local_aabb.size[i] = smax - smin;
	}
	// In case of motion, expand the Rect2 in the motion direction.
	if (in_motion_A != Vector2()) {
		Rect2 moved_aabb = local_aabb;
		moved_aabb.position += in_motion_A;
		local_aabb = local_aabb.merge(moved_aabb);
	}

	concave_B->cull(local_aabb, concave_callback, &cinfo);

	return cinfo.collided;
}

bool OrblitCollisionSolver2D::solve(const OrblitShape2D *in_shape_A, const Transform2D &in_transform_A, const Vector2 &in_motion_A, const OrblitShape2D *in_shape_B, const Transform2D &in_transform_B, const Vector2 &in_motion_B, CallbackResult in_result_callback, void *in_userdata, Vector2 *out_sep_axis, real_t in_margin_A, real_t in_margin_B) {
	PS2DE::ShapeType type_A = in_shape_A->get_type();
	PS2DE::ShapeType type_B = in_shape_B->get_type();
	bool concave_A = in_shape_A->is_concave();
	bool concave_B = in_shape_B->is_concave();
	real_t margin_A = in_margin_A, margin_B = in_margin_B;

	bool swap = false;

	if (type_A > type_B) {
		SWAP(type_A, type_B);
		SWAP(concave_A, concave_B);
		SWAP(margin_A, margin_B);
		swap = true;
	}

	if (type_A == PS2DE::SHAPE_WORLD_BOUNDARY) {
		if (type_B == PS2DE::SHAPE_WORLD_BOUNDARY) {
			PRINT_WARNING_ONCE("Collisions between world boundaries are not supported.");
			return false;
		}

		if (swap) {
			return solve_static_world_boundary(in_shape_B, in_transform_B, in_shape_A, in_transform_A, in_motion_A, in_result_callback, in_userdata, true, in_margin_A);
		} else {
			return solve_static_world_boundary(in_shape_A, in_transform_A, in_shape_B, in_transform_B, in_motion_B, in_result_callback, in_userdata, false, in_margin_B);
		}

	} else if (type_A == PS2DE::SHAPE_SEPARATION_RAY) {
		if (type_B == PS2DE::SHAPE_SEPARATION_RAY) {
			PRINT_WARNING_ONCE("Collisions between two rays are not supported.");
			return false; //no ray-ray
		}

		if (swap) {
			return solve_separation_ray(in_shape_B, in_motion_B, in_transform_B, in_shape_A, in_transform_A, in_result_callback, in_userdata, true, out_sep_axis, in_margin_B);
		} else {
			return solve_separation_ray(in_shape_A, in_motion_A, in_transform_A, in_shape_B, in_transform_B, in_result_callback, in_userdata, false, out_sep_axis, in_margin_A);
		}

	} else if (concave_B) {
		if (concave_A) {
			PRINT_WARNING_ONCE("Collisions between two concave shapes are not supported.");
			return false;
		}

		if (!swap) {
			return solve_concave(in_shape_A, in_transform_A, in_motion_A, in_shape_B, in_transform_B, in_motion_B, in_result_callback, in_userdata, false, out_sep_axis, margin_A, margin_B);
		} else {
			return solve_concave(in_shape_B, in_transform_B, in_motion_B, in_shape_A, in_transform_A, in_motion_A, in_result_callback, in_userdata, true, out_sep_axis, margin_A, margin_B);
		}

	} else {
		return collision_solver(in_shape_A, in_transform_A, in_motion_A, in_shape_B, in_transform_B, in_motion_B, in_result_callback, in_userdata, false, out_sep_axis, margin_A, margin_B);
	}
}
