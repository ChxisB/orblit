/**************************************************************************/
/*  physics_system_planar.cpp                                                 */

#include "physics_system_planar.h"

#include "body_direct_state_planar.h"
#include "broad_phase_planar_bvh.h"
#include "collision_solver_planar.h"

#include "core/debugger/engine_debugger.h"
#include "core/os/os.h"

#define FLUSH_QUERY_CHECK(m_object) \
	RETURN_IF_MSG(m_object->get_space() && flushing_queries, "Can't change this state while flushing queries. Use call_deferred() or set_deferred() to change monitoring state instead.");

RID OrblitPhysicsSystem2D::_shape_create(PS2DE::ShapeType in_shape) {
	OrblitShape2D *shape = nullptr;
	switch (in_shape) {
		case PS2DE::SHAPE_WORLD_BOUNDARY: {
			shape = heap_new(OrblitWorldBoundaryShape2D);
		} break;
		case PS2DE::SHAPE_SEPARATION_RAY: {
			shape = heap_new(OrblitSeparationRayShape2D);
		} break;
		case PS2DE::SHAPE_SEGMENT: {
			shape = heap_new(OrblitSegmentShape2D);
		} break;
		case PS2DE::SHAPE_CIRCLE: {
			shape = heap_new(OrblitCircleShape2D);
		} break;
		case PS2DE::SHAPE_RECTANGLE: {
			shape = heap_new(OrblitRectangleShape2D);
		} break;
		case PS2DE::SHAPE_CAPSULE: {
			shape = heap_new(OrblitCapsuleShape2D);
		} break;
		case PS2DE::SHAPE_CONVEX_POLYGON: {
			shape = heap_new(OrblitConvexPolygonShape2D);
		} break;
		case PS2DE::SHAPE_CONCAVE_POLYGON: {
			shape = heap_new(OrblitConcavePolygonShape2D);
		} break;
		case PS2DE::SHAPE_CUSTOM: {
			RETURN_VALUE_AFTER_ERROR(RID());

		} break;
	}

	RID id = shape_owner.make_rid(shape);
	shape->set_self(id);

	return id;
}

RID OrblitPhysicsSystem2D::world_boundary_shape_create() {
	return _shape_create(PS2DE::SHAPE_WORLD_BOUNDARY);
}

RID OrblitPhysicsSystem2D::separation_ray_shape_create() {
	return _shape_create(PS2DE::SHAPE_SEPARATION_RAY);
}

RID OrblitPhysicsSystem2D::segment_shape_create() {
	return _shape_create(PS2DE::SHAPE_SEGMENT);
}

RID OrblitPhysicsSystem2D::circle_shape_create() {
	return _shape_create(PS2DE::SHAPE_CIRCLE);
}

RID OrblitPhysicsSystem2D::rectangle_shape_create() {
	return _shape_create(PS2DE::SHAPE_RECTANGLE);
}

RID OrblitPhysicsSystem2D::capsule_shape_create() {
	return _shape_create(PS2DE::SHAPE_CAPSULE);
}

RID OrblitPhysicsSystem2D::convex_polygon_shape_create() {
	return _shape_create(PS2DE::SHAPE_CONVEX_POLYGON);
}

RID OrblitPhysicsSystem2D::concave_polygon_shape_create() {
	return _shape_create(PS2DE::SHAPE_CONCAVE_POLYGON);
}

void OrblitPhysicsSystem2D::shape_set_data(RID in_shape, const Variant &in_data_arg) {
	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	shape->set_data(in_data_arg);
}

void OrblitPhysicsSystem2D::shape_set_custom_solver_bias(RID in_shape, real_t in_bias) {
	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	shape->set_custom_bias(in_bias);
}

PS2DE::ShapeType OrblitPhysicsSystem2D::shape_get_type(RID in_shape) const {
	const OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, PS2DE::SHAPE_CUSTOM);
	return shape->get_type();
}

Variant OrblitPhysicsSystem2D::shape_get_data(RID in_shape) const {
	const OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, Variant());
	RETURN_VALUE_IF(!shape->is_configured(), Variant());
	return shape->get_data();
}

real_t OrblitPhysicsSystem2D::shape_get_custom_solver_bias(RID in_shape) const {
	const OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, 0);
	return shape->get_custom_bias();
}

