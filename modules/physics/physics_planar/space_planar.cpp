/**************************************************************************/
/*  space_planar.cpp                                                          */

#include "space_planar.h"

#include "area_pair_planar.h"
#include "body_pair_planar.h"
#include "collision_solver_planar.h"
#include "physics_system_planar.h"

#include "core/config/project_settings.h"

#define TEST_MOTION_MARGIN_MIN_VALUE 0.0001
#define TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR 0.05

_FORCE_INLINE_ static bool _can_collide_with(OrblitCollisionObject2D *in_object, uint32_t in_collision_mask, bool in_collide_with_bodies, bool in_collide_with_areas) {
	if (!(in_object->get_collision_layer() & in_collision_mask)) {
		return false;
	}

	if (in_object->get_type() == OrblitCollisionObject2D::TYPE_AREA && !in_collide_with_areas) {
		return false;
	}

	if (in_object->get_type() == OrblitCollisionObject2D::TYPE_BODY && !in_collide_with_bodies) {
		return false;
	}

	return true;
}

int OrblitPhysicsDirectSpaceState2D::intersect_point(const PS2DT::PointParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) {
	if (in_result_max <= 0) {
		return 0;
	}

	Rect2 aabb;
	aabb.position = in_parameters.position - Vector2(0.00001, 0.00001);
	aabb.size = Vector2(0.00002, 0.00002);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	int cc = 0;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue;
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];

		if (in_parameters.pick_point && !col_obj->is_pickable()) {
			continue;
		}

		if (col_obj->get_canvas_instance_id() != in_parameters.canvas_instance_id) {
			continue;
		}

		int shape_idx = space->intersection_query_subindex_results[i];

		OrblitShape2D *shape = col_obj->get_shape(shape_idx);

		Vector2 local_point = (col_obj->get_transform() * col_obj->get_shape_transform(shape_idx)).affine_inverse().xform(in_parameters.position);

		if (!shape->contains_point(local_point)) {
			continue;
		}

		if (cc >= in_result_max) {
			continue;
		}

		out_results[cc].collider_id = col_obj->get_instance_id();
		out_results[cc].rid = col_obj->get_self();
		out_results[cc].shape = shape_idx;

		cc++;
	}

	return cc;
}

bool OrblitPhysicsDirectSpaceState2D::intersect_ray(const PS2DT::RayParameters &in_parameters, PS2DT::RayResult &out_result) {
	RETURN_VALUE_IF(space->locked, false);

	Vector2 begin, end;
	Vector2 normal;
	begin = in_parameters.from;
	end = in_parameters.to;
	normal = (end - begin).normalized();

	int amount = space->broadphase->cull_segment(begin, end, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	//todo, create another array that references results, compute AABBs and check closest point to ray origin, sort, and stop evaluating results when beyond first collision

	bool collided = false;
	Vector2 res_point, res_normal;
	int res_shape = -1;
	const OrblitCollisionObject2D *res_obj = nullptr;
	real_t min_d = 1e10;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue;
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];

		int shape_idx = space->intersection_query_subindex_results[i];
		Transform2D inv_xform = col_obj->get_shape_inv_transform(shape_idx) * col_obj->get_inv_transform();

		Vector2 local_from = inv_xform.xform(begin);
		Vector2 local_to = inv_xform.xform(end);

		const OrblitShape2D *shape = col_obj->get_shape(shape_idx);

		Vector2 shape_point, shape_normal;

		if (shape->contains_point(local_from)) {
			if (in_parameters.hit_from_inside) {
				// Hit shape at starting point.
				min_d = 0;
				res_point = begin;
				res_normal = Vector2();
				res_shape = shape_idx;
				res_obj = col_obj;
				collided = true;
				break;
			} else {
				// Ignore shape when starting inside.
				continue;
			}
		}

		if (shape->intersect_segment(local_from, local_to, shape_point, shape_normal)) {
			Transform2D xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);
			shape_point = xform.xform(shape_point);

			real_t ld = normal.dot(shape_point);

			if (ld < min_d) {
				min_d = ld;
				res_point = shape_point;
				res_normal = inv_xform.basis_xform_inv(shape_normal).normalized();
				res_shape = shape_idx;
				res_obj = col_obj;
				collided = true;
			}
		}
	}

	if (!collided) {
		return false;
	}
	RETURN_VALUE_IF_NULL(res_obj, false); // Shouldn't happen but silences warning.

	out_result.collider_id = res_obj->get_instance_id();
	out_result.normal = res_normal;
	out_result.position = res_point;
	out_result.rid = res_obj->get_self();
	out_result.shape = res_shape;

	return true;
}

