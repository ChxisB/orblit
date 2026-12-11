/**************************************************************************/
/*  space_spatial.cpp                                                          */

#include "space_spatial.h"

#include "area_pair_spatial.h"
#include "body_pair_spatial.h"
#include "collision_solver_spatial.h"
#include "physics_system_spatial.h"

#include "core/config/project_settings.h"

#define TEST_MOTION_MARGIN_MIN_VALUE 0.0001
#define TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR 0.05

_FORCE_INLINE_ static bool _can_collide_with(OrblitCollisionObject3D *in_object, uint32_t in_collision_mask, bool in_collide_with_bodies, bool in_collide_with_areas) {
	if (!(in_object->get_collision_layer() & in_collision_mask)) {
		return false;
	}

	if (in_object->get_type() == OrblitCollisionObject3D::TYPE_AREA && !in_collide_with_areas) {
		return false;
	}

	if (in_object->get_type() == OrblitCollisionObject3D::TYPE_BODY && !in_collide_with_bodies) {
		return false;
	}

	if (in_object->get_type() == OrblitCollisionObject3D::TYPE_SOFT_BODY && !in_collide_with_bodies) {
		return false;
	}

	return true;
}

int OrblitPhysicsDirectSpaceState3D::intersect_point(const PS3DT::PointParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) {
	RETURN_VALUE_IF(space->locked, false);
	int amount = space->broadphase->cull_point(in_parameters.position, space->intersection_query_results, OrblitSpace3D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);
	int cc = 0;

	//Transform3D ai = in_xform.affine_inverse();

	for (int i = 0; i < amount; i++) {
		if (cc >= in_result_max) {
			break;
		}

		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		//area can't be picked by ray (default)

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue;
		}

		const OrblitCollisionObject3D *col_obj = space->intersection_query_results[i];
		int shape_idx = space->intersection_query_subindex_results[i];

		Transform3D inv_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);
		inv_xform.affine_invert();

		if (!col_obj->get_shape(shape_idx)->intersect_point(inv_xform.xform(in_parameters.position))) {
			continue;
		}

		out_results[cc].collider_id = col_obj->get_instance_id();
		out_results[cc].rid = col_obj->get_self();
		out_results[cc].shape = shape_idx;

		cc++;
	}

	return cc;
}

namespace {
// The nearest hit so far for one ray. The broadphase offers candidates nearest
// box first and stops once none can beat the limit that visit returns.
struct RayQuery {
	const PS3DT::RayParameters &parameters;
	Vector3 begin;
	Vector3 direction;
	real_t inv_length_squared;

	real_t best = 2;
	Vector3 point;
	Vector3 normal;
	int face_index = -1;
	int shape = -1;
	const OrblitCollisionObject3D *object = nullptr;

	RayQuery(const PS3DT::RayParameters &in_parameters) :
			parameters(in_parameters),
			begin(in_parameters.from),
			direction(in_parameters.to - in_parameters.from) {
		const real_t length_squared = direction.length_squared();
		inv_length_squared = length_squared > 0 ? 1 / length_squared : 0;
	}

	real_t visit(OrblitCollisionObject3D *in_object, int in_shape, real_t in_limit) {
		if (!_can_collide_with(in_object, parameters.collision_mask, parameters.collide_with_bodies, parameters.collide_with_areas) ||
				(parameters.pick_ray && !in_object->is_ray_pickable()) ||
				parameters.exclude.has(in_object->get_self())) {
			return in_limit;
		}

		// Two point transforms cost less than multiplying the matrices first.
		const Transform3D &shape_inv = in_object->get_shape_inv_transform(in_shape);
		const Transform3D &body_inv = in_object->get_inv_transform();
		const Vector3 local_from = shape_inv.xform(body_inv.xform(parameters.from));
		const Vector3 local_to = shape_inv.xform(body_inv.xform(parameters.to));
		const OrblitShape3D *shape_ptr = in_object->get_shape(in_shape);

		if (shape_ptr->intersect_point(local_from)) {
			// A shape holding the start point is a hit at the start, or ignored.
			if (!parameters.hit_from_inside || best <= 0) {
				return in_limit;
			}
			_record(0, begin, Vector3(), -1, in_shape, in_object);
			return 0;
		}

		Vector3 shape_point, shape_normal;
		int shape_face_index = -1;
		if (!shape_ptr->intersect_segment(local_from, local_to, shape_point, shape_normal, shape_face_index, parameters.hit_back_faces)) {
			return in_limit;
		}

		shape_point = in_object->get_transform().xform(in_object->get_shape_transform(in_shape).xform(shape_point));
		const real_t t = (shape_point - begin).dot(direction) * inv_length_squared;
		if (t >= best) {
			return in_limit;
		}
		const Vector3 world_normal = body_inv.basis.xform_inv(shape_inv.basis.xform_inv(shape_normal)).normalized();
		_record(t, shape_point, world_normal, shape_face_index, in_shape, in_object);
		return MIN(t, in_limit);
	}

	static real_t visit_candidate(OrblitCollisionObject3D *in_object, int in_shape, real_t in_limit, void *in_query) {
		return static_cast<RayQuery *>(in_query)->visit(in_object, in_shape, in_limit);
	}

private:
	void _record(real_t in_t, const Vector3 &in_point, const Vector3 &in_normal, int in_face_index, int in_shape, const OrblitCollisionObject3D *in_object) {
		best = in_t;
		point = in_point;
		normal = in_normal;
		face_index = in_face_index;
		shape = in_shape;
		object = in_object;
	}
};
} //namespace