void OrblitPhysicsSystem2D::_shape_col_cbk(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata) {
	CollCbkData *cbk = static_cast<CollCbkData *>(in_userdata);

	if (cbk->max == 0) {
		return;
	}

	Vector2 rel_dir = (in_point_A - in_point_B);
	real_t rel_length2 = rel_dir.length_squared();
	if (cbk->valid_dir != Vector2()) {
		if (cbk->valid_depth < 10e20) {
			if (rel_length2 > cbk->valid_depth * cbk->valid_depth ||
					(rel_length2 > CMP_EPSILON && cbk->valid_dir.dot(rel_dir.normalized()) < CMP_EPSILON)) {
				cbk->invalid_by_dir++;
				return;
			}
		} else {
			if (rel_length2 > 0 && cbk->valid_dir.dot(rel_dir.normalized()) < CMP_EPSILON) {
				return;
			}
		}
	}

	if (cbk->amount == cbk->max) {
		//find least deep
		real_t min_depth = 1e20;
		int min_depth_idx = 0;
		for (int i = 0; i < cbk->amount; i++) {
			real_t d = cbk->ptr[i * 2 + 0].distance_squared_to(cbk->ptr[i * 2 + 1]);
			if (d < min_depth) {
				min_depth = d;
				min_depth_idx = i;
			}
		}

		if (rel_length2 < min_depth) {
			return;
		}
		cbk->ptr[min_depth_idx * 2 + 0] = in_point_A;
		cbk->ptr[min_depth_idx * 2 + 1] = in_point_B;
		cbk->passed++;

	} else {
		cbk->ptr[cbk->amount * 2 + 0] = in_point_A;
		cbk->ptr[cbk->amount * 2 + 1] = in_point_B;
		cbk->amount++;
		cbk->passed++;
	}
}

bool OrblitPhysicsSystem2D::shape_collide(RID in_shape_A, const Transform2D &in_xform_A, const Vector2 &in_motion_A, RID in_shape_B, const Transform2D &in_xform_B, const Vector2 &in_motion_B, Vector2 *out_results, int in_result_max, int &out_result_count) {
	OrblitShape2D *shape_A = shape_owner.get_or_null(in_shape_A);
	RETURN_VALUE_IF_NULL(shape_A, false);
	OrblitShape2D *shape_B = shape_owner.get_or_null(in_shape_B);
	RETURN_VALUE_IF_NULL(shape_B, false);

	if (in_result_max == 0) {
		return OrblitCollisionSolver2D::solve(shape_A, in_xform_A, in_motion_A, shape_B, in_xform_B, in_motion_B, nullptr, nullptr);
	}

	CollCbkData cbk;
	cbk.max = in_result_max;
	cbk.amount = 0;
	cbk.passed = 0;
	cbk.ptr = out_results;

	bool res = OrblitCollisionSolver2D::solve(shape_A, in_xform_A, in_motion_A, shape_B, in_xform_B, in_motion_B, _shape_col_cbk, &cbk);
	out_result_count = cbk.amount;
	return res;
}

RID OrblitPhysicsSystem2D::space_create() {
	OrblitSpace2D *space = heap_new(OrblitSpace2D);
	RID id = space_owner.make_rid(space);
	space->set_self(id);
	RID area_id = area_create();
	OrblitArea2D *area = area_owner.get_or_null(area_id);
	RETURN_VALUE_IF_NULL(area, RID());
	space->set_default_area(area);
	area->set_space(space);
	area->set_priority(-1);

	return id;
}

void OrblitPhysicsSystem2D::space_set_active(RID in_space, bool in_active) {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);
	if (in_active) {
		active_spaces.insert(space);
	} else {
		active_spaces.erase(space);
	}
}

bool OrblitPhysicsSystem2D::space_is_active(RID in_space) const {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, false);

	return active_spaces.has(space);
}

void OrblitPhysicsSystem2D::space_set_param(RID in_space, PS2DE::SpaceParameter in_param, real_t in_value) {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	space->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem2D::space_get_param(RID in_space, PS2DE::SpaceParameter in_param) const {
	const OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0);
	return space->get_param(in_param);
}

void OrblitPhysicsSystem2D::space_set_debug_contacts(RID in_space, int in_max_contacts) {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);
	space->set_debug_contacts(in_max_contacts);
}

Vector<Vector2> OrblitPhysicsSystem2D::space_get_contacts(RID in_space) const {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, Vector<Vector2>());
	return space->get_debug_contacts();
}

int OrblitPhysicsSystem2D::space_get_contact_count(RID in_space) const {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0);
	return space->get_debug_contact_count();
}

PhysicsDirectSpaceState2D *OrblitPhysicsSystem2D::space_get_direct_state(RID in_space) {
	OrblitSpace2D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, nullptr);
	RETURN_VALUE_IF_MSG((using_threads && !doing_sync) || space->is_locked(), nullptr, "Space state is inaccessible right now, wait for iteration or physics process notification.");

	// Shape edits reach the broadphase on the next step. A query before that would miss them.
	_update_shapes();
	return space->get_direct_state();
}

