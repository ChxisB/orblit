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

// Point, ray and shape queries share their filter fields.
template <typename QueryParameters>
static bool _is_queried(const OrblitCollisionObject2D *in_object, const QueryParameters &in_parameters) {
	if (!(in_object->get_collision_layer() & in_parameters.collision_mask)) {
		return false;
	}
	const bool wanted = in_object->get_type() == OrblitCollisionObject2D::TYPE_AREA ? in_parameters.collide_with_areas : in_parameters.collide_with_bodies;
	return wanted && !in_parameters.exclude.has(in_object->get_self());
}

static Transform2D _get_global_shape_transform(const OrblitCollisionObject2D *in_object, int in_shape) {
	return in_object->get_transform() * in_object->get_shape_transform(in_shape);
}

// The area a shape query sweeps over.
static Rect2 _get_query_aabb(const OrblitShape2D *in_shape, const PS2DT::ShapeParameters &in_parameters, real_t in_margin) {
	Rect2 aabb = in_parameters.transform.xform(in_shape->get_aabb());
	aabb = aabb.merge(Rect2(aabb.position + in_parameters.motion, aabb.size));
	return aabb.grow(in_margin);
}

static Vector2 _get_velocity_at(const OrblitBody2D *in_body, const Vector2 &in_point) {
	const Vector2 rel_vec = in_point - (in_body->get_transform().get_origin() + in_body->get_center_of_mass());
	return Vector2(-in_body->get_angular_velocity() * rel_vec.y, in_body->get_angular_velocity() * rel_vec.x) + in_body->get_linear_velocity();
}

namespace {

// One moving shape against one that stays still.
struct CastPair2D {
	const OrblitShape2D *shape = nullptr;
	Transform2D transform;
	Vector2 motion;
	const OrblitShape2D *against = nullptr;
	Transform2D against_transform;
	real_t margin = 0;

	bool collides(const Vector2 &in_motion, Vector2 *out_sep_axis = nullptr) const {
		return OrblitCollisionSolver2D::solve(shape, transform, in_motion, against, against_transform, Vector2(), nullptr, nullptr, out_sep_axis, margin);
	}
};

// Keeps the deepest contact over every pair it is given.
struct RestContacts2D {
	// The pair being tested.
	const OrblitCollisionObject2D *object = nullptr;
	int shape = 0;
	int local_shape = 0;
	// A one way shape only accepts contacts against its direction.
	Vector2 valid_dir;
	real_t valid_depth = 0.0;
	real_t min_allowed_depth = 0.0;

	const OrblitCollisionObject2D *best_object = nullptr;
	int best_shape = 0;
	int best_local_shape = 0;
	Vector2 best_contact;
	Vector2 best_normal;
	real_t best_len = 0.0;

	static void add(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata);
};

} // namespace

void RestContacts2D::add(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata) {
	RestContacts2D &rest = *static_cast<RestContacts2D *>(in_userdata);
	const Vector2 contact_rel = in_point_B - in_point_A;
	const real_t len = contact_rel.length();
	if (len < rest.min_allowed_depth || len <= rest.best_len) {
		return;
	}

	const Vector2 normal = contact_rel / len;
	if (rest.valid_dir != Vector2() && (len > rest.valid_depth || rest.valid_dir.dot(normal) > -CMP_EPSILON)) {
		return;
	}

	rest.best_len = len;
	rest.best_contact = in_point_B;
	rest.best_normal = normal;
	rest.best_object = rest.object;
	rest.best_shape = rest.shape;
	rest.best_local_shape = rest.local_shape;
}

// Bisects the motion for the last free and the first touching fraction. The
// step leans towards the end that keeps winning, which is more accurate for
// long motions that hit near either end.
static void _bisect_motion(const CastPair2D &in_pair, const Vector2 &in_axis, real_t &r_safe, real_t &r_unsafe) {
	real_t low = 0.0;
	real_t hi = 1.0;
	real_t fraction_coeff = 0.5;
	for (int i = 0; i < 8; i++) {
		const real_t fraction = low + (hi - low) * fraction_coeff;
		Vector2 sep = in_axis; // Seeding the axis keeps the solver fast.
		if (in_pair.collides(in_pair.motion * fraction, &sep)) {
			hi = fraction;
			fraction_coeff = (i == 0 || low > 0.0) ? 0.5 : 0.25;
		} else {
			low = fraction;
			fraction_coeff = (i == 0 || hi < 1.0) ? 0.5 : 0.75;
		}
	}
	r_safe = low;
	r_unsafe = hi;
}