bool OrblitPhysicsDirectSpaceState3D::intersect_ray(const PS3DT::RayParameters &in_parameters, PS3DT::RayResult &out_result) {
	RETURN_VALUE_IF(space->locked, false);

	RayQuery query(in_parameters);
	space->broadphase->ray_nearest(in_parameters.from, in_parameters.to, RayQuery::visit_candidate, &query);

	if (!query.object) {
		return false;
	}

	out_result.collider_id = query.object->get_instance_id();
	out_result.normal = query.normal;
	out_result.face_index = query.face_index;
	out_result.position = query.point;
	out_result.rid = query.object->get_self();
	out_result.shape = query.shape;

	return true;
}

int OrblitPhysicsDirectSpaceState3D::intersect_shape(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) {
	if (in_result_max <= 0) {
		return 0;
	}

	OrblitShape3D *shape = OrblitPhysicsSystem3D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, 0);

	AABB aabb = in_parameters.transform.xform(shape->get_aabb());

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace3D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	int cc = 0;

	//Transform3D ai = in_xform.affine_inverse();

	for (int i = 0; i < amount; i++) {
		if (cc >= in_result_max) {
			break;
		}

		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		//area can't be picked by ray (default)

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue;
		}

		const OrblitCollisionObject3D *col_obj = space->intersection_query_results[i];
		int shape_idx = space->intersection_query_subindex_results[i];

		if (!OrblitCollisionSolver3D::solve_static(shape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), nullptr, nullptr, nullptr, in_parameters.margin, 0)) {
			continue;
		}

		if (out_results) {
			out_results[cc].collider_id = col_obj->get_instance_id();
			out_results[cc].rid = col_obj->get_self();
			out_results[cc].shape = shape_idx;
		}

		cc++;
	}

	return cc;
}

bool OrblitPhysicsDirectSpaceState3D::cast_motion(const PS3DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe, PS3DT::ShapeRestInfo *out_info_arg) {
	OrblitShape3D *shape = OrblitPhysicsSystem3D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	AABB aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.merge(AABB(aabb.position + in_parameters.motion, aabb.size)); //motion
	aabb = aabb.grow(in_parameters.margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace3D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	real_t best_safe = 1;
	real_t best_unsafe = 1;

	Transform3D xform_inv = in_parameters.transform.affine_inverse();
	OrblitMotionShape3D mshape;
	mshape.shape = shape;
	mshape.motion = xform_inv.basis.xform(in_parameters.motion);

	bool best_first = true;

	Vector3 motion_normal = in_parameters.motion.normalized();

	Vector3 closest_A, closest_B;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue; //ignore excluded
		}

		const OrblitCollisionObject3D *col_obj = space->intersection_query_results[i];
		int shape_idx = space->intersection_query_subindex_results[i];

		Vector3 point_A, point_B;
		Vector3 sep_axis = motion_normal;

		Transform3D col_obj_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);
		//test initial overlap, does it collide if going all the way?
		if (OrblitCollisionSolver3D::solve_distance(&mshape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj_xform, point_A, point_B, aabb, &sep_axis)) {
			continue;
		}

		//test initial overlap, ignore objects it's inside of.
		sep_axis = motion_normal;

		if (!OrblitCollisionSolver3D::solve_distance(shape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj_xform, point_A, point_B, aabb, &sep_axis)) {
			continue;
		}

		//just do kinematic solving
		real_t low = 0.0;
		real_t hi = 1.0;
		real_t fraction_coeff = 0.5;
		for (int j = 0; j < 8; j++) { //steps should be customizable..
			real_t fraction = low + (hi - low) * fraction_coeff;

			mshape.motion = xform_inv.basis.xform(in_parameters.motion * fraction);

			Vector3 lA, lB;
			Vector3 sep = motion_normal; //important optimization for this to work fast enough
			bool collided = !OrblitCollisionSolver3D::solve_distance(&mshape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj_xform, lA, lB, aabb, &sep);

			if (collided) {
				hi = fraction;
				if ((j == 0) || (low > 0.0)) { // Did it not collide before?
					// When alternating or first iteration, use dichotomy.
					fraction_coeff = 0.5;
				} else {
					// When colliding again, converge faster towards low fraction
					// for more accurate results with long motions that collide near the start.
					fraction_coeff = 0.25;
				}
			} else {
				point_A = lA;
				point_B = lB;
				low = fraction;
				if ((j == 0) || (hi < 1.0)) { // Did it collide before?
					// When alternating or first iteration, use dichotomy.
					fraction_coeff = 0.5;
				} else {
					// When not colliding again, converge faster towards high fraction
					// for more accurate results with long motions that collide near the end.
					fraction_coeff = 0.75;
				}
			}
		}

		if (low < best_safe) {
			best_first = true; //force reset
			best_safe = low;
			best_unsafe = hi;
		}

		if (out_info_arg && (best_first || (point_A.distance_squared_to(point_B) < closest_A.distance_squared_to(closest_B) && low <= best_safe))) {
			closest_A = point_A;
			closest_B = point_B;
			out_info_arg->collider_id = col_obj->get_instance_id();
			out_info_arg->rid = col_obj->get_self();
			out_info_arg->shape = shape_idx;
			out_info_arg->point = closest_B;
			out_info_arg->normal = (closest_A - closest_B).normalized();
			best_first = false;
			if (col_obj->get_type() == OrblitCollisionObject3D::TYPE_BODY) {
				const OrblitBody3D *body = static_cast<const OrblitBody3D *>(col_obj);
				Vector3 rel_vec = closest_B - (body->get_transform().origin + body->get_center_of_mass());
				out_info_arg->linear_velocity = body->get_linear_velocity() + (body->get_angular_velocity()).cross(rel_vec);
			}
		}
	}

	in_closest_safe = best_safe;
	in_closest_unsafe = best_unsafe;

	return true;
}