RID OrblitPhysicsSystem2D::area_create() {
	OrblitArea2D *area = heap_new(OrblitArea2D);
	RID rid = area_owner.make_rid(area);
	area->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem2D::area_set_space(RID in_area, RID in_space) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitSpace2D *space = nullptr;
	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	if (area->get_space() == space) {
		return; //pointless
	}

	area->clear_constraints();
	area->set_space(space);
}

RID OrblitPhysicsSystem2D::area_get_space(RID in_area) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	OrblitSpace2D *space = area->get_space();
	if (!space) {
		return RID();
	}
	return space->get_self();
}

void OrblitPhysicsSystem2D::area_add_shape(RID in_area, RID in_shape, const Transform2D &in_transform, bool in_disabled) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	area->add_shape(shape, in_transform, in_disabled);
}

void OrblitPhysicsSystem2D::area_set_shape(RID in_area, int in_shape_idx, RID in_shape) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	RETURN_IF(!shape->is_configured());

	area->set_shape(in_shape_idx, shape);
}

void OrblitPhysicsSystem2D::area_set_shape_transform(RID in_area, int in_shape_idx, const Transform2D &in_transform) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_shape_transform(in_shape_idx, in_transform);
}

void OrblitPhysicsSystem2D::area_set_shape_disabled(RID in_area, int in_shape, bool in_disabled) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	RETURN_IF_BAD_INDEX(in_shape, area->get_shape_count());
	FLUSH_QUERY_CHECK(area);

	area->set_shape_disabled(in_shape, in_disabled);
}

int OrblitPhysicsSystem2D::area_get_shape_count(RID in_area) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, -1);

	return area->get_shape_count();
}

RID OrblitPhysicsSystem2D::area_get_shape(RID in_area, int in_shape_idx) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	OrblitShape2D *shape = area->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_self();
}

Transform2D OrblitPhysicsSystem2D::area_get_shape_transform(RID in_area, int in_shape_idx) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform2D());

	return area->get_shape_transform(in_shape_idx);
}

void OrblitPhysicsSystem2D::area_remove_shape(RID in_area, int in_shape_idx) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->remove_shape(in_shape_idx);
}

void OrblitPhysicsSystem2D::area_clear_shapes(RID in_area) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	while (area->get_shape_count()) {
		area->remove_shape(0);
	}
}

void OrblitPhysicsSystem2D::area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_instance_id(in_id_arg);
}

ObjectID OrblitPhysicsSystem2D::area_get_object_instance_id(RID in_area) const {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, ObjectID());
	return area->get_instance_id();
}

void OrblitPhysicsSystem2D::area_attach_canvas_instance_id(RID in_area, ObjectID in_id_arg) {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_canvas_instance_id(in_id_arg);
}

ObjectID OrblitPhysicsSystem2D::area_get_canvas_instance_id(RID in_area) const {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, ObjectID());
	return area->get_canvas_instance_id();
}

void OrblitPhysicsSystem2D::area_set_param(RID in_area, PS2DE::AreaParameter in_param, const Variant &in_value) {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_param(in_param, in_value);
}

void OrblitPhysicsSystem2D::area_set_transform(RID in_area, const Transform2D &in_transform) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_transform(in_transform);
}

Variant OrblitPhysicsSystem2D::area_get_param(RID in_area, PS2DE::AreaParameter in_param) const {
	if (space_owner.owns(in_area)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Variant());

	return area->get_param(in_param);
}

Transform2D OrblitPhysicsSystem2D::area_get_transform(RID in_area) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform2D());

	return area->get_transform();
}

void OrblitPhysicsSystem2D::area_set_pickable(RID in_area, bool in_pickable) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_pickable(in_pickable);
}

void OrblitPhysicsSystem2D::area_set_monitorable(RID in_area, bool in_monitorable) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	FLUSH_QUERY_CHECK(area);

	area->set_monitorable(in_monitorable);
}

void OrblitPhysicsSystem2D::area_set_collision_layer(RID in_area, uint32_t in_layer) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsSystem2D::area_get_collision_layer(RID in_area) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_layer();
}

void OrblitPhysicsSystem2D::area_set_collision_mask(RID in_area, uint32_t in_mask_arg) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsSystem2D::area_get_collision_mask(RID in_area) const {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_mask();
}

void OrblitPhysicsSystem2D::area_set_monitor_callback(RID in_area, const Callable &in_callback) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_monitor_callback(in_callback.is_valid() ? in_callback : Callable());
}