int OrblitPhysicsDirectSpaceState2D::intersect_point(const PS2DT::PointParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) {
	if (in_result_max <= 0) {
		return 0;
	}

	const Rect2 aabb(in_parameters.position - Vector2(0.00001, 0.00001), Vector2(0.00002, 0.00002));
	const int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	int count = 0;
	for (int i = 0; i < amount && count < in_result_max; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters) || (in_parameters.pick_point && !col_obj->is_pickable()) || col_obj->get_canvas_instance_id() != in_parameters.canvas_instance_id) {
			continue;
		}

		const int shape_idx = space->intersection_query_subindex_results[i];
		const Vector2 local_point = _get_global_shape_transform(col_obj, shape_idx).affine_inverse().xform(in_parameters.position);
		if (!col_obj->get_shape(shape_idx)->contains_point(local_point)) {
			continue;
		}

		out_results[count].collider_id = col_obj->get_instance_id();
		out_results[count].rid = col_obj->get_self();
		out_results[count].shape = shape_idx;
		count++;
	}

	return count;
}

bool OrblitPhysicsDirectSpaceState2D::intersect_ray(const PS2DT::RayParameters &in_parameters, PS2DT::RayResult &out_result) {
	RETURN_VALUE_IF(space->locked, false);

	const Vector2 begin = in_parameters.from;
	const Vector2 end = in_parameters.to;
	const Vector2 direction = (end - begin).normalized();
	const int amount = space->broadphase->cull_segment(begin, end, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	const OrblitCollisionObject2D *best_object = nullptr;
	int best_shape = -1;
	Vector2 best_point, best_normal;
	real_t best_distance = 1e10;

	for (int i = 0; i < amount; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters)) {
			continue;
		}

		const int shape_idx = space->intersection_query_subindex_results[i];
		const Transform2D inv_xform = col_obj->get_shape_inv_transform(shape_idx) * col_obj->get_inv_transform();
		const Vector2 local_from = inv_xform.xform(begin);
		const OrblitShape2D *shape = col_obj->get_shape(shape_idx);

		if (shape->contains_point(local_from)) {
			if (!in_parameters.hit_from_inside) {
				continue;
			}
			// Nothing can be closer than the start itself.
			best_object = col_obj;
			best_shape = shape_idx;
			best_point = begin;
			best_normal = Vector2();
			break;
		}

		Vector2 point, normal;
		if (!shape->intersect_segment(local_from, inv_xform.xform(end), point, normal)) {
			continue;
		}

		point = _get_global_shape_transform(col_obj, shape_idx).xform(point);
		const real_t distance = direction.dot(point);
		if (distance < best_distance) {
			best_distance = distance;
			best_object = col_obj;
			best_shape = shape_idx;
			best_point = point;
			best_normal = inv_xform.basis_xform_inv(normal).normalized();
		}
	}

	if (!best_object) {
		return false;
	}

	out_result.collider_id = best_object->get_instance_id();
	out_result.normal = best_normal;
	out_result.position = best_point;
	out_result.rid = best_object->get_self();
	out_result.shape = best_shape;
	return true;
}

int OrblitPhysicsDirectSpaceState2D::intersect_shape(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) {
	if (in_result_max <= 0) {
		return 0;
	}

	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, 0);

	const Rect2 aabb = _get_query_aabb(shape, in_parameters, in_parameters.margin);
	const int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	int count = 0;
	for (int i = 0; i < amount && count < in_result_max; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters)) {
			continue;
		}

		const int shape_idx = space->intersection_query_subindex_results[i];
		if (!OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), _get_global_shape_transform(col_obj, shape_idx), Vector2(), nullptr, nullptr, nullptr, in_parameters.margin)) {
			continue;
		}

		out_results[count].collider_id = col_obj->get_instance_id();
		out_results[count].rid = col_obj->get_self();
		out_results[count].shape = shape_idx;
		count++;
	}

	return count;
}

bool OrblitPhysicsDirectSpaceState2D::cast_motion(const PS2DT::ShapeParameters &in_parameters, real_t &r_closest_safe, real_t &r_closest_unsafe) {
	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const Rect2 aabb = _get_query_aabb(shape, in_parameters, in_parameters.margin);
	const int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	real_t best_safe = 1;
	real_t best_unsafe = 1;

	for (int i = 0; i < amount; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters)) {
			continue;
		}

		const int shape_idx = space->intersection_query_subindex_results[i];
		const CastPair2D pair = { shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), _get_global_shape_transform(col_obj, shape_idx), in_parameters.margin };
		// Skip what the whole motion misses, and what the shape starts inside.
		if (!pair.collides(in_parameters.motion) || pair.collides(Vector2())) {
			continue;
		}

		real_t safe, unsafe;
		_bisect_motion(pair, in_parameters.motion.normalized(), safe, unsafe);
		if (safe < best_safe) {
			best_safe = safe;
			best_unsafe = unsafe;
		}
	}

	r_closest_safe = best_safe;
	r_closest_unsafe = best_unsafe;
	return true;
}