int OrblitPhysicsDirectSpaceState2D::intersect_shape(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) {
	if (in_result_max <= 0) {
		return 0;
	}

	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, 0);

	Rect2 aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.merge(Rect2(aabb.position + in_parameters.motion, aabb.size)); //motion
	aabb = aabb.grow(in_parameters.margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	int cc = 0;

	for (int i = 0; i < amount; i++) {
		if (cc >= in_result_max) {
			break;
		}

		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue;
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		int shape_idx = space->intersection_query_subindex_results[i];

		if (!OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), Vector2(), nullptr, nullptr, nullptr, in_parameters.margin)) {
			continue;
		}

		out_results[cc].collider_id = col_obj->get_instance_id();
		out_results[cc].rid = col_obj->get_self();
		out_results[cc].shape = shape_idx;

		cc++;
	}

	return cc;
}

bool OrblitPhysicsDirectSpaceState2D::cast_motion(const PS2DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe) {
	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	Rect2 aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.merge(Rect2(aabb.position + in_parameters.motion, aabb.size)); //motion
	aabb = aabb.grow(in_parameters.margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	real_t best_safe = 1;
	real_t best_unsafe = 1;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		if (in_parameters.exclude.has(space->intersection_query_results[i]->get_self())) {
			continue; //ignore excluded
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		int shape_idx = space->intersection_query_subindex_results[i];

		Transform2D col_obj_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);
		//test initial overlap, does it collide if going all the way?
		if (!OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), col_obj_xform, Vector2(), nullptr, nullptr, nullptr, in_parameters.margin)) {
			continue;
		}

		//test initial overlap, ignore objects it's inside of.
		if (OrblitCollisionSolver2D::solve(shape, in_parameters.transform, Vector2(), col_obj->get_shape(shape_idx), col_obj_xform, Vector2(), nullptr, nullptr, nullptr, in_parameters.margin)) {
			continue;
		}

		Vector2 mnormal = in_parameters.motion.normalized();

		//just do kinematic solving
		real_t low = 0.0;
		real_t hi = 1.0;
		real_t fraction_coeff = 0.5;
		for (int j = 0; j < 8; j++) { //steps should be customizable..
			real_t fraction = low + (hi - low) * fraction_coeff;

			Vector2 sep = mnormal; //important optimization for this to work fast enough
			bool collided = OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion * fraction, col_obj->get_shape(shape_idx), col_obj_xform, Vector2(), nullptr, nullptr, &sep, in_parameters.margin);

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
			best_safe = low;
			best_unsafe = hi;
		}
	}

	in_closest_safe = best_safe;
	in_closest_unsafe = best_unsafe;

	return true;
}

bool OrblitPhysicsDirectSpaceState2D::collide_shape(const PS2DT::ShapeParameters &in_parameters, Vector2 *out_results, int in_result_max, int &out_result_count) {
	if (in_result_max <= 0) {
		return false;
	}

	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	Rect2 aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.merge(Rect2(aabb.position + in_parameters.motion, aabb.size)); //motion
	aabb = aabb.grow(in_parameters.margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	bool collided = false;
	out_result_count = 0;

	OrblitPhysicsSystem2D::CollCbkData cbk;
	cbk.max = in_result_max;
	cbk.amount = 0;
	cbk.passed = 0;
	cbk.ptr = out_results;
	OrblitCollisionSolver2D::CallbackResult cbkres = OrblitPhysicsSystem2D::_shape_col_cbk;

	OrblitPhysicsSystem2D::CollCbkData *cbkptr = &cbk;

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];

		if (in_parameters.exclude.has(col_obj->get_self())) {
			continue;
		}

		int shape_idx = space->intersection_query_subindex_results[i];

		cbk.valid_dir = Vector2();
		cbk.valid_depth = 0;

		if (OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), Vector2(), cbkres, cbkptr, nullptr, in_parameters.margin)) {
			collided = cbk.amount > 0;
		}
	}

	out_result_count = cbk.amount;

	return collided;
}

struct _RestCallbackData2D {
	const OrblitCollisionObject2D *object = nullptr;
	const OrblitCollisionObject2D *best_object = nullptr;
	int local_shape = 0;
	int best_local_shape = 0;
	int shape = 0;
	int best_shape = 0;
	Vector2 best_contact;
	Vector2 best_normal;
	real_t best_len = 0.0;
	Vector2 valid_dir;
	real_t valid_depth = 0.0;
	real_t min_allowed_depth = 0.0;
};