void OrblitPhysicsSystem2D::area_set_area_monitor_callback(RID in_area, const Callable &in_callback) {
	OrblitArea2D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_area_monitor_callback(in_callback.is_valid() ? in_callback : Callable());
}

/* BODY API */

RID OrblitPhysicsSystem2D::body_create() {
	OrblitBody2D *body = heap_new(OrblitBody2D);
	RID rid = body_owner.make_rid(body);
	body->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem2D::body_set_space(RID in_body, RID in_space) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	OrblitSpace2D *space = nullptr;
	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	if (body->get_space() == space) {
		return; //pointless
	}

	body->clear_constraint_list();
	body->set_space(space);
}

RID OrblitPhysicsSystem2D::body_get_space(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	OrblitSpace2D *space = body->get_space();
	if (!space) {
		return RID();
	}
	return space->get_self();
}

void OrblitPhysicsSystem2D::body_set_mode(RID in_body, PS2DE::BodyMode in_mode) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	FLUSH_QUERY_CHECK(body);

	body->set_mode(in_mode);
}

PS2DE::BodyMode OrblitPhysicsSystem2D::body_get_mode(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, PS2DE::BODY_MODE_STATIC);

	return body->get_mode();
}

void OrblitPhysicsSystem2D::body_add_shape(RID in_body, RID in_shape, const Transform2D &in_transform, bool in_disabled) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	body->add_shape(shape, in_transform, in_disabled);
}

void OrblitPhysicsSystem2D::body_set_shape(RID in_body, int in_shape_idx, RID in_shape) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	OrblitShape2D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	RETURN_IF(!shape->is_configured());

	body->set_shape(in_shape_idx, shape);
}

void OrblitPhysicsSystem2D::body_set_shape_transform(RID in_body, int in_shape_idx, const Transform2D &in_transform) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_shape_transform(in_shape_idx, in_transform);
}

int OrblitPhysicsSystem2D::body_get_shape_count(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, -1);

	return body->get_shape_count();
}

RID OrblitPhysicsSystem2D::body_get_shape(RID in_body, int in_shape_idx) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	OrblitShape2D *shape = body->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_self();
}

Transform2D OrblitPhysicsSystem2D::body_get_shape_transform(RID in_body, int in_shape_idx) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Transform2D());

	return body->get_shape_transform(in_shape_idx);
}

void OrblitPhysicsSystem2D::body_remove_shape(RID in_body, int in_shape_idx) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_shape(in_shape_idx);
}

void OrblitPhysicsSystem2D::body_clear_shapes(RID in_body) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	while (body->get_shape_count()) {
		body->remove_shape(0);
	}
}

void OrblitPhysicsSystem2D::body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	RETURN_IF_BAD_INDEX(in_shape_idx, body->get_shape_count());
	FLUSH_QUERY_CHECK(body);

	body->set_shape_disabled(in_shape_idx, in_disabled);
}

void OrblitPhysicsSystem2D::body_set_shape_as_one_way_collision(RID in_body, int in_shape_idx, bool in_enable, real_t in_margin, const Vector2 &in_direction) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	RETURN_IF_BAD_INDEX(in_shape_idx, body->get_shape_count());
	FLUSH_QUERY_CHECK(body);

	body->set_shape_as_one_way_collision(in_shape_idx, in_enable, in_margin, in_direction);
}

void OrblitPhysicsSystem2D::body_set_continuous_collision_detection_mode(RID in_body, PS2DE::CCDMode in_mode) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_continuous_collision_detection_mode(in_mode);
}

PS2DE::CCDMode OrblitPhysicsSystem2D::body_get_continuous_collision_detection_mode(RID in_body) const {
	const OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, PS2DE::CCD_MODE_DISABLED);

	return body->get_continuous_collision_detection_mode();
}

void OrblitPhysicsSystem2D::body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_instance_id(in_id_arg);
}

ObjectID OrblitPhysicsSystem2D::body_get_object_instance_id(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, ObjectID());

	return body->get_instance_id();
}

void OrblitPhysicsSystem2D::body_attach_canvas_instance_id(RID in_body, ObjectID in_id_arg) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_canvas_instance_id(in_id_arg);
}

ObjectID OrblitPhysicsSystem2D::body_get_canvas_instance_id(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, ObjectID());

	return body->get_canvas_instance_id();
}

void OrblitPhysicsSystem2D::body_set_collision_layer(RID in_body, uint32_t in_layer) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsSystem2D::body_get_collision_layer(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_layer();
}