bool OrblitPhysicsDirectSpaceState2D::collide_shape(const PS2DT::ShapeParameters &in_parameters, Vector2 *out_results, int in_result_max, int &out_result_count) {
	if (in_result_max <= 0) {
		return false;
	}

	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const Rect2 aabb = _get_query_aabb(shape, in_parameters, in_parameters.margin);
	const int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	bool collided = false;
	OrblitPhysicsSystem2D::CollCbkData cbk;
	cbk.max = in_result_max;
	cbk.ptr = out_results;

	for (int i = 0; i < amount; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters)) {
			continue;
		}

		const int shape_idx = space->intersection_query_subindex_results[i];
		cbk.valid_dir = Vector2();
		cbk.valid_depth = 0;
		if (OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(shape_idx), _get_global_shape_transform(col_obj, shape_idx), Vector2(), OrblitPhysicsSystem2D::_shape_col_cbk, &cbk, nullptr, in_parameters.margin)) {
			collided = cbk.amount > 0;
		}
	}

	out_result_count = cbk.amount;
	return collided;
}

bool OrblitPhysicsDirectSpaceState2D::rest_info(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeRestInfo *out_info_arg) {
	OrblitShape2D *shape = OrblitPhysicsSystem2D::orblit_singleton->shape_owner.get_or_null(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const real_t margin = MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE);
	const Rect2 aabb = _get_query_aabb(shape, in_parameters, margin);
	const int amount = space->broadphase->cull_aabb(aabb, space->intersection_query_results, OrblitSpace2D::INTERSECTION_QUERY_MAX, space->intersection_query_subindex_results);

	RestContacts2D rest;
	// Contacts at low speed are shallow, so never ask for more than the motion.
	const real_t motion_length = in_parameters.motion.length();
	const real_t min_contact_depth = margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR;
	rest.min_allowed_depth = MIN(motion_length, min_contact_depth);

	for (int i = 0; i < amount; i++) {
		const OrblitCollisionObject2D *col_obj = space->intersection_query_results[i];
		if (!_is_queried(col_obj, in_parameters)) {
			continue;
		}

		rest.object = col_obj;
		rest.shape = space->intersection_query_subindex_results[i];
		OrblitCollisionSolver2D::solve(shape, in_parameters.transform, in_parameters.motion, col_obj->get_shape(rest.shape), _get_global_shape_transform(col_obj, rest.shape), Vector2(), RestContacts2D::add, &rest, nullptr, margin);
	}

	if (rest.best_len == 0 || !rest.best_object) {
		return false;
	}

	out_info_arg->collider_id = rest.best_object->get_instance_id();
	out_info_arg->shape = rest.best_shape;
	out_info_arg->normal = rest.best_normal;
	out_info_arg->point = rest.best_contact;
	out_info_arg->rid = rest.best_object->get_self();
	out_info_arg->linear_velocity = rest.best_object->get_type() == OrblitCollisionObject2D::TYPE_BODY ? _get_velocity_at(static_cast<const OrblitBody2D *>(rest.best_object), rest.best_contact) : Vector2();
	return true;
}

// One body motion test. It frees the body from overlaps, casts its shapes
// along the motion and reads the contact where they stopped.
class OrblitBodyMotion2D final {
	static constexpr int MAX_CONTACTS = 32;
	static constexpr int MAX_EXCLUDED_PAIRS = 32;
	static constexpr int RECOVER_ATTEMPTS = 4;

	// A one way shape that pushed the wrong way, so the cast ignores it.
	struct ExcludedPair {
		const OrblitShape2D *local_shape = nullptr;
		const OrblitCollisionObject2D *against_object = nullptr;
		int against_shape_index = 0;
	};

	struct Cast {
		real_t safe = 1.0;
		real_t unsafe = 1.0;
		int shape = -1;
		bool stuck = false;
	};

	OrblitSpace2D &space;
	OrblitBody2D &body;
	const PS2DT::MotionParameters &parameters;
	const real_t margin;
	const real_t min_contact_depth;
	const real_t motion_length;
	const Vector2 motion_normal;
	Transform2D transform;
	Rect2 aabb;