static void _rest_cbk_result(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata) {
	_RestCallbackData2D *rd = static_cast<_RestCallbackData2D *>(in_userdata);

	Vector2 contact_rel = in_point_B - in_point_A;
	real_t len = contact_rel.length();

	if (len < rd->min_allowed_depth) {
		return;
	}

	if (len <= rd->best_len) {
		return;
	}

	Vector2 normal = contact_rel / len;

	if (rd->valid_dir != Vector2()) {
		if (len > rd->valid_depth) {
			return;
		}

		if (rd->valid_dir.dot(normal) > -CMP_EPSILON) {
			return;
		}
	}

	rd->best_len = len;
	rd->best_contact = in_point_B;
	rd->best_normal = normal;
	rd->best_object = rd->object;
	rd->best_shape = rd->shape;
	rd->best_local_shape = rd->local_shape;
}

bool OrblitPhysicsDirectSpaceState2D::rest_info(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeRestInfo *out_info_arg) {
	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	real_t margin = MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE);

	Rect2 aabb = in_parameters.transform.xform(shape->get_aabb());
	aabb = aabb.merge(Rect2(aabb.position + in_parameters.motion, aabb.size)); //motion
	aabb = aabb.grow(margin);

	int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	_RestCallbackData2D rcd;

	// Allowed depth can't be lower than motion length, in order to handle contacts at low speed.
	real_t motion_length = in_parameters.motion.length();
	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;
	rcd.min_allowed_depth = MIN(motion_length, min_contact_depth);

	for (int i = 0; i < amount; i++) {
		if (!_can_collide_with(space->intersection_query_results[i], in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas)) {
			continue;
		}

		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];

		if (in_parameters.exclude.has(col_obj->get_self())) {
			continue;
		}

		int shape_idx = space->intersection_query_subindex_results[i];

		rcd.valid_dir = Vector2();
		rcd.object = col_obj;
		rcd.shape = shape_idx;
		rcd.local_shape = 0;
		bool sc = OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), col_obj->get_transform() * col_obj->get_shape_transform(shape_idx), Vector2(), _rest_cbk_result, &rcd, nullptr, margin);
		if (!sc) {
			continue;
		}
	}

	if (rcd.best_len == 0 || !rcd.best_object) {
		return false;
	}

	out_info_arg->collider_id = rcd.best_object->get_instance_id();
	out_info_arg->shape = rcd.best_shape;
	out_info_arg->normal = rcd.best_normal;
	out_info_arg->point = rcd.best_contact;
	out_info_arg->rid = rcd.best_object->get_self();
	if (rcd.best_object->get_type() == OrblitCollisionObject2D::TYPE_BODY) {
		const OrblitBody2D *body = static_cast<const OrblitBody2D *>(rcd.best_object);
		Vector2 rel_vec = out_info_arg->point - (body->get_transform().get_origin() + body->get_center_of_mass());
		out_info_arg->linear_velocity = Vector2(-body->get_angular_velocity() * rel_vec.y, body->get_angular_velocity() * rel_vec.x) + body->get_linear_velocity();

	} else {
		out_info_arg->linear_velocity = Vector2();
	}

	return true;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////