bool OrblitPhysicsDirectSpaceState3D::collide_shape(const PS3DT::ShapeParameters &in_parameters, Vector3 *out_results, int in_result_max, int &out_result_count) {
	if (in_result_max <= 0) {
		return false;
	}

	OrblitShape3D *shape = OrblitPhysicsSystem3D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	AABB aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.grow(in_parameters.margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace3D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	bool collided = false;
	out_result_count = 0;

	OrblitPhysicsSystem3D::CollCbkData cbk;
	cbk.max = in_result_max;
	cbk.amount = 0;
	cbk.ptr = out_results;
	OrblitCollisionSolver3D::CallbackResult cbkres = OrblitPhysicsSystem3D::_shape_col_cbk;

	OrblitPhysicsSystem3D::CollCbkData *cbkptr = &cbk;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		const OrblitCollisionObject3D *col_obj = space->intersection_query_results[i];

		if (in_parameters.exclude.has(col_obj->get_self())) {
			continue;
		}

		int shape_idx = space->intersection_query_subindex_results[i];

		if (OrblitCollisionSolver3D::solve_static(shape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), cbkres, cbkptr, nullptr, in_parameters.margin)) {
			collided = true;
		}
	}

	out_result_count = cbk.amount;

	return collided;
}

struct _RestResultData {
	const OrblitCollisionObject3D *object = nullptr;
	int local_shape = 0;
	int shape = 0;
	Vector3 contact;
	Vector3 normal;
	real_t len = 0.0;
};

struct _RestCallbackData {
	const OrblitCollisionObject3D *object = nullptr;
	int local_shape = 0;
	int shape = 0;

	real_t min_allowed_depth = 0.0;

	_RestResultData best_result;

	int max_results = 0;
	int result_count = 0;
	_RestResultData *other_results = nullptr;
};

static void _rest_cbk_result(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata) {
	_RestCallbackData *rd = static_cast<_RestCallbackData *>(in_userdata);

	Vector3 contact_rel = in_point_B - in_point_A;
	real_t len = contact_rel.length();
	if (len < rd->min_allowed_depth) {
		return;
	}

	bool is_best_result = (len > rd->best_result.len);

	if (rd->other_results && rd->result_count > 0) {
		// Consider as new result by default.
		int prev_result_count = rd->result_count++;

		int result_index = 0;
		real_t tested_len = is_best_result ? rd->best_result.len : len;
		for (; result_index < prev_result_count - 1; ++result_index) {
			if (tested_len > rd->other_results[result_index].len) {
				// Reusing a previous result.
				rd->result_count--;
				break;
			}
		}

		if (result_index < rd->max_results - 1) {
			_RestResultData &result = rd->other_results[result_index];

			if (is_best_result) {
				// Keep the previous best result as separate result.
				result = rd->best_result;
			} else {
				// Keep this result as separate result.
				result.len = len;
				result.contact = in_point_B;
				result.normal = normal;
				result.object = rd->object;
				result.shape = rd->shape;
				result.local_shape = rd->local_shape;
			}
		} else {
			// Discarding this result.
			rd->result_count--;
		}
	} else if (is_best_result) {
		rd->result_count = 1;
	}

	if (!is_best_result) {
		return;
	}

	rd->best_result.len = len;
	rd->best_result.contact = in_point_B;
	rd->best_result.normal = normal;
	rd->best_result.object = rd->object;
	rd->best_result.shape = rd->shape;
	rd->best_result.local_shape = rd->local_shape;
}

bool OrblitPhysicsDirectSpaceState3D::rest_info(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeRestInfo *out_info_arg) {
	OrblitShape3D *shape = OrblitPhysicsSystem3D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	real_t margin = MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE);

	AABB aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.grow(margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace3D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	_RestCallbackData rcd;

	// Allowed depth can't be lower than motion length, in order to handle contacts at low speed.
	real_t motion_length = in_parameters.motion.length();
	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;
	rcd.min_allowed_depth = MIN(motion_length, min_contact_depth);

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		const OrblitCollisionObject3D *col_obj = space->intersection_query_results[i];

		if (in_parameters.exclude.has(col_obj->get_self())) {
			continue;
		}

		int shape_idx = space->intersection_query_subindex_results[i];

		rcd.object = col_obj;
		rcd.shape = shape_idx;
		bool sc = OrblitCollisionSolver3D::solve_static(shape, in_parameters.transform, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), _rest_cbk_result, &rcd, nullptr, margin);
		if (!sc) {
			continue;
		}
	}

	if (rcd.best_result.len == 0 || !rcd.best_result.object) {
		return false;
	}

	out_info_arg->collider_id = rcd.best_result.object->get_instance_id();
	out_info_arg->shape = rcd.best_result.shape;
	out_info_arg->normal = rcd.best_result.normal;
	out_info_arg->point = rcd.best_result.contact;
	out_info_arg->rid = rcd.best_result.object->get_self();
	if (rcd.best_result.object->get_type() == OrblitCollisionObject3D::TYPE_BODY) {
		const OrblitBody3D *body = static_cast<const OrblitBody3D *>(rcd.best_result.object);
		Vector3 rel_vec = rcd.best_result.contact - (body->get_transform().origin + body->get_center_of_mass());
		out_info_arg->linear_velocity = body->get_linear_velocity() + (body->get_angular_velocity()).cross(rel_vec);

	} else {
		out_info_arg->linear_velocity = Vector3();
	}

	return true;
}