	ExcludedPair excluded_pairs[MAX_EXCLUDED_PAIRS];
	int excluded_pair_count = 0;

	// Contacts of the running recovery attempt, two points each.
	Vector2 contacts[MAX_CONTACTS * 2];
	real_t priorities[MAX_CONTACTS];

	bool _is_ignored(const OrblitCollisionObject2D *in_object) const;
	bool _is_excluded(const OrblitShape2D *in_shape, const OrblitCollisionObject2D *in_object, int in_against_shape) const;
	bool _is_skipped_ray(const OrblitShape2D *in_shape) const;
	real_t _get_one_way_depth(const OrblitCollisionObject2D *in_object, int in_shape, const Vector2 &in_direction) const;

	bool _recover();
	bool _collect_overlaps(OrblitPhysicsSystem2D::CollCbkData &r_cbk);
	bool _collide_pair(int in_body_shape, int in_candidate, OrblitPhysicsSystem2D::CollCbkData &r_cbk);
	Vector2 _get_recover_motion(int in_contact_count) const;

	Cast _cast_body();
	Cast _cast_shape(int in_body_shape, int in_candidates) const;
	bool _hits_one_way(const CastPair2D &in_pair, const Vector2 &in_direction, real_t in_unsafe) const;

	RestContacts2D _find_rest_contact(const Cast &in_cast);
	void _write_hit(const RestContacts2D &in_rest, const Cast &in_cast, PS2DT::MotionResult &out_result) const;

public:
	OrblitBodyMotion2D(OrblitSpace2D &in_space, OrblitBody2D &in_body, const PS2DT::MotionParameters &in_parameters, const Rect2 &in_body_aabb);

	bool run(PS2DT::MotionResult *out_result);
};

static Vector2 _get_one_way_direction(const OrblitCollisionObject2D *in_object, int in_shape, const Transform2D &in_shape_transform) {
	return in_shape_transform.basis_xform(in_object->get_shape_one_way_collision_direction(in_shape)).normalized();
}

static bool _is_one_way_pair(const OrblitShape2D *in_shape, const OrblitCollisionObject2D *in_object, int in_against_shape) {
	return in_shape->allows_one_way_collision() && in_object->is_shape_set_as_one_way_collision(in_against_shape);
}

OrblitBodyMotion2D::OrblitBodyMotion2D(OrblitSpace2D &in_space, OrblitBody2D &in_body, const PS2DT::MotionParameters &in_parameters, const Rect2 &in_body_aabb) :
		space(in_space),
		body(in_body),
		parameters(in_parameters),
		margin(MAX(in_parameters.margin, TEST_MOTION_MARGIN_MIN_VALUE)),
		min_contact_depth(margin * TEST_MOTION_MIN_CONTACT_DEPTH_FACTOR),
		motion_length(in_parameters.motion.length()),
		motion_normal(in_parameters.motion / motion_length),
		transform(in_parameters.from) {
	// Move the bounds from where the body is now to where the test starts.
	aabb = parameters.from.xform(body.get_inv_transform().xform(in_body_aabb));
	aabb = aabb.grow(margin);
}

bool OrblitBodyMotion2D::_is_ignored(const OrblitCollisionObject2D *in_object) const {
	return parameters.exclude_bodies.has(in_object->get_self()) || parameters.exclude_objects.has(in_object->get_instance_id());
}

bool OrblitBodyMotion2D::_is_excluded(const OrblitShape2D *in_shape, const OrblitCollisionObject2D *in_object, int in_against_shape) const {
	for (int i = 0; i < excluded_pair_count; i++) {
		const ExcludedPair &pair = excluded_pairs[i];
		if (pair.local_shape == in_shape && pair.against_object == in_object && pair.against_shape_index == in_against_shape) {
			return true;
		}
	}
	return false;
}

// Separation rays only snap to the ground, unless they slide like a shape.
bool OrblitBodyMotion2D::_is_skipped_ray(const OrblitShape2D *in_shape) const {
	return !parameters.collide_separation_ray && in_shape->get_type() == PS2DE::SHAPE_SEPARATION_RAY && !static_cast<const OrblitSeparationRayShape2D *>(in_shape)->get_slide_on_slope();
}