int OrblitSpace2D::_cull_aabb_for_body(OrblitBody2D *in_body, const Rect2 &in_aabb_arg) {
	int amount = broadphase->cull_aabb(in_aabb_arg, intersection_query_results, INTERSECTION_QUERY_MAX, intersection_query_subindex_results);

	for (int i = 0; i < amount; i++) {
		bool keep = true;

		if (intersection_query_results[i] == in_body) {
			keep = false;
		} else if (intersection_query_results[i]->get_type() == OrblitCollisionObject2D::TYPE_AREA) {
			keep = false;
		} else if (!in_body->collides_with(static_cast<OrblitBody2D *>(intersection_query_results[i]))) {
			keep = false;
		} else if (static_cast<OrblitBody2D *>(intersection_query_results[i])->has_exception(in_body->get_self()) || in_body->has_exception(intersection_query_results[i]->get_self())) {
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

bool OrblitSpace2D::test_body_motion(OrblitBody2D *in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result) {
	//give me back regular physics engine logic
	//this is madness
	//and most people using this function will think
	//what it does is simpler than using physics
	//this took about a week to get right..
	//but is it right? who knows at this point..

	if (out_result) {
		out_result->collider_id = ObjectID();
		out_result->collider_shape = 0;
	}

	Rect2 body_aabb;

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
			*out_result = PS2DT::MotionResult();
			out_result->travel = in_parameters.motion;
		}
		return false;
	}

	real_t margin = MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE);

	// Undo the currently transform the physics server is aware of and apply the provided one
	body_aabb = in_parameters.from.xform(in_body->get_inv_transform().xform(body_aabb));
	body_aabb = body_aabb.grow(margin);

	static const int max_excluded_shape_pairs = 32;
	ExcludedShapeSW excluded_shape_pairs[max_excluded_shape_pairs];
	int excluded_shape_pair_count = 0;

	real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;

	real_t motion_length = in_parameters.motion.length();
	Vector2 motion_normal = in_parameters.motion / motion_length;

	Transform2D body_transform = in_parameters.from;

	bool recovered = false;

	{
		//STEP 1, FREE BODY IF STUCK

		const int max_results = 32;
		int recover_attempts = 4;
		Vector2 sr[max_results * 2];
		real_t priorities[max_results];

		do {
			OrblitPhysicsSystem2D::CollCbkData cbk;
			cbk.max = max_results;
			cbk.amount = 0;
			cbk.passed = 0;
			cbk.ptr = sr;
			cbk.invalid_by_dir = 0;
			excluded_shape_pair_count = 0; //last step is the one valid

			OrblitPhysicsSystem2D::CollCbkData *cbkptr = &cbk;
			OrblitCollisionSolver2D::CallbackResult cbkres = OrblitPhysicsSystem2D::_shape_col_cbk;
			int priority_amount = 0;

			bool collided = false;

			int amount = _cull_aabb_for_body(in_body, body_aabb);

			for (int j = 0; j < in_body->get_shape_count(); j++) {
				if (in_body->is_shape_disabled(j)) {
					continue;
				}

				OrblitShape2D *body_shape = in_body->get_shape(j);
				Transform2D body_shape_xform = body_transform * in_body->get_shape_transform(j);

				for (int i = 0; i < amount; i++) {
					const OrblitCollisionObject2D *col_obj = intersection_query_results[i];
					if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
						continue;
					}
					if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
						continue;
					}

					int shape_idx = intersection_query_subindex_results[i];

					Transform2D col_obj_shape_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);

					if (body_shape->allows_one_way_collision() && col_obj->is_shape_set_as_one_way_collision(shape_idx)) {
						cbk.valid_dir = col_obj_shape_xform.basis_xform(col_obj->get_shape_one_way_collision_direction(shape_idx)).normalized();

						real_t owc_margin = col_obj->get_shape_one_way_collision_margin(shape_idx);
						cbk.valid_depth = MAX(owc_margin, margin); //user specified, but never less than actual margin or it won't work
						cbk.invalid_by_dir = 0;

						if (col_obj->get_type() == OrblitCollisionObject2D::TYPE_BODY) {
							const OrblitBody2D *b = static_cast<const OrblitBody2D *>(col_obj);
							if (b->get_mode() == PS2DE::BODY_MODE_KINEMATIC || b->get_mode() == PS2DE::BODY_MODE_RIGID) {
								//fix for moving platforms (kinematic and dynamic), margin is increased by how much it moved in the given direction
								Vector2 lv = b->get_linear_velocity();
								//compute displacement from linear velocity
								Vector2 motion = lv * last_step;
								real_t motion_len = motion.length();
								motion.normalize();
								cbk.valid_depth += motion_len * MAX(motion.dot(-cbk.valid_dir), 0.0);
							}
						}
					} else {
						cbk.valid_dir = Vector2();
						cbk.valid_depth = 0;
						cbk.invalid_by_dir = 0;
					}

					int current_passed = cbk.passed; //save how many points passed collision
					bool did_collide = false;

					OrblitShape2D *against_shape = col_obj->get_shape(shape_idx);
					if (OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, Vector2(), against_shape, col_obj_shape_xform, Vector2(), cbkres, cbkptr, nullptr, margin)) {
						did_collide = cbk.passed > current_passed; //more passed, so collision actually existed
					}
					while (cbk.amount > priority_amount) {
						priorities[priority_amount] = col_obj->get_collision_priority();
						priority_amount++;
					}

					if (!did_collide && cbk.invalid_by_dir > 0) {
						//this shape must be excluded
						if (excluded_shape_pair_count < max_excluded_shape_pairs) {
							ExcludedShapeSW esp;
							esp.local_shape = body_shape;
							esp.against_object = col_obj;
							esp.against_shape_index = shape_idx;
							excluded_shape_pairs[excluded_shape_pair_count++] = esp;
						}
					}

					if (did_collide) {
						collided = true;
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

			Vector2 recover_motion;
			for (int i = 0; i < cbk.amount; i++) {
				Vector2 a = sr[i * 2 + 0];
				Vector2 b = sr[i * 2 + 1];

				// Compute plane on b towards a.
				Vector2 n = (a - b).normalized();
				real_t d = n.dot(b);

				// Compute depth on recovered motion.
				real_t depth = n.dot(a + recover_motion) - d;
				if (depth > min_contact_depth + CMP_EPSILON) {
					// Only recover if there is penetration.
					recover_motion -= n * (depth - min_contact_depth) * 0.4 * priorities[i] * inv_total_weight;
				}
			}

			if (recover_motion == Vector2()) {
				collided = false;
				break;
			}

			body_transform.columns[2] += recover_motion;
			body_aabb.position += recover_motion;

			recover_attempts--;

		} while (recover_attempts);
	}

	real_t safe = 1.0;
	real_t unsafe = 1.0;
	int best_shape = -1;

	{
		// STEP 2 ATTEMPT MOTION

		Rect2 motion_aabb = body_aabb;
		motion_aabb.position += in_parameters.motion;
		motion_aabb = motion_aabb.merge(body_aabb);

		int amount = _cull_aabb_for_body(in_body, motion_aabb);

		for (int body_shape_idx = 0; body_shape_idx < in_body->get_shape_count(); body_shape_idx++) {
			if (in_body->is_shape_disabled(body_shape_idx)) {
				continue;
			}

			OrblitShape2D *body_shape = in_body->get_shape(body_shape_idx);

			// Colliding separation rays allows to properly snap to the ground,
			// otherwise it's not needed in regular motion.
			if (!in_parameters.collide_separation_ray && (body_shape->get_type() == PS2DE::SHAPE_SEPARATION_RAY)) {
				// When slide on slope is on, separation ray shape acts like a regular shape.
				if (!static_cast<OrblitSeparationRayShape2D *>(body_shape)->get_slide_on_slope()) {
					continue;
				}
			}

			Transform2D body_shape_xform = body_transform * in_body->get_shape_transform(body_shape_idx);

			bool stuck = false;

			real_t best_safe = 1;
			real_t best_unsafe = 1;

			for (int i = 0; i < amount; i++) {
				const OrblitCollisionObject2D *col_obj = intersection_query_results[i];
				if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
					continue;
				}
				if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
					continue;
				}

				int col_shape_idx = intersection_query_subindex_results[i];
				OrblitShape2D *against_shape = col_obj->get_shape(col_shape_idx);

				bool excluded = false;

				for (int k = 0; k < excluded_shape_pair_count; k++) {
					if (excluded_shape_pairs[k].local_shape == body_shape && excluded_shape_pairs[k].against_object == col_obj && excluded_shape_pairs[k].against_shape_index == col_shape_idx) {
						excluded = true;
						break;
					}
				}

				if (excluded) {
					continue;
				}

				Transform2D col_obj_shape_xform = col_obj->get_transform() * col_obj->get_shape_transform(col_shape_idx);
				//test initial overlap, does it collide if going all the way?
				if (!OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, in_parameters.motion, against_shape, col_obj_shape_xform, Vector2(), nullptr, nullptr, nullptr, 0)) {
					continue;
				}

				//test initial overlap
				if (OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, Vector2(), against_shape, col_obj_shape_xform, Vector2(), nullptr, nullptr, nullptr, 0)) {
					if (body_shape->allows_one_way_collision() && col_obj->is_shape_set_as_one_way_collision(col_shape_idx)) {
						Vector2 direction = col_obj_shape_xform.basis_xform(col_obj->get_shape_one_way_collision_direction(col_shape_idx)).normalized();

						if (motion_normal.dot(direction) < 0) {
							continue;
						}
					}

					stuck = true;
					break;
				}

				//just do kinematic solving
				real_t low = 0.0;
				real_t hi = 1.0;
				real_t fraction_coeff = 0.5;
				for (int k = 0; k < 8; k++) { //steps should be customizable..
					real_t fraction = low + (hi - low) * fraction_coeff;

					Vector2 sep = motion_normal; //important optimization for this to work fast enough
					bool collided = OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, in_parameters.motion * fraction, against_shape, col_obj_shape_xform, Vector2(), nullptr, nullptr, &sep, 0);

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

				if (body_shape->allows_one_way_collision() && col_obj->is_shape_set_as_one_way_collision(col_shape_idx)) {
					Vector2 cd[2];
					OrblitPhysicsSystem2D::CollCbkData cbk;
					cbk.max = 1;
					cbk.amount = 0;
					cbk.passed = 0;
					cbk.ptr = cd;
					cbk.valid_dir = col_obj_shape_xform.basis_xform(col_obj->get_shape_one_way_collision_direction(col_shape_idx)).normalized();
					cbk.valid_depth = 10e20;

					Vector2 sep = motion_normal; //important optimization for this to work fast enough
					bool collided = OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, in_parameters.motion * (hi + contact_max_allowed_penetration), col_obj->get_shape(col_shape_idx), col_obj_shape_xform, Vector2(), OrblitPhysicsSystem2D::_shape_col_cbk, &cbk, &sep, 0);
					if (!collided || cbk.amount == 0) {
						continue;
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
				best_shape = body_shape_idx; //sadly it's the best
				break;
			}
			if (best_safe == 1.0) {
				continue;
			}
			if (best_safe < safe) {
				safe = best_safe;
				unsafe = best_unsafe;
				best_shape = body_shape_idx;
			}
		}
	}

	bool collided = false;

	if ((in_parameters.recovery_as_collision && recovered) || (safe < 1)) {
		if (safe >= 1) {
			best_shape = -1; //no best shape with cast, reset to -1
		}

		//it collided, let's get the rest info in unsafe advance
		Transform2D ugt = body_transform;
		ugt.columns[2] += in_parameters.motion * unsafe;

		_RestCallbackData2D rcd;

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

			Transform2D body_shape_xform = ugt * in_body->get_shape_transform(j);
			OrblitShape2D *body_shape = in_body->get_shape(j);

			for (int i = 0; i < amount; i++) {
				const OrblitCollisionObject2D *col_obj = intersection_query_results[i];
				if (in_parameters.exclude_bodies.has(col_obj->get_self())) {
					continue;
				}
				if (in_parameters.exclude_objects.has(col_obj->get_instance_id())) {
					continue;
				}

				int shape_idx = intersection_query_subindex_results[i];

				OrblitShape2D *against_shape = col_obj->get_shape(shape_idx);

				bool excluded = false;
				for (int k = 0; k < excluded_shape_pair_count; k++) {
					if (excluded_shape_pairs[k].local_shape == body_shape && excluded_shape_pairs[k].against_object == col_obj && excluded_shape_pairs[k].against_shape_index == shape_idx) {
						excluded = true;
						break;
					}
				}
				if (excluded) {
					continue;
				}

				Transform2D col_obj_shape_xform = col_obj->get_transform() * col_obj->get_shape_transform(shape_idx);

				if (body_shape->allows_one_way_collision() && col_obj->is_shape_set_as_one_way_collision(shape_idx)) {
					rcd.valid_dir = col_obj_shape_xform.basis_xform(col_obj->get_shape_one_way_collision_direction(shape_idx)).normalized();

					real_t owc_margin = col_obj->get_shape_one_way_collision_margin(shape_idx);
					rcd.valid_depth = MAX(owc_margin, margin); //user specified, but never less than actual margin or it won't work

					if (col_obj->get_type() == OrblitCollisionObject2D::TYPE_BODY) {
						const OrblitBody2D *b = static_cast<const OrblitBody2D *>(col_obj);
						if (b->get_mode() == PS2DE::BODY_MODE_KINEMATIC || b->get_mode() == PS2DE::BODY_MODE_RIGID) {
							//fix for moving platforms (kinematic and dynamic), margin is increased by how much it moved in the given direction
							Vector2 lv = b->get_linear_velocity();
							//compute displacement from linear velocity
							Vector2 motion = lv * last_step;
							real_t motion_len = motion.length();
							motion.normalize();
							rcd.valid_depth += motion_len * MAX(motion.dot(-rcd.valid_dir), 0.0);
						}
					}
				} else {
					rcd.valid_dir = Vector2();
					rcd.valid_depth = 0;
				}

				rcd.object = col_obj;
				rcd.shape = shape_idx;
				rcd.local_shape = j;
				bool sc = OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, Vector2(), against_shape, col_obj_shape_xform, Vector2(), _rest_cbk_result, &rcd, nullptr, margin);
				if (!sc) {
					continue;
				}
			}
		}

		if (rcd.best_len != 0) {
			if (out_result) {
				out_result->collider = rcd.best_object->get_self();
				out_result->collider_id = rcd.best_object->get_instance_id();
				out_result->collider_shape = rcd.best_shape;
				out_result->collision_local_shape = rcd.best_local_shape;
				out_result->collision_normal = rcd.best_normal;
				out_result->collision_point = rcd.best_contact;
				out_result->collision_depth = rcd.best_len;
				out_result->collision_safe_fraction = safe;
				out_result->collision_unsafe_fraction = unsafe;

				const OrblitBody2D *body = static_cast<const OrblitBody2D *>(rcd.best_object);
				Vector2 rel_vec = out_result->collision_point - (body->get_transform().get_origin() + body->get_center_of_mass());
				out_result->collider_velocity = Vector2(-body->get_angular_velocity() * rel_vec.y, body->get_angular_velocity() * rel_vec.x) + body->get_linear_velocity();

				out_result->travel = safe * in_parameters.motion;
				out_result->remainder = in_parameters.motion - safe * in_parameters.motion;
				out_result->travel += (body_transform.get_origin() - in_parameters.from.get_origin());
			}

			collided = true;
		}
	}

	if (!collided && out_result) {
		out_result->travel = in_parameters.motion;
		out_result->remainder = Vector2();
		out_result->travel += (body_transform.get_origin() - in_parameters.from.get_origin());
	}

	return collided;
}