void OrblitPhysicsSystem2D::body_set_collision_mask(RID in_body, uint32_t in_mask_arg) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsSystem2D::body_get_collision_mask(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_mask();
}

void OrblitPhysicsSystem2D::body_set_collision_priority(RID in_body, real_t in_priority) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_priority(in_priority);
}

real_t OrblitPhysicsSystem2D::body_get_collision_priority(RID in_body) const {
	const OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_priority();
}

void OrblitPhysicsSystem2D::body_set_param(RID in_body, PS2DE::BodyParameter in_param, const Variant &in_value) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_param(in_param, in_value);
}

Variant OrblitPhysicsSystem2D::body_get_param(RID in_body, PS2DE::BodyParameter in_param) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_param(in_param);
}

void OrblitPhysicsSystem2D::body_reset_mass_properties(RID in_body) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->reset_mass_properties();
}

void OrblitPhysicsSystem2D::body_set_state(RID in_body, PS2DE::BodyState in_state_arg, const Variant &in_variant) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_state(in_state_arg, in_variant);
}

Variant OrblitPhysicsSystem2D::body_get_state(RID in_body, PS2DE::BodyState in_state_arg) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Variant());

	return body->get_state(in_state_arg);
}

void OrblitPhysicsSystem2D::body_apply_central_impulse(RID in_body, const Vector2 &in_impulse) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_central_impulse(in_impulse);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_apply_torque_impulse(RID in_body, real_t in_torque) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	body->apply_torque_impulse(in_torque);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_apply_impulse(RID in_body, const Vector2 &in_impulse, const Vector2 &in_position) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	body->apply_impulse(in_impulse, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_apply_central_force(RID in_body, const Vector2 &in_force) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_central_force(in_force);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_apply_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_force(in_force, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_apply_torque(RID in_body, real_t in_torque) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_torque(in_torque);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_add_constant_central_force(RID in_body, const Vector2 &in_force) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_central_force(in_force);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_add_constant_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_force(in_force, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_add_constant_torque(RID in_body, real_t in_torque) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_torque(in_torque);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_set_constant_force(RID in_body, const Vector2 &in_force) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_force(in_force);
	if (!in_force.is_zero_approx()) {
		body->wakeup();
	}
}

Vector2 OrblitPhysicsSystem2D::body_get_constant_force(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector2());
	return body->get_constant_force();
}

void OrblitPhysicsSystem2D::body_set_constant_torque(RID in_body, real_t in_torque) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_torque(in_torque);
	if (!Math::is_zero_approx(in_torque)) {
		body->wakeup();
	}
}

real_t OrblitPhysicsSystem2D::body_get_constant_torque(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_constant_torque();
}

void OrblitPhysicsSystem2D::body_set_axis_velocity(RID in_body, const Vector2 &in_axis_velocity) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	Vector2 v = body->get_linear_velocity();
	Vector2 axis = in_axis_velocity.normalized();
	v -= axis * axis.dot(v);
	v += in_axis_velocity;
	body->set_linear_velocity(v);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_add_collision_exception(RID in_body, RID in_body_b) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_exception(in_body_b);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_remove_collision_exception(RID in_body, RID in_body_b) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_exception(in_body_b);
	body->wakeup();
}

void OrblitPhysicsSystem2D::body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	for (int i = 0; i < body->get_exceptions().size(); i++) {
		in_exceptions->push_back(body->get_exceptions()[i]);
	}
}

void OrblitPhysicsSystem2D::body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
}

real_t OrblitPhysicsSystem2D::body_get_contacts_reported_depth_threshold(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);
	return 0;
}

void OrblitPhysicsSystem2D::body_set_omit_force_integration(RID in_body, bool in_omit) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_omit_force_integration(in_omit);
}

bool OrblitPhysicsSystem2D::body_is_omitting_force_integration(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	return body->get_omit_force_integration();
}

void OrblitPhysicsSystem2D::body_set_max_contacts_reported(RID in_body, int in_contacts) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_max_contacts_reported(in_contacts);
}

int OrblitPhysicsSystem2D::body_get_max_contacts_reported(RID in_body) const {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, -1);
	return body->get_max_contacts_reported();
}

void OrblitPhysicsSystem2D::body_set_state_sync_callback(RID in_body, const Callable &in_callable) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_state_sync_callback(in_callable);
}

void OrblitPhysicsSystem2D::body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_udata) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_force_integration_callback(in_callable, in_udata);
}