// A moving platform gets a deeper margin, by how far it travels into the body.
real_t OrblitBodyMotion2D::_get_one_way_depth(const OrblitCollisionObject2D *in_object, int in_shape, const Vector2 &in_direction) const {
	const real_t owc_margin = in_object->get_shape_one_way_collision_margin(in_shape);
	real_t depth = MAX(owc_margin, margin);
	if (in_object->get_type() != OrblitCollisionObject2D::TYPE_BODY) {
		return depth;
	}

	const OrblitBody2D *other = static_cast<const OrblitBody2D *>(in_object);
	if (other->get_mode() != PS2DE::BODY_MODE_KINEMATIC && other->get_mode() != PS2DE::BODY_MODE_RIGID) {
		return depth;
	}

	Vector2 motion = other->get_linear_velocity() * space.last_step;
	const real_t motion_len = motion.length();
	motion.normalize();
	depth += motion_len * MAX(motion.dot(-in_direction), 0.0);
	return depth;
}

bool OrblitBodyMotion2D::_collide_pair(int in_body_shape, int in_candidate, OrblitPhysicsSystem2D::CollCbkData &r_cbk) {
	const OrblitShape2D *body_shape = body.get_shape(in_body_shape);
	const OrblitCollisionObject2D *col_obj = space.intersection_query_results[in_candidate];
	const int shape_idx = space.intersection_query_subindex_results[in_candidate];
	const Transform2D against_xform = _get_global_shape_transform(col_obj, shape_idx);

	r_cbk.valid_dir = Vector2();
	r_cbk.valid_depth = 0;
	r_cbk.invalid_by_dir = 0;
	if (_is_one_way_pair(body_shape, col_obj, shape_idx)) {
		r_cbk.valid_dir = _get_one_way_direction(col_obj, shape_idx, against_xform);
		r_cbk.valid_depth = _get_one_way_depth(col_obj, shape_idx, r_cbk.valid_dir);
	}

	// The solver can report a collision whose every point was rejected.
	const int passed_before = r_cbk.passed;
	const bool collided = OrblitCollisionSolver2D::solve(body_shape, transform * body.get_shape_transform(in_body_shape), Vector2(), col_obj->get_shape(shape_idx), against_xform, Vector2(), OrblitPhysicsSystem2D::_shape_col_cbk, &r_cbk, nullptr, margin) && r_cbk.passed > passed_before;

	if (!collided && r_cbk.invalid_by_dir > 0 && excluded_pair_count < MAX_EXCLUDED_PAIRS) {
		excluded_pairs[excluded_pair_count++] = { body_shape, col_obj, shape_idx };
	}
	return collided;
}

bool OrblitBodyMotion2D::_collect_overlaps(OrblitPhysicsSystem2D::CollCbkData &r_cbk) {
	bool collided = false;
	int priority_count = 0;
	const int amount = space._cull_aabb_for_body(&body, aabb);

	for (int j = 0; j < body.get_shape_count(); j++) {
		if (body.is_shape_disabled(j)) {
			continue;
		}
		for (int i = 0; i < amount; i++) {
			const OrblitCollisionObject2D *col_obj = space.intersection_query_results[i];
			if (_is_ignored(col_obj)) {
				continue;
			}
			collided |= _collide_pair(j, i, r_cbk);
			while (r_cbk.amount > priority_count) {
				priorities[priority_count++] = col_obj->get_collision_priority();
			}
		}
	}
	return collided;
}

// Pushes out of every contact, weighted by collision priority.
Vector2 OrblitBodyMotion2D::_get_recover_motion(int in_contact_count) const {
	real_t inv_total_weight = 0.0;
	for (int i = 0; i < in_contact_count; i++) {
		inv_total_weight += priorities[i];
	}
	inv_total_weight = Math::is_zero_approx(inv_total_weight) ? 1.0 : (real_t)in_contact_count / inv_total_weight;

	Vector2 recover_motion;
	for (int i = 0; i < in_contact_count; i++) {
		const Vector2 a = contacts[i * 2 + 0];
		const Vector2 b = contacts[i * 2 + 1];
		// The plane on b that faces a.
		const Vector2 n = (a - b).normalized();
		const real_t d = n.dot(b);

		const real_t depth = n.dot(a + recover_motion) - d;
		if (depth > min_contact_depth + CMP_EPSILON) {
			recover_motion -= n * (depth - min_contact_depth) * 0.4 * priorities[i] * inv_total_weight;
		}
	}
	return recover_motion;
}