// Assumes a valid collision pair, this should have been checked beforehand in the BVH or octree.
void *OrblitSpace2D::_broadphase_pair(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_self) {
	OrblitCollisionObject2D::Type type_A = A->get_type();
	OrblitCollisionObject2D::Type type_B = B->get_type();
	if (type_A > type_B) {
		SWAP(A, B);
		SWAP(in_subindex_A, in_subindex_B);
		SWAP(type_A, type_B);
	}

	OrblitSpace2D *self = static_cast<OrblitSpace2D *>(in_self);
	self->collision_pairs++;

	if (type_A == OrblitCollisionObject2D::TYPE_AREA) {
		OrblitArea2D *area = static_cast<OrblitArea2D *>(A);
		if (type_B == OrblitCollisionObject2D::TYPE_AREA) {
			OrblitArea2D *area_b = static_cast<OrblitArea2D *>(B);
			OrblitArea2Pair2D *area2_pair = heap_new(OrblitArea2Pair2D(area_b, in_subindex_B, area, in_subindex_A));
			return area2_pair;
		} else {
			OrblitBody2D *body = static_cast<OrblitBody2D *>(B);
			OrblitAreaPair2D *area_pair = heap_new(OrblitAreaPair2D(body, in_subindex_B, area, in_subindex_A));
			return area_pair;
		}

	} else {
		OrblitBodyPair2D *b = heap_new(OrblitBodyPair2D(static_cast<OrblitBody2D *>(A), in_subindex_A, static_cast<OrblitBody2D *>(B), in_subindex_B));
		return b;
	}
}