Vector3 OrblitPhysicsDirectSpaceState3D::get_closest_point_to_object_volume(RID in_object, const Vector3 in_point) const {
	OrblitCollisionObject3D *obj = OrblitPhysicsSystem3D::orblit_singleton->area_owner.get_or_null(in_object);
	if (!obj) {
		obj = OrblitPhysicsSystem3D::orblit_singleton->body_owner.get_or_null(in_object);
	}
	RETURN_VALUE_IF_NULL(obj, Vector3());

	RETURN_VALUE_IF(obj->get_space() != space, Vector3());

	real_t min_distance = 1e20;
	Vector3 min_point;

	bool shapes_found = false;

	for (int i = 0; i < obj->get_shape_count(); i++) {
		if (obj->is_shape_disabled(i)) {
			continue;
		}

		Transform3D shape_xform = obj->get_transform() * obj->get_shape_transform(i);
		OrblitShape3D *shape = obj->get_shape(i);

		Vector3 point = shape->get_closest_point_to(shape_xform.affine_inverse().xform(in_point));
		point = shape_xform.xform(point);

		real_t dist = point.distance_to(in_point);
		if (dist < min_distance) {
			min_distance = dist;
			min_point = point;
		}
		shapes_found = true;
	}

	if (!shapes_found) {
		return obj->get_transform().origin; //no shapes found, use distance to origin.
	} else {
		return min_point;
	}
}