bool OrblitBodyMotion2D::_recover() {
	bool recovered = false;
	for (int attempt = 0; attempt < RECOVER_ATTEMPTS; attempt++) {
		OrblitPhysicsSystem2D::CollCbkData cbk;
		cbk.max = MAX_CONTACTS;
		cbk.ptr = contacts;
		excluded_pair_count = 0; // Only the last attempt counts.

		if (!_collect_overlaps(cbk)) {
			break;
		}
		recovered = true;

		const Vector2 recover_motion = _get_recover_motion(cbk.amount);
		if (recover_motion == Vector2()) {
			break;
		}
		transform.columns[2] += recover_motion;
		aabb.position += recover_motion;
	}
	return recovered;
}

// A one way shape only stops motion that meets it against its direction.
bool OrblitBodyMotion2D::_hits_one_way(const CastPair2D &in_pair, const Vector2 &in_direction, real_t in_unsafe) const {
	Vector2 contact[2];
	OrblitPhysicsSystem2D::CollCbkData cbk;
	cbk.max = 1;
	cbk.ptr = contact;
	cbk.valid_dir = in_direction;
	cbk.valid_depth = 10e20;

	Vector2 sep = motion_normal;
	const bool collided = OrblitCollisionSolver2D::solve(in_pair.shape, in_pair.transform, parameters.motion * (in_unsafe + space.contact_max_allowed_penetration), in_pair.against, in_pair.against_transform, Vector2(), OrblitPhysicsSystem2D::_shape_col_cbk, &cbk, &sep, 0);
	return collided && cbk.amount != 0;
}

OrblitBodyMotion2D::Cast OrblitBodyMotion2D::_cast_shape(int in_body_shape, int in_candidates) const {
	Cast cast;
	cast.shape = in_body_shape;
	const OrblitShape2D *body_shape = body.get_shape(in_body_shape);
	const Transform2D body_shape_xform = transform * body.get_shape_transform(in_body_shape);

	for (int i = 0; i < in_candidates; i++) {
		const OrblitCollisionObject2D *col_obj = space.intersection_query_results[i];
		const int shape_idx = space.intersection_query_subindex_results[i];
		if (_is_ignored(col_obj) || _is_excluded(body_shape, col_obj, shape_idx)) {
			continue;
		}

		const CastPair2D pair = { body_shape, body_shape_xform, parameters.motion, col_obj->get_shape(shape_idx), _get_global_shape_transform(col_obj, shape_idx), 0 };
		if (!pair.collides(parameters.motion)) {
			continue;
		}

		const bool one_way = _is_one_way_pair(body_shape, col_obj, shape_idx);
		const Vector2 direction = one_way ? _get_one_way_direction(col_obj, shape_idx, pair.against_transform) : Vector2();
		if (pair.collides(Vector2())) {
			// A body moving against the direction passes out of a one way shape.
			if (one_way && motion_normal.dot(direction) < 0) {
				continue;
			}
			return { 0, 0, in_body_shape, true };
		}

		real_t safe, unsafe;
		_bisect_motion(pair, motion_normal, safe, unsafe);
		if (one_way && !_hits_one_way(pair, direction, unsafe)) {
			continue;
		}
		if (safe < cast.safe) {
			cast.safe = safe;
			cast.unsafe = unsafe;
		}
	}
	return cast;
}

OrblitBodyMotion2D::Cast OrblitBodyMotion2D::_cast_body() {
	Rect2 motion_aabb = aabb;
	motion_aabb.position += parameters.motion;
	motion_aabb = motion_aabb.merge(aabb);
	const int amount = space._cull_aabb_for_body(&body, motion_aabb);

	Cast best;
	for (int i = 0; i < body.get_shape_count(); i++) {
		if (body.is_shape_disabled(i) || _is_skipped_ray(body.get_shape(i))) {
			continue;
		}
		const Cast cast = _cast_shape(i, amount);
		if (cast.stuck) {
			return cast;
		}
		if (cast.safe < best.safe) {
			best = cast;
		}
	}
	return best;
}