void OrblitSpace2D::_broadphase_unpair(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_data_arg, void *in_self) {
	if (!in_data_arg) {
		return;
	}

	OrblitSpace2D *self = static_cast<OrblitSpace2D *>(in_self);
	self->collision_pairs--;
	OrblitConstraint2D *c = static_cast<OrblitConstraint2D *>(in_data_arg);
	heap_delete(c);
}

const SelfList<OrblitBody2D>::List &OrblitSpace2D::get_active_body_list() const {
	return active_list;
}

void OrblitSpace2D::body_add_to_active_list(SelfList<OrblitBody2D> *in_body) {
	active_list.add(in_body);
}

void OrblitSpace2D::body_remove_from_active_list(SelfList<OrblitBody2D> *in_body) {
	active_list.remove(in_body);
}

void OrblitSpace2D::body_add_to_mass_properties_update_list(SelfList<OrblitBody2D> *in_body) {
	mass_properties_update_list.add(in_body);
}

void OrblitSpace2D::body_remove_from_mass_properties_update_list(SelfList<OrblitBody2D> *in_body) {
	mass_properties_update_list.remove(in_body);
}

OrblitBroadPhase2D *OrblitSpace2D::get_broadphase() {
	return broadphase;
}

void OrblitSpace2D::add_object(OrblitCollisionObject2D *in_object) {
	RETURN_IF(objects.has(in_object));
	objects.insert(in_object);
}