bool OrblitPhysicsSystem2D::body_collide_shape(RID in_body, int in_body_shape, RID in_shape, const Transform2D &in_shape_xform, const Vector2 &in_motion, Vector2 *out_results, int in_result_max, int &out_result_count) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	RETURN_VALUE_IF_BAD_INDEX(in_body_shape, body->get_shape_count(), false);

	return shape_collide(body->get_shape(in_body_shape)->get_self(), body->get_transform() * body->get_shape_transform(in_body_shape), Vector2(), in_shape, in_shape_xform, in_motion, out_results, in_result_max, out_result_count);
}

void OrblitPhysicsSystem2D::body_set_pickable(RID in_body, bool in_pickable) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_pickable(in_pickable);
}

bool OrblitPhysicsSystem2D::body_test_motion(RID in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result) {
	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	RETURN_VALUE_IF_NULL(body->get_space(), false);
	RETURN_VALUE_IF(body->get_space()->is_locked(), false);

	_update_shapes();

	return body->get_space()->test_body_motion(body, in_parameters, out_result);
}

PhysicsDirectBodyState2D *OrblitPhysicsSystem2D::body_get_direct_state(RID in_body) {
	RETURN_VALUE_IF_MSG((using_threads && !doing_sync), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	if (!body_owner.owns(in_body)) {
		return nullptr;
	}

	OrblitBody2D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, nullptr);

	if (!body->get_space()) {
		return nullptr;
	}

	RETURN_VALUE_IF_MSG(body->get_space()->is_locked(), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	return body->get_direct_state();
}

/* JOINT API */

RID OrblitPhysicsSystem2D::joint_create() {
	OrblitJoint2D *joint = heap_new(OrblitJoint2D);
	RID joint_rid = joint_owner.make_rid(joint);
	joint->set_self(joint_rid);
	return joint_rid;
}

void OrblitPhysicsSystem2D::joint_clear(RID in_joint) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	if (joint->get_type() != PS2DE::JOINT_TYPE_MAX) {
		OrblitJoint2D *empty_joint = heap_new(OrblitJoint2D);
		empty_joint->copy_settings_from(joint);

		joint_owner.replace(in_joint, empty_joint);
		heap_delete(joint);
	}
}

void OrblitPhysicsSystem2D::joint_set_param(RID in_joint, PS2DE::JointParam in_param, real_t in_value) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	switch (in_param) {
		case PS2DE::JOINT_PARAM_BIAS:
			joint->set_bias(in_value);
			break;
		case PS2DE::JOINT_PARAM_MAX_BIAS:
			joint->set_max_bias(in_value);
			break;
		case PS2DE::JOINT_PARAM_MAX_FORCE:
			joint->set_max_force(in_value);
			break;
	}
}

real_t OrblitPhysicsSystem2D::joint_get_param(RID in_joint, PS2DE::JointParam in_param) const {
	const OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, -1);

	switch (in_param) {
		case PS2DE::JOINT_PARAM_BIAS:
			return joint->get_bias();
			break;
		case PS2DE::JOINT_PARAM_MAX_BIAS:
			return joint->get_max_bias();
			break;
		case PS2DE::JOINT_PARAM_MAX_FORCE:
			return joint->get_max_force();
			break;
	}

	return 0;
}

void OrblitPhysicsSystem2D::joint_disable_collisions_between_bodies(RID in_joint, const bool in_disable) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	joint->disable_collisions_between_bodies(in_disable);

	if (2 == joint->get_body_count()) {
		OrblitBody2D *body_a = *joint->get_body_ptr();
		OrblitBody2D *body_b = *(joint->get_body_ptr() + 1);

		if (in_disable) {
			body_add_collision_exception(body_a->get_self(), body_b->get_self());
			body_add_collision_exception(body_b->get_self(), body_a->get_self());
		} else {
			body_remove_collision_exception(body_a->get_self(), body_b->get_self());
			body_remove_collision_exception(body_b->get_self(), body_a->get_self());
		}
	}
}

bool OrblitPhysicsSystem2D::joint_is_disabled_collisions_between_bodies(RID in_joint) const {
	const OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, true);

	return joint->is_disabled_collisions_between_bodies();
}