RestContacts2D OrblitBodyMotion2D::_find_rest_contact(const Cast &in_cast) {
	Transform2D stopped = transform;
	stopped.columns[2] += parameters.motion * in_cast.unsafe;

	RestContacts2D rest;
	// Contacts at low speed are shallow, so never ask for more than the motion.
	rest.min_allowed_depth = MIN(motion_length, min_contact_depth);

	aabb.position += parameters.motion * in_cast.unsafe;
	const int amount = space._cull_aabb_for_body(&body, aabb);

	const int from_shape = in_cast.shape != -1 ? in_cast.shape : 0;
	const int to_shape = in_cast.shape != -1 ? in_cast.shape + 1 : body.get_shape_count();

	for (int j = from_shape; j < to_shape; j++) {
		if (body.is_shape_disabled(j)) {
			continue;
		}

		const Transform2D body_shape_xform = stopped * body.get_shape_transform(j);
		const OrblitShape2D *body_shape = body.get_shape(j);

		for (int i = 0; i < amount; i++) {
			const OrblitCollisionObject2D *col_obj = space.intersection_query_results[i];
			const int shape_idx = space.intersection_query_subindex_results[i];
			if (_is_ignored(col_obj) || _is_excluded(body_shape, col_obj, shape_idx)) {
				continue;
			}

			const Transform2D against_xform = _get_global_shape_transform(col_obj, shape_idx);
			const bool one_way = _is_one_way_pair(body_shape, col_obj, shape_idx);
			rest.valid_dir = one_way ? _get_one_way_direction(col_obj, shape_idx, against_xform) : Vector2();
			rest.valid_depth = one_way ? _get_one_way_depth(col_obj, shape_idx, rest.valid_dir) : 0;
			rest.object = col_obj;
			rest.shape = shape_idx;
			rest.local_shape = j;
			OrblitCollisionSolver2D::solve(body_shape, body_shape_xform, Vector2(), col_obj->get_shape(shape_idx), against_xform, Vector2(), RestContacts2D::add, &rest, nullptr, margin);
		}
	}
	return rest;
}

void OrblitBodyMotion2D::_write_hit(const RestContacts2D &in_rest, const Cast &in_cast, PS2DT::MotionResult &out_result) const {
	out_result.collider = in_rest.best_object->get_self();
	out_result.collider_id = in_rest.best_object->get_instance_id();
	out_result.collider_shape = in_rest.best_shape;
	out_result.collision_local_shape = in_rest.best_local_shape;
	out_result.collision_normal = in_rest.best_normal;
	out_result.collision_point = in_rest.best_contact;
	out_result.collision_depth = in_rest.best_len;
	out_result.collision_safe_fraction = in_cast.safe;
	out_result.collision_unsafe_fraction = in_cast.unsafe;
	out_result.collider_velocity = _get_velocity_at(static_cast<const OrblitBody2D *>(in_rest.best_object), in_rest.best_contact);

	out_result.travel = in_cast.safe * parameters.motion;
	out_result.remainder = parameters.motion - in_cast.safe * parameters.motion;
	out_result.travel += (transform.get_origin() - parameters.from.get_origin());
}

bool OrblitBodyMotion2D::run(PS2DT::MotionResult *out_result) {
	const bool recovered = _recover();
	const Cast cast = _cast_body();

	if ((parameters.recovery_as_collision && recovered) || cast.safe < 1) {
		const RestContacts2D rest = _find_rest_contact(cast);
		if (rest.best_len != 0) {
			if (out_result) {
				_write_hit(rest, cast, *out_result);
			}
			return true;
		}
	}

	if (out_result) {
		out_result->travel = parameters.motion;
		out_result->remainder = Vector2();
		out_result->travel += (transform.get_origin() - parameters.from.get_origin());
	}
	return false;
}

// Areas, itself and excepted bodies never block a body's motion.
static bool _is_motion_obstacle(const OrblitBody2D *in_body, OrblitCollisionObject2D *in_other) {
	if (in_other == in_body || in_other->get_type() == OrblitCollisionObject2D::TYPE_AREA) {
		return false;
	}
	const OrblitBody2D *other = static_cast<const OrblitBody2D *>(in_other);
	return in_body->collides_with(in_other) && !other->has_exception(in_body->get_self()) && !in_body->has_exception(other->get_self());
}

int OrblitSpace2D::_cull_aabb_for_body(OrblitBody2D *in_body, const Rect2 &in_aabb_arg) {
	int amount = broadphase->cull_aabb(in_aabb_arg, intersection_query_results, INTERSECTION_QUERY_MAX, intersection_query_subindex_results);

	// Swap each rejected result out past the end.
	int i = 0;
	while (i < amount) {
		if (_is_motion_obstacle(in_body, intersection_query_results[i])) {
			i++;
			continue;
		}
		amount--;
		SWAP(intersection_query_results[i], intersection_query_results[amount]);
		SWAP(intersection_query_subindex_results[i], intersection_query_subindex_results[amount]);
	}

	return amount;
}

static bool _get_enabled_shapes_aabb(const OrblitBody2D &in_body, Rect2 &r_aabb) {
	bool found = false;
	for (int i = 0; i < in_body.get_shape_count(); i++) {
		if (in_body.is_shape_disabled(i)) {
			continue;
		}
		r_aabb = found ? r_aabb.merge(in_body.get_shape_aabb(i)) : in_body.get_shape_aabb(i);
		found = true;
	}
	return found;
}