void OrblitSpace2D::remove_object(OrblitCollisionObject2D *in_object) {
	RETURN_IF(!objects.has(in_object));
	objects.erase(in_object);
}

const HashSet<OrblitCollisionObject2D *> &OrblitSpace2D::get_objects() const {
	return objects;
}

void OrblitSpace2D::body_add_to_state_query_list(SelfList<OrblitBody2D> *in_body) {
	state_query_list.add(in_body);
}

void OrblitSpace2D::body_remove_from_state_query_list(SelfList<OrblitBody2D> *in_body) {
	state_query_list.remove(in_body);
}

void OrblitSpace2D::area_add_to_monitor_query_list(SelfList<OrblitArea2D> *in_area) {
	monitor_query_list.add(in_area);
}

void OrblitSpace2D::area_remove_from_monitor_query_list(SelfList<OrblitArea2D> *in_area) {
	monitor_query_list.remove(in_area);
}

void OrblitSpace2D::area_add_to_moved_list(SelfList<OrblitArea2D> *in_area) {
	area_moved_list.add(in_area);
}

void OrblitSpace2D::area_remove_from_moved_list(SelfList<OrblitArea2D> *in_area) {
	area_moved_list.remove(in_area);
}

const SelfList<OrblitArea2D>::List &OrblitSpace2D::get_moved_area_list() const {
	return area_moved_list;
}