void OrblitPhysicsSystem2D::joint_make_pin(RID in_joint, const Vector2 &in_pos_arg, RID in_body_a, RID in_body_b) {
	OrblitBody2D *A = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(A);
	OrblitBody2D *B = nullptr;
	if (body_owner.owns(in_body_b)) {
		B = body_owner.get_or_null(in_body_b);
		RETURN_IF_NULL(B);
	}

	OrblitJoint2D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint2D *joint = heap_new(OrblitPinJoint2D(in_pos_arg, A, B));

	joint_owner.replace(in_joint, joint);
	joint->copy_settings_from(prev_joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem2D::joint_make_groove(RID in_joint, const Vector2 &in_a_groove1, const Vector2 &in_a_groove2, const Vector2 &in_b_anchor, RID in_body_a, RID in_body_b) {
	OrblitBody2D *A = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(A);

	OrblitBody2D *B = body_owner.get_or_null(in_body_b);
	RETURN_IF_NULL(B);

	OrblitJoint2D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint2D *joint = heap_new(OrblitGrooveJoint2D(in_a_groove1, in_a_groove2, in_b_anchor, A, B));

	joint_owner.replace(in_joint, joint);
	joint->copy_settings_from(prev_joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem2D::joint_make_damped_spring(RID in_joint, const Vector2 &in_anchor_a, const Vector2 &in_anchor_b, RID in_body_a, RID in_body_b) {
	OrblitBody2D *A = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(A);

	OrblitBody2D *B = body_owner.get_or_null(in_body_b);
	RETURN_IF_NULL(B);

	OrblitJoint2D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint2D *joint = heap_new(OrblitDampedSpringJoint2D(in_anchor_a, in_anchor_b, A, B));

	joint_owner.replace(in_joint, joint);
	joint->copy_settings_from(prev_joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem2D::pin_joint_set_flag(RID in_joint, PS2DE::PinJointFlag p_flag, bool in_enabled) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS2DE::JOINT_TYPE_PIN);

	OrblitPinJoint2D *pin_joint = static_cast<OrblitPinJoint2D *>(joint);
	pin_joint->set_flag(p_flag, in_enabled);
}

bool OrblitPhysicsSystem2D::pin_joint_get_flag(RID in_joint, PS2DE::PinJointFlag p_flag) const {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);
	RETURN_VALUE_IF(joint->get_type() != PS2DE::JOINT_TYPE_PIN, false);

	OrblitPinJoint2D *pin_joint = static_cast<OrblitPinJoint2D *>(joint);
	return pin_joint->get_flag(p_flag);
}

void OrblitPhysicsSystem2D::pin_joint_set_param(RID in_joint, PS2DE::PinJointParam in_param, real_t in_value) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS2DE::JOINT_TYPE_PIN);

	OrblitPinJoint2D *pin_joint = static_cast<OrblitPinJoint2D *>(joint);
	pin_joint->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem2D::pin_joint_get_param(RID in_joint, PS2DE::PinJointParam in_param) const {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS2DE::JOINT_TYPE_PIN, 0);

	OrblitPinJoint2D *pin_joint = static_cast<OrblitPinJoint2D *>(joint);
	return pin_joint->get_param(in_param);
}

void OrblitPhysicsSystem2D::damped_spring_joint_set_param(RID in_joint, PS2DE::DampedSpringParam in_param, real_t in_value) {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS2DE::JOINT_TYPE_DAMPED_SPRING);

	OrblitDampedSpringJoint2D *dsj = static_cast<OrblitDampedSpringJoint2D *>(joint);
	dsj->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem2D::damped_spring_joint_get_param(RID in_joint, PS2DE::DampedSpringParam in_param) const {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS2DE::JOINT_TYPE_DAMPED_SPRING, 0);

	OrblitDampedSpringJoint2D *dsj = static_cast<OrblitDampedSpringJoint2D *>(joint);
	return dsj->get_param(in_param);
}

PS2DE::JointType OrblitPhysicsSystem2D::joint_get_type(RID in_joint) const {
	OrblitJoint2D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, PS2DE::JOINT_TYPE_PIN);

	return joint->get_type();
}

void OrblitPhysicsSystem2D::free_rid(RID in_rid) {
	_update_shapes(); // just in case

	if (shape_owner.owns(in_rid)) {
		OrblitShape2D *shape = shape_owner.get_or_null(in_rid);

		while (shape->get_owners().size()) {
			OrblitShapeOwner2D *so = shape->get_owners().begin()->key;
			so->remove_shape(shape);
		}

		shape_owner.free(in_rid);
		heap_delete(shape);
	} else if (body_owner.owns(in_rid)) {
		OrblitBody2D *body = body_owner.get_or_null(in_rid);

		body_set_space(in_rid, RID());

		while (body->get_shape_count()) {
			body->remove_shape(0);
		}

		body_owner.free(in_rid);
		heap_delete(body);

	} else if (area_owner.owns(in_rid)) {
		OrblitArea2D *area = area_owner.get_or_null(in_rid);

		area->set_space(nullptr);

		while (area->get_shape_count()) {
			area->remove_shape(0);
		}

		area_owner.free(in_rid);
		heap_delete(area);
	} else if (space_owner.owns(in_rid)) {
		OrblitSpace2D *space = space_owner.get_or_null(in_rid);

		while (space->get_objects().size()) {
			OrblitCollisionObject2D *co = static_cast<OrblitCollisionObject2D *>(*space->get_objects().begin());
			co->set_space(nullptr);
		}

		active_spaces.erase(space);
		free_rid(space->get_default_area()->get_self());
		space_owner.free(in_rid);
		heap_delete(space);
	} else if (joint_owner.owns(in_rid)) {
		OrblitJoint2D *joint = joint_owner.get_or_null(in_rid);

		joint_owner.free(in_rid);
		heap_delete(joint);

	} else {
		RETURN_AFTER_ERROR_MSG("Invalid ID.");
	}
}