OrblitPhysicsDirectSpaceState3D::OrblitPhysicsDirectSpaceState3D() {
	space = nullptr;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////

int OrblitSpace3D::_cull_aabb_for_body(OrblitBody3D *in_body, const AABB &in_aabb_arg) {
	int amount = broadphase->cull_aabb(in_aabb_arg, intersection_query_results, INTERSECTION_QUERY_MAX, intersection_query_subindex_results);

	for (int i = 0; i < amount; i++) {
		bool keep = true;

		if (intersection_query_results[i] == in_body) {
			keep = false;
		} else if (intersection_query_results[i]->get_type() == OrblitCollisionObject3D::TYPE_AREA) {
			keep = false;
		} else if (intersection_query_results[i]->get_type() == OrblitCollisionObject3D::TYPE_SOFT_BODY) {
			keep = false;
		} else if (!in_body->collides_with(static_cast<OrblitBody3D *>(intersection_query_results[i]))) {
			keep = false;
		} else if (static_cast<OrblitBody3D *>(intersection_query_results[i])->has_exception(in_body->get_self()) || in_body->has_exception(intersection_query_results[i]->get_self())) {
			keep = false;
		}

		if (!keep) {
			if (i < amount - 1) {
				SWAP(intersection_query_results[i], intersection_query_results[amount - 1]);
				SWAP(intersection_query_subindex_results[i], intersection_query_subindex_results[amount - 1]);
			}

			amount--;
			i--;
		}
	}

	return amount;
}

bool OrblitSpace3D::test_body_motion(OrblitBody3D *in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result) {
	//give me back regular physics engine logic
	//this is madness
	//and most people using this function will think
	//what it does is simpler than using physics
	//this took about a week to get right..
	//but is it right? who knows at this point..

	RETURN_VALUE_IF(in_parameters.max_collisions < 0 || in_parameters.max_collisions > PS3DT::MotionResult::MAX_COLLISIONS, false);

	if (out_result) {
		*out_result = PS3DT::MotionResult();
	}

	AABB body_aabb;
	bool shapes_found = false;

	for (int i = 0; i < in_body->get_shape_count(); i++) {
		if (in_body->is_shape_disabled(i)) {
			continue;
		}

		if (!shapes_found) {
			body_aabb = in_body->get_shape_aabb(i);
			shapes_found = true;
		} else {
			body_aabb = body_aabb.merge(in_body->get_shape_aabb(i));
		}
	}

	if (!shapes_found) {
		if (out_result) {
			out_result->travel = in_parameters.motion;
		}

		return false;
	}

	real_t margin = MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE);

	// Undo the currently transform the physics server is aware of and apply the provided one
	body_aabb = in_parameters.from.xform(in_body->get_inv_transform().xform(body_aabb));
	body_aabb = body_aabb.grow(margin);

	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;

	real_t motion_length = in_parameters.motion.length();
	Vector3 motion_normal = in_parameters.motion / motion_length;

	Transform3D body_transform = in_parameters.from;

	bool recovered = false;

	{
		//STEP 1, FREE BODY IF STUCK

		const int max_results = 32;
		int recover_attempts = recovery_iterations;
		Vector3 sr[max_results * 2];
		real_t priorities[max_results];

		do {
			OrblitPhysicsSystem3D::CollCbkData cbk;
			cbk.max = max_results;
			cbk.amount = 0;
			cbk.ptr = sr;

			OrblitPhysicsSystem3D::CollCbkData *cbkptr = &cbk;
			OrblitCollisionSolver3D::CallbackResult cbkres = OrblitPhysicsSystem3D::_shape_col_cbk;
			int priority_amount = 0;

			bool collided = false;

			int amount = _cull_aabb_for_body(in_body, body_aabb);

			for (int j = 0; j < in_body->get_shape_count(); j++) {
				if (in_body->is_shape_disabled(j)) {
					continue;
				}

				Transform3D body_shape_xform = body_transform * in_body->get_shape_transform(j);
				OrblitShape3D *body_shape = in_body->get_shape(j);

				for (int i = 0; i < amount; i++) {
					const OrblitCollisionObject3D *col_obj = intersection_query_results[i];
					if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
						continue;
					}
					if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
						continue;
					}

					int shape_idx = intersection_query_subindex_results[i];

					if (OrblitCollisionSolver3D::solve_static(body_shape, body_shape_xform, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), cbkres, cbkptr, nullptr, margin)) {
						collided = cbk.amount > 0;
					}
					while (cbk.amount > priority_amount) {
						priorities[priority_amount] = col_obj->get_collision_priority();
						priority_amount++;
					}
				}
			}

			if (!collided) {
				break;
			}

			real_t inv_total_weight = 0.0;
			for (int i = 0; i < cbk.amount; i++) {
				inv_total_weight += priorities[i];
			}
			inv_total_weight = Math::is_zero_approx(inv_total_weight) ? 1.0 : (real_t)cbk.amount / inv_total_weight;

			recovered = true;

			Vector3 recover_motion;
			for (int i = 0; i < cbk.amount; i++) {
				Vector3 a = sr[i * 2 + 0];
				Vector3 b = sr[i * 2 + 1];

				// Compute plane on b towards a.
				Vector3 n = (a - b).normalized();
				real_t d = n.dot(b);

				// Compute depth on recovered motion.
				real_t depth = n.dot(a + recover_motion) - d;
				if (depth > min_contact_depth + CMP_EPSILON) {
					// Only recover if there is penetration.
					recover_motion -= n * (depth - min_contact_depth) * recovery_amount * priorities[i] * inv_total_weight;
				}
			}

			if (recover_motion == Vector3()) {
				collided = false;
				break;
			}

			body_transform.origin += recover_motion;
			body_aabb.position += recover_motion;

			recover_attempts--;

		} while (recover_attempts);
	}

	real_t safe = 1.0;
	real_t unsafe = 1.0;
	int best_shape = -1;

	{
		// STEP 2 ATTEMPT MOTION

		AABB motion_aabb = body_aabb;
		motion_aabb.position += in_parameters.motion;
		motion_aabb = motion_aabb.merge(body_aabb);

		int amount = _cull_aabb_for_body(in_body, motion_aabb);

		for (int j = 0; j < in_body->get_shape_count(); j++) {
			if (in_body->is_shape_disabled(j)) {
				continue;
			}

			OrblitShape3D *body_shape = in_body->get_shape(j);

			// Colliding separation rays allows to properly snap to the ground,
			// otherwise it's not needed in regular motion.
			if (!in_parameters.collide_separation_ray && (body_shape->get_type() == PS3DE::SHAPE_SEPARATION_RAY)) {
				// When slide on slope is on, separation ray shape acts like a regular shape.
				if (!static_cast<OrblitSeparationRayShape3D *>(body_shape)->get_slide_on_slope()) {
					continue;
				}
			}

			Transform3D body_shape_xform = body_transform * in_body->get_shape_transform(j);

			Transform3D body_shape_xform_inv = body_shape_xform.affine_inverse();
			OrblitMotionShape3D mshape;
			mshape.shape = body_shape;
			mshape.motion = body_shape_xform_inv.basis.xform(in_parameters.motion);

			bool stuck = false;

			real_t best_safe = 1;
			real_t best_unsafe = 1;

			for (int i = 0; i < amount; i++) {
				const OrblitCollisionObject3D *col_obj = intersection_query_results[i];
				if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
					continue;
				}
				if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
					continue;
				}

				int shape_idx = intersection_query_subindex_results[i];

				//test initial overlap, does it collide if going all the way?
				Vector3 point_A, point_B;
				Vector3 sep_axis = motion_normal;

				Transform3D col_obj_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);
				//test initial overlap, does it collide if going all the way?
				if (OrblitCollisionSolver3D::solve_distance(&mshape, body_shape_xform, col_obj->get_shape(shape_idx), col_obj_xform, point_A, point_B, motion_aabb, &sep_axis)) {
					continue;
				}
				sep_axis = motion_normal;

				if (!OrblitCollisionSolver3D::solve_distance(body_shape, body_shape_xform, col_obj->get_shape(shape_idx), col_obj_xform, point_A, point_B, motion_aabb, &sep_axis)) {
					stuck = true;
					break;
				}

				//just do kinematic solving
				real_t low = 0.0;
				real_t hi = 1.0;
				real_t fraction_coeff = 0.5;
				for (int k = 0; k < 8; k++) { //steps should be customizable..
					real_t fraction = low + (hi - low) * fraction_coeff;

					mshape.motion = body_shape_xform_inv.basis.xform(in_parameters.motion * fraction);

					Vector3 lA, lB;
					Vector3 sep = motion_normal; //important optimization for this to work fast enough
					bool collided = !OrblitCollisionSolver3D::solve_distance(&mshape, body_shape_xform, col_obj->get_shape(shape_idx), col_obj_xform, lA, lB, motion_aabb, &sep);

					if (collided) {
						hi = fraction;
						if ((k == 0) || (low > 0.0)) { // Did it not collide before?
							// When alternating or first iteration, use dichotomy.
							fraction_coeff = 0.5;
						} else {
							// When colliding again, converge faster towards low fraction
							// for more accurate results with long motions that collide near the start.
							fraction_coeff = 0.25;
						}
					} else {
						point_A = lA;
						point_B = lB;
						low = fraction;
						if ((k == 0) || (hi < 1.0)) { // Did it collide before?
							// When alternating or first iteration, use dichotomy.
							fraction_coeff = 0.5;
						} else {
							// When not colliding again, converge faster towards high fraction
							// for more accurate results with long motions that collide near the end.
							fraction_coeff = 0.75;
						}
					}
				}

				if (low < best_safe) {
					best_safe = low;
					best_unsafe = hi;
				}
			}

			if (stuck) {
				safe = 0;
				unsafe = 0;
				best_shape = j; //sadly it's the best
				break;
			}
			if (best_safe == 1.0) {
				continue;
			}
			if (best_safe < safe) {
				safe = best_safe;
				unsafe = best_unsafe;
				best_shape = j;
			}
		}
	}

	bool collided = false;
	if ((in_parameters.recovery_as_collision && recovered) || (safe < 1)) {
		if (safe >= 1) {
			best_shape = -1; //no best shape with cast, reset to -1
		}

		//it collided, let's get the rest info in unsafe advance
		Transform3D ugt = body_transform;
		ugt.origin += in_parameters.motion * unsafe;

		_RestResultData results[PS3DT::MotionResult::MAX_COLLISIONS];

		_RestCallbackData rcd;
		if (in_parameters.max_collisions > 1) {
			rcd.max_results = in_parameters.max_collisions;
			rcd.other_results = results;
		}

		// Allowed depth can't be lower than motion length, in order to handle contacts at low speed.
		rcd.min_allowed_depth = MIN(motion_length, min_contact_depth);

		body_aabb.position += in_parameters.motion * unsafe;
		int amount = _cull_aabb_for_body(in_body, body_aabb);

		int from_shape = best_shape != -1 ? best_shape : 0;
		int to_shape = best_shape != -1 ? best_shape + 1 : in_body->get_shape_count();

		for (int j = from_shape; j < to_shape; j++) {
			if (in_body->is_shape_disabled(j)) {
				continue;
			}

			Transform3D body_shape_xform = ugt * in_body->get_shape_transform(j);
			OrblitShape3D *body_shape = in_body->get_shape(j);

			for (int i = 0; i < amount; i++) {
				const OrblitCollisionObject3D *col_obj = intersection_query_results[i];
				if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
					continue;
				}
				if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
					continue;
				}

				int shape_idx = intersection_query_subindex_results[i];

				rcd.object = col_obj;
				rcd.shape = shape_idx;
				rcd.local_shape = j;
				bool sc = OrblitCollisionSolver3D::solve_static(body_shape, body_shape_xform, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), _rest_cbk_result, &rcd, nullptr, margin);
				if (!sc) {
					continue;
				}
			}
		}

		if (rcd.result_count > 0) {
			if (out_result) {
				for (int collision_index = 0; collision_index < rcd.result_count; ++collision_index) {
					const _RestResultData &result = (collision_index > 0) ? rcd.other_results[collision_index - 1] : rcd.best_result;

					PS3DT::MotionCollision &collision = out_result->collisions[collision_index];

					collision.collider = result.object->get_self();
					collision.collider_id = result.object->get_instance_id();
					collision.collider_shape = result.shape;
					collision.local_shape = result.local_shape;
					collision.normal = result.normal;
					collision.position = result.contact;
					collision.depth = result.len;

					const OrblitBody3D *body = static_cast<const OrblitBody3D *>(result.object);

					Vector3 rel_vec = result.contact - (body->get_transform().origin + body->get_center_of_mass());
					collision.collider_velocity = body->get_linear_velocity() + (body->get_angular_velocity()).cross(rel_vec);
					collision.collider_angular_velocity = body->get_angular_velocity();
				}

				out_result->travel = safe * in_parameters.motion;
				out_result->remainder = in_parameters.motion - safe * in_parameters.motion;
				out_result->travel += (body_transform.get_origin() - in_parameters.from.get_origin());

				out_result->collision_safe_fraction = safe;
				out_result->collision_unsafe_fraction = unsafe;

				out_result->collision_count = rcd.result_count;
				out_result->collision_depth = rcd.best_result.len;
			}

			collided = true;
		}
	}

	if (!collided && out_result) {
		out_result->travel = in_parameters.motion;
		out_result->remainder = Vector3();
		out_result->travel += (body_transform.get_origin() - in_parameters.from.get_origin());

		out_result->collision_safe_fraction = 1.0;
		out_result->collision_unsafe_fraction = 1.0;
		out_result->collision_depth = 0.0;
	}

	return collided;
}