void OrblitSpace2D::call_queries() {
	while (state_query_list.first()) {
		OrblitBody2D *b = state_query_list.first()->self();
		state_query_list.remove(state_query_list.first());
		b->call_queries();
	}

	while (monitor_query_list.first()) {
		OrblitArea2D *a = monitor_query_list.first()->self();
		monitor_query_list.remove(monitor_query_list.first());
		a->call_queries();
	}
}

void OrblitSpace2D::setup() {
	contact_debug_count = 0;

	while (mass_properties_update_list.first()) {
		mass_properties_update_list.first()->self()->update_mass_properties();
		mass_properties_update_list.remove(mass_properties_update_list.first());
	}
}

void OrblitSpace2D::update() {
	broadphase->update();
}

void OrblitSpace2D::set_param(PS2DE::SpaceParameter in_param, real_t in_value) {
	switch (in_param) {
		case PS2DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS:
			contact_recycle_radius = in_value;
			break;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_SEPARATION:
			contact_max_separation = in_value;
			break;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_ALLOWED_PENETRATION:
			contact_max_allowed_penetration = in_value;
			break;
		case PS2DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS:
			contact_bias = in_value;
			break;
		case PS2DE::SPACE_PARAM_BODY_LINEAR_VELOCITY_SLEEP_THRESHOLD:
			body_linear_velocity_sleep_threshold = in_value;
			break;
		case PS2DE::SPACE_PARAM_BODY_ANGULAR_VELOCITY_SLEEP_THRESHOLD:
			body_angular_velocity_sleep_threshold = in_value;
			break;
		case PS2DE::SPACE_PARAM_BODY_TIME_TO_SLEEP:
			body_time_to_sleep = in_value;
			break;
		case PS2DE::SPACE_PARAM_CONSTRAINT_DEFAULT_BIAS:
			constraint_bias = in_value;
			break;
		case PS2DE::SPACE_PARAM_SOLVER_ITERATIONS:
			solver_iterations = in_value;
			break;
	}
}

real_t OrblitSpace2D::get_param(PS2DE::SpaceParameter in_param) const {
	switch (in_param) {
		case PS2DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS:
			return contact_recycle_radius;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_SEPARATION:
			return contact_max_separation;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_ALLOWED_PENETRATION:
			return contact_max_allowed_penetration;
		case PS2DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS:
			return contact_bias;
		case PS2DE::SPACE_PARAM_BODY_LINEAR_VELOCITY_SLEEP_THRESHOLD:
			return body_linear_velocity_sleep_threshold;
		case PS2DE::SPACE_PARAM_BODY_ANGULAR_VELOCITY_SLEEP_THRESHOLD:
			return body_angular_velocity_sleep_threshold;
		case PS2DE::SPACE_PARAM_BODY_TIME_TO_SLEEP:
			return body_time_to_sleep;
		case PS2DE::SPACE_PARAM_CONSTRAINT_DEFAULT_BIAS:
			return constraint_bias;
		case PS2DE::SPACE_PARAM_SOLVER_ITERATIONS:
			return solver_iterations;
	}
	return 0;
}

void OrblitSpace2D::lock() {
	locked = true;
}

void OrblitSpace2D::unlock() {
	locked = false;
}

bool OrblitSpace2D::is_locked() const {
	return locked;
}

OrblitPhysicsDirectSpaceState2D *OrblitSpace2D::get_direct_state() {
	return direct_access;
}

OrblitSpace2D::OrblitSpace2D() {
	body_linear_velocity_sleep_threshold = GET_PROJECT_SETTING("physics/planar/sleep_threshold_linear");
	body_angular_velocity_sleep_threshold = GET_PROJECT_SETTING("physics/planar/sleep_threshold_angular");
	body_time_to_sleep = GET_PROJECT_SETTING("physics/planar/time_before_sleep");
	solver_iterations = GET_PROJECT_SETTING("physics/planar/solver/solver_iterations");
	contact_recycle_radius = GET_PROJECT_SETTING("physics/planar/solver/contact_recycle_radius");
	contact_max_separation = GET_PROJECT_SETTING("physics/planar/solver/contact_max_separation");
	contact_max_allowed_penetration = GET_PROJECT_SETTING("physics/planar/solver/contact_max_allowed_penetration");
	contact_bias = GET_PROJECT_SETTING("physics/planar/solver/default_contact_bias");
	constraint_bias = GET_PROJECT_SETTING("physics/planar/solver/default_constraint_bias");

	broadphase = OrblitBroadPhase2D::create_func();
	broadphase->set_pair_callback(_broadphase_pair, this);
	broadphase->set_unpair_callback(_broadphase_unpair, this);

	direct_access = heap_new(OrblitPhysicsDirectSpaceState2D);
	direct_access->space = this;
}

OrblitSpace2D::~OrblitSpace2D() {
	heap_delete(broadphase);
	heap_delete(direct_access);
}