void OrblitPhysicsSystem2D::set_active(bool in_active) {
	active = in_active;
}

void OrblitPhysicsSystem2D::init() {
	doing_sync = false;
	stepper = heap_new(OrblitStep2D);
}

void OrblitPhysicsSystem2D::step(real_t in_step_arg) {
	if (!active) {
		return;
	}

	_update_shapes();

	island_count = 0;
	active_objects = 0;
	collision_pairs = 0;
	for (OrblitSpace2D *E : active_spaces) {
		stepper->step(E, in_step_arg);
		island_count += E->get_island_count();
		active_objects += E->get_active_objects();
		collision_pairs += E->get_collision_pairs();
	}
}

void OrblitPhysicsSystem2D::sync() {
	doing_sync = true;
}

void OrblitPhysicsSystem2D::flush_queries() {
	if (!active) {
		return;
	}

	flushing_queries = true;

	uint64_t time_beg = OS::get_singleton()->get_ticks_usec();

	for (OrblitSpace2D *E : active_spaces) {
		E->call_queries();
	}

	flushing_queries = false;

	if (EngineDebugger::is_profiling("servers")) {
		uint64_t total_time[OrblitSpace2D::ELAPSED_TIME_MAX];
		static const char *time_name[OrblitSpace2D::ELAPSED_TIME_MAX] = {
			"integrate_forces",
			"generate_islands",
			"setup_constraints",
			"solve_constraints",
			"integrate_velocities"
		};

		for (int i = 0; i < OrblitSpace2D::ELAPSED_TIME_MAX; i++) {
			total_time[i] = 0;
		}

		for (const OrblitSpace2D *E : active_spaces) {
			for (int i = 0; i < OrblitSpace2D::ELAPSED_TIME_MAX; i++) {
				total_time[i] += E->get_elapsed_time(OrblitSpace2D::ElapsedTime(i));
			}
		}

		Array values;
		values.resize(OrblitSpace2D::ELAPSED_TIME_MAX * 2);
		for (int i = 0; i < OrblitSpace2D::ELAPSED_TIME_MAX; i++) {
			values[i * 2 + 0] = time_name[i];
			values[i * 2 + 1] = USEC_TO_SEC(total_time[i]);
		}
		values.push_back("flush_queries");
		values.push_back(USEC_TO_SEC(OS::get_singleton()->get_ticks_usec() - time_beg));

		values.push_front("physics_planar");
		EngineDebugger::profiler_add_frame_data("servers", values);
	}
}

void OrblitPhysicsSystem2D::end_sync() {
	doing_sync = false;
}

void OrblitPhysicsSystem2D::finish() {
	heap_delete(stepper);
}

void OrblitPhysicsSystem2D::_update_shapes() {
	while (pending_shape_update_list.first()) {
		pending_shape_update_list.first()->self()->_shape_changed();
		pending_shape_update_list.remove(pending_shape_update_list.first());
	}
}

int OrblitPhysicsSystem2D::get_process_info(PS2DE::ProcessInfo in_info) {
	switch (in_info) {
		case PS2DE::INFO_ACTIVE_OBJECTS: {
			return active_objects;
		} break;
		case PS2DE::INFO_COLLISION_PAIRS: {
			return collision_pairs;
		} break;
		case PS2DE::INFO_ISLAND_COUNT: {
			return island_count;
		} break;
	}

	return 0;
}

OrblitPhysicsSystem2D *OrblitPhysicsSystem2D::orblit_singleton = nullptr;

OrblitPhysicsSystem2D::OrblitPhysicsSystem2D(bool in_using_threads) {
	orblit_singleton = this;
	OrblitBroadPhase2D::create_func = OrblitBroadPhase2DBVH::_create;

	using_threads = in_using_threads;
}