// Assumes a valid collision pair, this should have been checked beforehand in the BVH or octree.
void *OrblitSpace3D::_broadphase_pair(OrblitCollisionObject3D *A, int in_subindex_A, OrblitCollisionObject3D *B, int in_subindex_B, void *in_self) {
	OrblitCollisionObject3D::Type type_A = A->get_type();
	OrblitCollisionObject3D::Type type_B = B->get_type();
	if (type_A > type_B) {
		SWAP(A, B);
		SWAP(in_subindex_A, in_subindex_B);
		SWAP(type_A, type_B);
	}

	OrblitSpace3D *self = static_cast<OrblitSpace3D *>(in_self);

	self->collision_pairs++;

	if (type_A == OrblitCollisionObject3D::TYPE_AREA) {
		OrblitArea3D *area = static_cast<OrblitArea3D *>(A);
		if (type_B == OrblitCollisionObject3D::TYPE_AREA) {
			OrblitArea3D *area_b = static_cast<OrblitArea3D *>(B);
			OrblitArea2Pair3D *area2_pair = heap_new(OrblitArea2Pair3D(area_b, in_subindex_B, area, in_subindex_A));
			return area2_pair;
		} else if (type_B == OrblitCollisionObject3D::TYPE_SOFT_BODY) {
			OrblitSoftBody3D *softbody = static_cast<OrblitSoftBody3D *>(B);
			OrblitAreaSoftBodyPair3D *soft_area_pair = heap_new(OrblitAreaSoftBodyPair3D(softbody, in_subindex_B, area, in_subindex_A));
			return soft_area_pair;
		} else {
			OrblitBody3D *body = static_cast<OrblitBody3D *>(B);
			OrblitAreaPair3D *area_pair = heap_new(OrblitAreaPair3D(body, in_subindex_B, area, in_subindex_A));
			return area_pair;
		}
	} else if (type_A == OrblitCollisionObject3D::TYPE_BODY) {
		if (type_B == OrblitCollisionObject3D::TYPE_SOFT_BODY) {
			OrblitBodySoftBodyPair3D *soft_pair = heap_new(OrblitBodySoftBodyPair3D(static_cast<OrblitBody3D *>(A), in_subindex_A, static_cast<OrblitSoftBody3D *>(B)));
			return soft_pair;
		} else {
			OrblitBodyPair3D *b = heap_new(OrblitBodyPair3D(static_cast<OrblitBody3D *>(A), in_subindex_A, static_cast<OrblitBody3D *>(B), in_subindex_B));
			return b;
		}
	} else {
		// Soft Body/Soft Body, not supported.
	}

	return nullptr;
}