bool OrblitSpace2D::test_body_motion(OrblitBody2D *in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result) {
	if (out_result) {
		out_result->collider_id = ObjectID();
		out_result->collider_shape = 0;
	}

	Rect2 body_aabb;
	if (!_get_enabled_shapes_aabb(*in_body, body_aabb)) {
		if (out_result) {
			*out_result = PS2DT::MotionResult();
			out_result->travel = in_parameters.motion;
		}
		return false;
	}

	OrblitBodyMotion2D motion(*this, *in_body, in_parameters, body_aabb);
	return motion.run(out_result);
}

// Assumes a valid collision pair, this should have been checked beforehand in the BVH or octree.
void *OrblitSpace2D::_broadphase_pair(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_self) {
	// Areas go first.
	if (A->get_type() > B->get_type()) {
		SWAP(A, B);
		SWAP(in_subindex_A, in_subindex_B);
	}

	static_cast<OrblitSpace2D *>(in_self)->collision_pairs++;

	if (A->get_type() == OrblitCollisionObject2D::TYPE_BODY) {
		return heap_new(OrblitBodyPair2D(static_cast<OrblitBody2D *>(A), in_subindex_A, static_cast<OrblitBody2D *>(B), in_subindex_B));
	}

	OrblitArea2D *area_a = static_cast<OrblitArea2D *>(A);
	if (B->get_type() == OrblitCollisionObject2D::TYPE_AREA) {
		return heap_new(OrblitArea2Pair2D(static_cast<OrblitArea2D *>(B), in_subindex_B, area_a, in_subindex_A));
	}
	return heap_new(OrblitAreaPair2D(static_cast<OrblitBody2D *>(B), in_subindex_B, area_a, in_subindex_A));
}

void OrblitSpace2D::_broadphase_unpair(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_data_arg, void *in_self) {
	if (!in_data_arg) {
		return;
	}

	static_cast<OrblitSpace2D *>(in_self)->collision_pairs--;
	OrblitConstraint2D *constraint = static_cast<OrblitConstraint2D *>(in_data_arg);
	heap_delete(constraint);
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

// Null for the solver iterations, the one parameter that is a whole number.
real_t OrblitSpace2D::*OrblitSpace2D::_get_real_param(PS2DE::SpaceParameter in_param) {
	switch (in_param) {
		case PS2DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS:
			return &OrblitSpace2D::contact_recycle_radius;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_SEPARATION:
			return &OrblitSpace2D::contact_max_separation;
		case PS2DE::SPACE_PARAM_CONTACT_MAX_ALLOWED_PENETRATION:
			return &OrblitSpace2D::contact_max_allowed_penetration;
		case PS2DE::SPACE_PARAM_CONTACT_DEFAULT_BIAS:
			return &OrblitSpace2D::contact_bias;
		case PS2DE::SPACE_PARAM_BODY_LINEAR_VELOCITY_SLEEP_THRESHOLD:
			return &OrblitSpace2D::body_linear_velocity_sleep_threshold;
		case PS2DE::SPACE_PARAM_BODY_ANGULAR_VELOCITY_SLEEP_THRESHOLD:
			return &OrblitSpace2D::body_angular_velocity_sleep_threshold;
		case PS2DE::SPACE_PARAM_BODY_TIME_TO_SLEEP:
			return &OrblitSpace2D::body_time_to_sleep;
		case PS2DE::SPACE_PARAM_CONSTRAINT_DEFAULT_BIAS:
			return &OrblitSpace2D::constraint_bias;
		case PS2DE::SPACE_PARAM_SOLVER_ITERATIONS:
			break;
	}
	return nullptr;
}

void OrblitSpace2D::set_param(PS2DE::SpaceParameter in_param, real_t in_value) {
	if (in_param == PS2DE::SPACE_PARAM_SOLVER_ITERATIONS) {
		solver_iterations = in_value;
	} else if (real_t OrblitSpace2D::*field = _get_real_param(in_param)) {
		this->*field = in_value;
	}
}

real_t OrblitSpace2D::get_param(PS2DE::SpaceParameter in_param) const {
	if (in_param == PS2DE::SPACE_PARAM_SOLVER_ITERATIONS) {
		return solver_iterations;
	}
	real_t OrblitSpace2D::*field = _get_real_param(in_param);
	return field ? this->*field : 0;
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