void OrblitSpace3D::_broadphase_unpair(OrblitCollisionObject3D *A, int in_subindex_A, OrblitCollisionObject3D *B, int in_subindex_B, void *in_data_arg, void *in_self) {
	if (!in_data_arg) {
		return;
	}

	OrblitSpace3D *self = static_cast<OrblitSpace3D *>(in_self);
	self->collision_pairs--;
	OrblitConstraint3D *c = static_cast<OrblitConstraint3D *>(in_data_arg);
	heap_delete(c);
}

const SelfList<OrblitBody3D>::List &OrblitSpace3D::get_active_body_list() const {
	return active_list;
}

void OrblitSpace3D::body_add_to_active_list(SelfList<OrblitBody3D> *in_body) {
	active_list.add(in_body);
}

void OrblitSpace3D::body_remove_from_active_list(SelfList<OrblitBody3D> *in_body) {
	active_list.remove(in_body);
}

void OrblitSpace3D::body_add_to_mass_properties_update_list(SelfList<OrblitBody3D> *in_body) {
	mass_properties_update_list.add(in_body);
}

void OrblitSpace3D::body_remove_from_mass_properties_update_list(SelfList<OrblitBody3D> *in_body) {
	mass_properties_update_list.remove(in_body);
}

OrblitBroadPhase3D *OrblitSpace3D::get_broadphase() {
	return broadphase;
}

void OrblitSpace3D::add_object(OrblitCollisionObject3D *in_object) {
	RETURN_IF(objects.has(in_object));
	objects.insert(in_object);
}

void OrblitSpace3D::remove_object(OrblitCollisionObject3D *in_object) {
	RETURN_IF(!objects.has(in_object));
	objects.erase(in_object);
}

const HashSet<OrblitCollisionObject3D *> &OrblitSpace3D::get_objects() const {
	return objects;
}

void OrblitSpace3D::body_add_to_state_query_list(SelfList<OrblitBody3D> *in_body) {
	state_query_list.add(in_body);
}

void OrblitSpace3D::body_remove_from_state_query_list(SelfList<OrblitBody3D> *in_body) {
	state_query_list.remove(in_body);
}

void OrblitSpace3D::area_add_to_monitor_query_list(SelfList<OrblitArea3D> *in_area) {
	monitor_query_list.add(in_area);
}

void OrblitSpace3D::area_remove_from_monitor_query_list(SelfList<OrblitArea3D> *in_area) {
	monitor_query_list.remove(in_area);
}

void OrblitSpace3D::area_add_to_moved_list(SelfList<OrblitArea3D> *in_area) {
	area_moved_list.add(in_area);
}

void OrblitSpace3D::area_remove_from_moved_list(SelfList<OrblitArea3D> *in_area) {
	area_moved_list.remove(in_area);
}

const SelfList<OrblitArea3D>::List &OrblitSpace3D::get_moved_area_list() const {
	return area_moved_list;
}

const SelfList<OrblitSoftBody3D>::List &OrblitSpace3D::get_active_soft_body_list() const {
	return active_soft_body_list;
}

void OrblitSpace3D::soft_body_add_to_active_list(SelfList<OrblitSoftBody3D> *in_soft_body) {
	active_soft_body_list.add(in_soft_body);
}

void OrblitSpace3D::soft_body_remove_from_active_list(SelfList<OrblitSoftBody3D> *in_soft_body) {
	active_soft_body_list.remove(in_soft_body);
}

void OrblitSpace3D::call_queries() {
	while (state_query_list.first()) {
		OrblitBody3D *b = state_query_list.first()->self();
		state_query_list.remove(state_query_list.first());
		b->call_queries();
	}

	while (monitor_query_list.first()) {
		OrblitArea3D *a = monitor_query_list.first()->self();
		monitor_query_list.remove(monitor_query_list.first());
		a->call_queries();
	}
}

void OrblitSpace3D::setup() {
	contact_debug_count = 0;
	while (mass_properties_update_list.first()) {
		mass_properties_update_list.first()->self()->update_mass_properties();
		mass_properties_update_list.remove(mass_properties_update_list.first());
	}
}

void OrblitSpace3D::update(OrblitCrew3D &in_crew) {
	broadphase->update(in_crew);
}

void OrblitSpace3D::set_param(PS3DE::SpaceParameter in_param, real_t in_value) {
	switch (in_param) {
		case PS3DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS:
			contact_recycle_radius = in_value;
			break;
		case PS3DE::SPACE_PARAM_CONTACT_MAX_SEPARATION:
			contact_max_separation = in_value;
			break;
		case PS3DE::SPACE_PARAM_CONTACT_MAX_ALLOWED_PENETRATION:
			contact_max_allowed_penetration = in_value;
			break;
		case PS3DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS:
			contact_bias = in_value;
			break;
		case PS3DE::SPACE_PARAM_BODY_LINEAR_VELOCITY_SLEEP_THRESHOLD:
			body_linear_velocity_sleep_threshold = in_value;
			break;
		case PS3DE::SPACE_PARAM_BODY_ANGULAR_VELOCITY_SLEEP_THRESHOLD:
			body_angular_velocity_sleep_threshold = in_value;
			break;
		case PS3DE::SPACE_PARAM_BODY_TIME_TO_SLEEP:
			body_time_to_sleep = in_value;
			break;
		case PS3DE::SPACE_PARAM_SOLVER_ITERATIONS:
			solver_iterations = in_value;
			break;
	}
}

real_t OrblitSpace3D::get_param(PS3DE::SpaceParameter in_param) const {
	switch (in_param) {
		case PS3DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS:
			return contact_recycle_radius;
		case PS3DE::SPACE_PARAM_CONTACT_MAX_SEPARATION:
			return contact_max_separation;
		case PS3DE::SPACE_PARAM_CONTACT_MAX_ALLOWED_PENETRATION:
			return contact_max_allowed_penetration;
		case PS3DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS:
			return contact_bias;
		case PS3DE::SPACE_PARAM_BODY_LINEAR_VELOCITY_SLEEP_THRESHOLD:
			return body_linear_velocity_sleep_threshold;
		case PS3DE::SPACE_PARAM_BODY_ANGULAR_VELOCITY_SLEEP_THRESHOLD:
			return body_angular_velocity_sleep_threshold;
		case PS3DE::SPACE_PARAM_BODY_TIME_TO_SLEEP:
			return body_time_to_sleep;
		case PS3DE::SPACE_PARAM_SOLVER_ITERATIONS:
			return solver_iterations;
	}
	return 0;
}

void OrblitSpace3D::lock() {
	locked = true;
}

void OrblitSpace3D::unlock() {
	locked = false;
}

bool OrblitSpace3D::is_locked() const {
	return locked;
}

OrblitPhysicsDirectSpaceState3D *OrblitSpace3D::get_direct_state() {
	return direct_access;
}

OrblitSpace3D::OrblitSpace3D() {
	body_linear_velocity_sleep_threshold = GET_PROJECT_SETTING("physics/spatial/sleep_threshold_linear");
	body_angular_velocity_sleep_threshold = GET_PROJECT_SETTING("physics/spatial/sleep_threshold_angular");
	body_time_to_sleep = GET_PROJECT_SETTING("physics/spatial/time_before_sleep");
	max_linear_velocity = GET_PROJECT_SETTING("physics/spatial/max_linear_velocity");
	max_angular_velocity = GET_PROJECT_SETTING("physics/spatial/max_angular_velocity");
	solver_iterations = GET_PROJECT_SETTING("physics/spatial/solver/solver_iterations");
	contact_recycle_radius = GET_PROJECT_SETTING("physics/spatial/solver/contact_recycle_radius");
	contact_max_separation = GET_PROJECT_SETTING("physics/spatial/solver/contact_max_separation");
	contact_max_allowed_penetration = GET_PROJECT_SETTING("physics/spatial/solver/contact_max_allowed_penetration");
	contact_bias = GET_PROJECT_SETTING("physics/spatial/solver/default_contact_bias");
	// A spring needs a frequency, a contact weighs itself by the speculative distance, and recovery runs at least once.
	solver_springs.contact_hertz = MAX(real_t(GET_PROJECT_SETTING("physics/spatial/solver/contact_hertz")), 1.0);
	solver_springs.contact_damping_ratio = GET_PROJECT_SETTING("physics/spatial/solver/contact_damping_ratio");
	solver_springs.push_speed = GET_PROJECT_SETTING("physics/spatial/solver/contact_push_speed");
	solver_springs.joint_hertz = MAX(real_t(GET_PROJECT_SETTING("physics/spatial/solver/joint_hertz")), 1.0);
	solver_springs.joint_damping_ratio = GET_PROJECT_SETTING("physics/spatial/solver/joint_damping_ratio");
	speculative_distance = MAX(real_t(GET_PROJECT_SETTING("physics/spatial/solver/speculative_distance")), 0.0001);
	const real_t cache_distance = GET_PROJECT_SETTING("physics/spatial/solver/contact_cache_distance");
	contact_cache_travel_squared = cache_distance * cache_distance;
	// A turn by angle a moves a basis by 4 (1 - cos a) squared, against 3 for the whole basis at any scale.
	contact_cache_turn = (4.0 / 3.0) * (1.0 - Math::cos(real_t(GET_PROJECT_SETTING("physics/spatial/solver/contact_cache_angle"))));
	recovery_iterations = MAX(int(GET_PROJECT_SETTING("physics/spatial/motion_queries/recovery_iterations")), 1);
	recovery_amount = GET_PROJECT_SETTING("physics/spatial/motion_queries/recovery_amount");
	bounce_threshold = MAX(real_t(GET_PROJECT_SETTING("physics/spatial/solver/bounce_threshold")), 0.0);
	continuous_movement_threshold = GET_PROJECT_SETTING("physics/spatial/continuous/movement_threshold");
	continuous_penetration = GET_PROJECT_SETTING("physics/spatial/continuous/penetration");

	broadphase = OrblitBroadPhase3D::create_func();
	broadphase->set_pair_callback(_broadphase_pair, this);
	broadphase->set_unpair_callback(_broadphase_unpair, this);

	direct_access = heap_new(OrblitPhysicsDirectSpaceState3D);
	direct_access->space = this;
}

OrblitSpace3D::~OrblitSpace3D() {
	heap_delete(broadphase);
	heap_delete(direct_access);
}
