/**************************************************************************/
/*  physics_system_spatial.cpp                                                 */

#include "physics_system_spatial.h"

#include "body_direct_state_spatial.h"
#include "broad_phase_spatial_bvh.h"
#include "joints/cone_twist_joint_spatial.h"
#include "joints/generic_6dof_joint_spatial.h"
#include "joints/hinge_joint_spatial.h"
#include "joints/pin_joint_spatial.h"
#include "joints/slider_joint_spatial.h"

#include "core/debugger/engine_debugger.h"
#include "core/os/os.h"

#define FLUSH_QUERY_CHECK(m_object) \
	RETURN_IF_MSG(m_object->get_space() && flushing_queries, "Can't change this state while flushing queries. Use call_deferred() or set_deferred() to change monitoring state instead.");

RID OrblitPhysicsSystem3D::world_boundary_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitWorldBoundaryShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::separation_ray_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitSeparationRayShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::sphere_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitSphereShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::box_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitBoxShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::capsule_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitCapsuleShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::cylinder_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitCylinderShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::convex_polygon_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitConvexPolygonShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::concave_polygon_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitConcavePolygonShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::heightmap_shape_create() {
	OrblitShape3D *shape = heap_new(OrblitHeightMapShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_self(rid);
	return rid;
}
RID OrblitPhysicsSystem3D::custom_shape_create() {
	RETURN_VALUE_AFTER_ERROR(RID());
}

void OrblitPhysicsSystem3D::shape_set_data(RID in_shape, const Variant &in_data_arg) {
	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	shape->set_data(in_data_arg);
}

void OrblitPhysicsSystem3D::shape_set_custom_solver_bias(RID in_shape, real_t in_bias) {
	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	shape->set_custom_bias(in_bias);
}

PS3DE::ShapeType OrblitPhysicsSystem3D::shape_get_type(RID in_shape) const {
	const OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, PS3DE::SHAPE_CUSTOM);
	return shape->get_type();
}

Variant OrblitPhysicsSystem3D::shape_get_data(RID in_shape) const {
	const OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, Variant());
	RETURN_VALUE_IF(!shape->is_configured(), Variant());
	return shape->get_data();
}

void OrblitPhysicsSystem3D::shape_set_margin(RID in_shape, real_t in_margin) {
}

real_t OrblitPhysicsSystem3D::shape_get_margin(RID in_shape) const {
	return 0.0;
}

real_t OrblitPhysicsSystem3D::shape_get_custom_solver_bias(RID in_shape) const {
	const OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, 0);
	return shape->get_custom_bias();
}

RID OrblitPhysicsSystem3D::space_create() {
	OrblitSpace3D *space = heap_new(OrblitSpace3D);
	RID id = space_owner.make_rid(space);
	space->set_self(id);
	RID area_id = area_create();
	OrblitArea3D *area = area_owner.get_or_null(area_id);
	RETURN_VALUE_IF_NULL(area, RID());
	space->set_default_area(area);
	area->set_space(space);
	area->set_priority(-1);
	RID sgb = body_create();
	body_set_space(sgb, id);
	body_set_mode(sgb, PS3DE::BODY_MODE_STATIC);
	space->set_static_global_body(sgb);

	return id;
}

void OrblitPhysicsSystem3D::space_set_active(RID in_space, bool in_active) {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);
	if (in_active) {
		active_spaces.insert(space);
	} else {
		active_spaces.erase(space);
	}
}

bool OrblitPhysicsSystem3D::space_is_active(RID in_space) const {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, false);

	return active_spaces.has(space);
}

void OrblitPhysicsSystem3D::space_set_param(RID in_space, PS3DE::SpaceParameter in_param, real_t in_value) {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	space->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem3D::space_get_param(RID in_space, PS3DE::SpaceParameter in_param) const {
	const OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0);
	return space->get_param(in_param);
}

PhysicsDirectSpaceState3D *OrblitPhysicsSystem3D::space_get_direct_state(RID in_space) {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, nullptr);
	RETURN_VALUE_IF_MSG((using_threads && !doing_sync) || space->is_locked(), nullptr, "Space state is inaccessible right now, wait for iteration or physics process notification.");

	// Shape edits reach the broadphase on the next step. A query before that would miss them.
	_update_shapes();
	return space->get_direct_state();
}

void OrblitPhysicsSystem3D::space_set_debug_contacts(RID in_space, int in_max_contacts) {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);
	space->set_debug_contacts(in_max_contacts);
}

Vector<Vector3> OrblitPhysicsSystem3D::space_get_contacts(RID in_space) const {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, Vector<Vector3>());
	return space->get_debug_contacts();
}

int OrblitPhysicsSystem3D::space_get_contact_count(RID in_space) const {
	OrblitSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0);
	return space->get_debug_contact_count();
}

RID OrblitPhysicsSystem3D::area_create() {
	OrblitArea3D *area = heap_new(OrblitArea3D);
	RID rid = area_owner.make_rid(area);
	area->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem3D::area_set_space(RID in_area, RID in_space) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitSpace3D *space = nullptr;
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

RID OrblitPhysicsSystem3D::area_get_space(RID in_area) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	OrblitSpace3D *space = area->get_space();
	if (!space) {
		return RID();
	}
	return space->get_self();
}

void OrblitPhysicsSystem3D::area_add_shape(RID in_area, RID in_shape, const Transform3D &in_transform, bool in_disabled) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	area->add_shape(shape, in_transform, in_disabled);
}

void OrblitPhysicsSystem3D::area_set_shape(RID in_area, int in_shape_idx, RID in_shape) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	RETURN_IF(!shape->is_configured());

	area->set_shape(in_shape_idx, shape);
}

void OrblitPhysicsSystem3D::area_set_shape_transform(RID in_area, int in_shape_idx, const Transform3D &in_transform) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_shape_transform(in_shape_idx, in_transform);
}

int OrblitPhysicsSystem3D::area_get_shape_count(RID in_area) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, -1);

	return area->get_shape_count();
}

RID OrblitPhysicsSystem3D::area_get_shape(RID in_area, int in_shape_idx) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	OrblitShape3D *shape = area->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_self();
}

Transform3D OrblitPhysicsSystem3D::area_get_shape_transform(RID in_area, int in_shape_idx) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform3D());

	return area->get_shape_transform(in_shape_idx);
}

void OrblitPhysicsSystem3D::area_remove_shape(RID in_area, int in_shape_idx) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->remove_shape(in_shape_idx);
}

void OrblitPhysicsSystem3D::area_clear_shapes(RID in_area) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	while (area->get_shape_count()) {
		area->remove_shape(0);
	}
}

void OrblitPhysicsSystem3D::area_set_shape_disabled(RID in_area, int in_shape_idx, bool in_disabled) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	RETURN_IF_BAD_INDEX(in_shape_idx, area->get_shape_count());
	FLUSH_QUERY_CHECK(area);
	area->set_shape_disabled(in_shape_idx, in_disabled);
}

void OrblitPhysicsSystem3D::area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) {
	if (space_owner.owns(in_area)) {
		OrblitSpace3D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_instance_id(in_id_arg);
}

ObjectID OrblitPhysicsSystem3D::area_get_object_instance_id(RID in_area) const {
	if (space_owner.owns(in_area)) {
		OrblitSpace3D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, ObjectID());
	return area->get_instance_id();
}

void OrblitPhysicsSystem3D::area_set_param(RID in_area, PS3DE::AreaParameter in_param, const Variant &in_value) {
	if (space_owner.owns(in_area)) {
		OrblitSpace3D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_param(in_param, in_value);
}

void OrblitPhysicsSystem3D::area_set_transform(RID in_area, const Transform3D &in_transform) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	area->set_transform(in_transform);
}

Variant OrblitPhysicsSystem3D::area_get_param(RID in_area, PS3DE::AreaParameter in_param) const {
	if (space_owner.owns(in_area)) {
		OrblitSpace3D *space = space_owner.get_or_null(in_area);
		in_area = space->get_default_area()->get_self();
	}
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Variant());

	return area->get_param(in_param);
}

Transform3D OrblitPhysicsSystem3D::area_get_transform(RID in_area) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform3D());

	return area->get_transform();
}

void OrblitPhysicsSystem3D::area_set_collision_layer(RID in_area, uint32_t in_layer) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsSystem3D::area_get_collision_layer(RID in_area) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_layer();
}

void OrblitPhysicsSystem3D::area_set_collision_mask(RID in_area, uint32_t in_mask_arg) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsSystem3D::area_get_collision_mask(RID in_area) const {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_mask();
}

void OrblitPhysicsSystem3D::area_set_monitorable(RID in_area, bool in_monitorable) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);
	FLUSH_QUERY_CHECK(area);

	area->set_monitorable(in_monitorable);
}

void OrblitPhysicsSystem3D::area_set_monitor_callback(RID in_area, const Callable &in_callback) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_monitor_callback(in_callback.is_valid() ? in_callback : Callable());
}

void OrblitPhysicsSystem3D::area_set_ray_pickable(RID in_area, bool in_enable) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_ray_pickable(in_enable);
}

void OrblitPhysicsSystem3D::area_set_area_monitor_callback(RID in_area, const Callable &in_callback) {
	OrblitArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_area_monitor_callback(in_callback.is_valid() ? in_callback : Callable());
}

/* BODY API */

RID OrblitPhysicsSystem3D::body_create() {
	OrblitBody3D *body = heap_new(OrblitBody3D);
	RID rid = body_owner.make_rid(body);
	body->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem3D::body_set_space(RID in_body, RID in_space) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	OrblitSpace3D *space = nullptr;
	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	if (body->get_space() == space) {
		return; //pointless
	}

	body->clear_constraint_map();
	body->set_space(space);
}

RID OrblitPhysicsSystem3D::body_get_space(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	OrblitSpace3D *space = body->get_space();
	if (!space) {
		return RID();
	}
	return space->get_self();
}

void OrblitPhysicsSystem3D::body_set_mode(RID in_body, PS3DE::BodyMode in_mode) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_mode(in_mode);
}

PS3DE::BodyMode OrblitPhysicsSystem3D::body_get_mode(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, PS3DE::BODY_MODE_STATIC);

	return body->get_mode();
}

void OrblitPhysicsSystem3D::body_add_shape(RID in_body, RID in_shape, const Transform3D &in_transform, bool in_disabled) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	body->add_shape(shape, in_transform, in_disabled);
}

void OrblitPhysicsSystem3D::body_set_shape(RID in_body, int in_shape_idx, RID in_shape) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	OrblitShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);
	RETURN_IF(!shape->is_configured());

	body->set_shape(in_shape_idx, shape);
}
void OrblitPhysicsSystem3D::body_set_shape_transform(RID in_body, int in_shape_idx, const Transform3D &in_transform) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_shape_transform(in_shape_idx, in_transform);
}

int OrblitPhysicsSystem3D::body_get_shape_count(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, -1);

	return body->get_shape_count();
}

RID OrblitPhysicsSystem3D::body_get_shape(RID in_body, int in_shape_idx) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	OrblitShape3D *shape = body->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_self();
}

void OrblitPhysicsSystem3D::body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	RETURN_IF_BAD_INDEX(in_shape_idx, body->get_shape_count());
	FLUSH_QUERY_CHECK(body);

	body->set_shape_disabled(in_shape_idx, in_disabled);
}

Transform3D OrblitPhysicsSystem3D::body_get_shape_transform(RID in_body, int in_shape_idx) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Transform3D());

	return body->get_shape_transform(in_shape_idx);
}

void OrblitPhysicsSystem3D::body_remove_shape(RID in_body, int in_shape_idx) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_shape(in_shape_idx);
}

void OrblitPhysicsSystem3D::body_clear_shapes(RID in_body) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	while (body->get_shape_count()) {
		body->remove_shape(0);
	}
}

void OrblitPhysicsSystem3D::body_set_enable_continuous_collision_detection(RID in_body, bool in_enable) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_continuous_collision_detection(in_enable);
}

bool OrblitPhysicsSystem3D::body_is_continuous_collision_detection_enabled(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	return body->is_continuous_collision_detection_enabled();
}

void OrblitPhysicsSystem3D::body_set_collision_layer(RID in_body, uint32_t in_layer) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsSystem3D::body_get_collision_layer(RID in_body) const {
	const OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_layer();
}

void OrblitPhysicsSystem3D::body_set_collision_mask(RID in_body, uint32_t in_mask_arg) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsSystem3D::body_get_collision_mask(RID in_body) const {
	const OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_mask();
}

void OrblitPhysicsSystem3D::body_set_collision_priority(RID in_body, real_t in_priority) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_priority(in_priority);
}

real_t OrblitPhysicsSystem3D::body_get_collision_priority(RID in_body) const {
	const OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_priority();
}

void OrblitPhysicsSystem3D::body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	if (body) {
		body->set_instance_id(in_id_arg);
		return;
	}

	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	if (soft_body) {
		soft_body->set_instance_id(in_id_arg);
		return;
	}

	RETURN_AFTER_ERROR_MSG("Invalid ID.");
}

ObjectID OrblitPhysicsSystem3D::body_get_object_instance_id(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, ObjectID());

	return body->get_instance_id();
}

void OrblitPhysicsSystem3D::body_set_user_flags(RID in_body, uint32_t in_flags_arg) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
}

uint32_t OrblitPhysicsSystem3D::body_get_user_flags(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return 0;
}

void OrblitPhysicsSystem3D::body_set_param(RID in_body, PS3DE::BodyParameter in_param, const Variant &in_value) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_param(in_param, in_value);
}

Variant OrblitPhysicsSystem3D::body_get_param(RID in_body, PS3DE::BodyParameter in_param) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_param(in_param);
}

void OrblitPhysicsSystem3D::body_reset_mass_properties(RID in_body) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->reset_mass_properties();
}

void OrblitPhysicsSystem3D::body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_state(in_state_arg, in_variant);
}

Variant OrblitPhysicsSystem3D::body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Variant());

	return body->get_state(in_state_arg);
}

void OrblitPhysicsSystem3D::body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	body->apply_central_impulse(in_impulse);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_apply_impulse(RID in_body, const Vector3 &in_impulse, const Vector3 &in_position) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	body->apply_impulse(in_impulse, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_apply_torque_impulse(RID in_body, const Vector3 &in_impulse) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	body->apply_torque_impulse(in_impulse);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_apply_central_force(RID in_body, const Vector3 &in_force) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_central_force(in_force);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_apply_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_force(in_force, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem3D::soft_body_apply_point_impulse(RID in_body, int in_point_index, const Vector3 &in_impulse) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->apply_node_impulse(in_point_index, in_impulse);
}

void OrblitPhysicsSystem3D::soft_body_apply_point_force(RID in_body, int in_point_index, const Vector3 &in_force) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->apply_node_force(in_point_index, in_force);
}

void OrblitPhysicsSystem3D::soft_body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->apply_central_impulse(in_impulse);
}

void OrblitPhysicsSystem3D::soft_body_apply_central_force(RID in_body, const Vector3 &in_force) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->apply_central_force(in_force);
}

void OrblitPhysicsSystem3D::body_apply_torque(RID in_body, const Vector3 &in_torque) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_torque(in_torque);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_add_constant_central_force(RID in_body, const Vector3 &in_force) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_central_force(in_force);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_add_constant_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_force(in_force, in_position);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_add_constant_torque(RID in_body, const Vector3 &in_torque) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_torque(in_torque);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_set_constant_force(RID in_body, const Vector3 &in_force) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_force(in_force);
	if (!in_force.is_zero_approx()) {
		body->wakeup();
	}
}

Vector3 OrblitPhysicsSystem3D::body_get_constant_force(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector3());
	return body->get_constant_force();
}

void OrblitPhysicsSystem3D::body_set_constant_torque(RID in_body, const Vector3 &in_torque) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_torque(in_torque);
	if (!in_torque.is_zero_approx()) {
		body->wakeup();
	}
}

Vector3 OrblitPhysicsSystem3D::body_get_constant_torque(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector3());

	return body->get_constant_torque();
}

void OrblitPhysicsSystem3D::body_set_axis_velocity(RID in_body, const Vector3 &in_axis_velocity) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	_update_shapes();

	Vector3 v = body->get_linear_velocity();
	Vector3 axis = in_axis_velocity.normalized();
	v -= axis * axis.dot(v);
	v += in_axis_velocity;
	body->set_linear_velocity(v);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_set_axis_lock(RID in_body, PS3DE::BodyAxis in_axis, bool in_lock) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_axis_lock(in_axis, in_lock);
	body->wakeup();
}

bool OrblitPhysicsSystem3D::body_is_axis_locked(RID in_body, PS3DE::BodyAxis in_axis) const {
	const OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	return body->is_axis_locked(in_axis);
}

void OrblitPhysicsSystem3D::body_add_collision_exception(RID in_body, RID in_body_b) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_exception(in_body_b);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_remove_collision_exception(RID in_body, RID in_body_b) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_exception(in_body_b);
	body->wakeup();
}

void OrblitPhysicsSystem3D::body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	for (int i = 0; i < body->get_exceptions().size(); i++) {
		in_exceptions->push_back(body->get_exceptions()[i]);
	}
}

void OrblitPhysicsSystem3D::body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
}

real_t OrblitPhysicsSystem3D::body_get_contacts_reported_depth_threshold(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);
	return 0;
}

void OrblitPhysicsSystem3D::body_set_omit_force_integration(RID in_body, bool in_omit) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_omit_force_integration(in_omit);
}

bool OrblitPhysicsSystem3D::body_is_omitting_force_integration(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	return body->get_omit_force_integration();
}

void OrblitPhysicsSystem3D::body_set_max_contacts_reported(RID in_body, int in_contacts) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_max_contacts_reported(in_contacts);
}

int OrblitPhysicsSystem3D::body_get_max_contacts_reported(RID in_body) const {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, -1);
	return body->get_max_contacts_reported();
}

void OrblitPhysicsSystem3D::body_set_state_sync_callback(RID in_body, const Callable &in_callable) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_state_sync_callback(in_callable);
}

void OrblitPhysicsSystem3D::body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_udata) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_force_integration_callback(in_callable, in_udata);
}

void OrblitPhysicsSystem3D::body_set_ray_pickable(RID in_body, bool in_enable) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	body->set_ray_pickable(in_enable);
}

bool OrblitPhysicsSystem3D::body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result) {
	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);
	RETURN_VALUE_IF_NULL(body->get_space(), false);
	RETURN_VALUE_IF(body->get_space()->is_locked(), false);

	_update_shapes();

	return body->get_space()->test_body_motion(body, in_parameters, out_result);
}

PhysicsDirectBodyState3D *OrblitPhysicsSystem3D::body_get_direct_state(RID in_body) {
	RETURN_VALUE_IF_MSG((using_threads && !doing_sync), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	if (!body_owner.owns(in_body)) {
		return nullptr;
	}

	OrblitBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, nullptr);

	if (!body->get_space()) {
		return nullptr;
	}

	RETURN_VALUE_IF_MSG(body->get_space()->is_locked(), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	return body->get_direct_state();
}

/* SOFT BODY */

RID OrblitPhysicsSystem3D::soft_body_create() {
	OrblitSoftBody3D *soft_body = heap_new(OrblitSoftBody3D);
	RID rid = soft_body_owner.make_rid(soft_body);
	soft_body->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem3D::soft_body_update_rendering_system(RID in_body, RequiredParam<PhysicsSystem3DRenderingSystemHandler> in_rendering_system_handler) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);
	EXTRACT_PARAM_OR_FAIL(rendering_system_handler, in_rendering_system_handler);

	soft_body->update_rendering_system(rendering_system_handler);
}

void OrblitPhysicsSystem3D::soft_body_set_space(RID in_body, RID in_space) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	OrblitSpace3D *space = nullptr;
	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	if (soft_body->get_space() == space) {
		return;
	}

	soft_body->set_space(space);
}

RID OrblitPhysicsSystem3D::soft_body_get_space(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, RID());

	OrblitSpace3D *space = soft_body->get_space();
	if (!space) {
		return RID();
	}
	return space->get_self();
}

void OrblitPhysicsSystem3D::soft_body_set_collision_layer(RID in_body, uint32_t in_layer) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_collision_layer(in_layer);
}

uint32_t OrblitPhysicsSystem3D::soft_body_get_collision_layer(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0);

	return soft_body->get_collision_layer();
}

void OrblitPhysicsSystem3D::soft_body_set_collision_mask(RID in_body, uint32_t in_mask_arg) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_collision_mask(in_mask_arg);
}

uint32_t OrblitPhysicsSystem3D::soft_body_get_collision_mask(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0);

	return soft_body->get_collision_mask();
}

void OrblitPhysicsSystem3D::soft_body_add_collision_exception(RID in_body, RID in_body_b) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->add_exception(in_body_b);
}

void OrblitPhysicsSystem3D::soft_body_remove_collision_exception(RID in_body, RID in_body_b) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->remove_exception(in_body_b);
}

void OrblitPhysicsSystem3D::soft_body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	for (int i = 0; i < soft_body->get_exceptions().size(); i++) {
		in_exceptions->push_back(soft_body->get_exceptions()[i]);
	}
}

void OrblitPhysicsSystem3D::soft_body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_state(in_state_arg, in_variant);
}

Variant OrblitPhysicsSystem3D::soft_body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, Variant());

	return soft_body->get_state(in_state_arg);
}

void OrblitPhysicsSystem3D::soft_body_set_transform(RID in_body, const Transform3D &in_transform) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_state(PS3DE::BODY_STATE_TRANSFORM, in_transform);
}

void OrblitPhysicsSystem3D::soft_body_set_ray_pickable(RID in_body, bool in_enable) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_ray_pickable(in_enable);
}

void OrblitPhysicsSystem3D::soft_body_set_simulation_precision(RID in_body, int in_simulation_precision) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_iteration_count(in_simulation_precision);
}

int OrblitPhysicsSystem3D::soft_body_get_simulation_precision(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_iteration_count();
}

void OrblitPhysicsSystem3D::soft_body_set_total_mass(RID in_body, real_t in_total_mass) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_total_mass(in_total_mass);
}

real_t OrblitPhysicsSystem3D::soft_body_get_total_mass(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_total_mass();
}

void OrblitPhysicsSystem3D::soft_body_set_linear_stiffness(RID in_body, real_t in_stiffness) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_linear_stiffness(in_stiffness);
}

real_t OrblitPhysicsSystem3D::soft_body_get_linear_stiffness(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_linear_stiffness();
}

void OrblitPhysicsSystem3D::soft_body_set_shrinking_factor(RID in_body, real_t in_shrinking_factor) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_shrinking_factor(in_shrinking_factor);
}

real_t OrblitPhysicsSystem3D::soft_body_get_shrinking_factor(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_shrinking_factor();
}

void OrblitPhysicsSystem3D::soft_body_set_pressure_coefficient(RID in_body, real_t in_pressure_coefficient) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_pressure_coefficient(in_pressure_coefficient);
}

real_t OrblitPhysicsSystem3D::soft_body_get_pressure_coefficient(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_pressure_coefficient();
}

void OrblitPhysicsSystem3D::soft_body_set_damping_coefficient(RID in_body, real_t in_damping_coefficient) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_damping_coefficient(in_damping_coefficient);
}

real_t OrblitPhysicsSystem3D::soft_body_get_damping_coefficient(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_damping_coefficient();
}

void OrblitPhysicsSystem3D::soft_body_set_drag_coefficient(RID in_body, real_t in_drag_coefficient) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_drag_coefficient(in_drag_coefficient);
}

real_t OrblitPhysicsSystem3D::soft_body_get_drag_coefficient(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, 0.f);

	return soft_body->get_drag_coefficient();
}

void OrblitPhysicsSystem3D::soft_body_set_mesh(RID in_body, RID in_mesh) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_mesh(in_mesh);
}

AABB OrblitPhysicsSystem3D::soft_body_get_bounds(RID in_body) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, AABB());

	return soft_body->get_bounds();
}

void OrblitPhysicsSystem3D::soft_body_move_point(RID in_body, int in_point_index, const Vector3 &in_global_position) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->set_vertex_position(in_point_index, in_global_position);
}

Vector3 OrblitPhysicsSystem3D::soft_body_get_point_global_position(RID in_body, int in_point_index) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, Vector3());

	return soft_body->get_vertex_position(in_point_index);
}

void OrblitPhysicsSystem3D::soft_body_remove_all_pinned_points(RID in_body) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	soft_body->unpin_all_vertices();
}

void OrblitPhysicsSystem3D::soft_body_pin_point(RID in_body, int in_point_index, bool in_pin) {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(soft_body);

	if (in_pin) {
		soft_body->pin_vertex(in_point_index);
	} else {
		soft_body->unpin_vertex(in_point_index);
	}
}

bool OrblitPhysicsSystem3D::soft_body_is_point_pinned(RID in_body, int in_point_index) const {
	OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(soft_body, false);

	return soft_body->is_vertex_pinned(in_point_index);
}

/* JOINT API */

RID OrblitPhysicsSystem3D::joint_create() {
	OrblitJoint3D *joint = heap_new(OrblitJoint3D);
	RID rid = joint_owner.make_rid(joint);
	joint->set_self(rid);
	return rid;
}

void OrblitPhysicsSystem3D::joint_clear(RID in_joint) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	if (joint->get_type() != PS3DE::JOINT_TYPE_MAX) {
		OrblitJoint3D *empty_joint = heap_new(OrblitJoint3D);
		empty_joint->copy_settings_from(joint);

		joint_owner.replace(in_joint, empty_joint);
		heap_delete(joint);
	}
}

void OrblitPhysicsSystem3D::joint_make_pin(RID in_joint, RID in_body_A, const Vector3 &in_local_A, RID in_body_B, const Vector3 &in_local_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitPinJoint3D(body_A, in_local_A, body_B, in_local_B));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::pin_joint_set_param(RID in_joint, PS3DE::PinJointParam in_param, real_t in_value) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	pin_joint->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem3D::pin_joint_get_param(RID in_joint, PS3DE::PinJointParam in_param) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, 0);
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	return pin_joint->get_param(in_param);
}

void OrblitPhysicsSystem3D::pin_joint_set_local_a(RID in_joint, const Vector3 &in_A) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	pin_joint->set_pos_a(in_A);
}

Vector3 OrblitPhysicsSystem3D::pin_joint_get_local_a(RID in_joint) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Vector3());
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, Vector3());
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	return pin_joint->get_position_a();
}

void OrblitPhysicsSystem3D::pin_joint_set_local_b(RID in_joint, const Vector3 &in_B) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	pin_joint->set_pos_b(in_B);
}

Vector3 OrblitPhysicsSystem3D::pin_joint_get_local_b(RID in_joint) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Vector3());
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, Vector3());
	OrblitPinJoint3D *pin_joint = static_cast<OrblitPinJoint3D *>(joint);
	return pin_joint->get_position_b();
}

void OrblitPhysicsSystem3D::joint_make_hinge(RID in_joint, RID in_body_A, const Transform3D &in_frame_A, RID in_body_B, const Transform3D &in_frame_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitHingeJoint3D(body_A, body_B, in_frame_A, in_frame_B));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::joint_make_hinge_simple(RID in_joint, RID in_body_A, const Vector3 &in_pivot_A, const Vector3 &in_axis_A, RID in_body_B, const Vector3 &in_pivot_B, const Vector3 &in_axis_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitHingeJoint3D(body_A, body_B, in_pivot_A, in_pivot_B, in_axis_A, in_axis_B));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::hinge_joint_set_param(RID in_joint, PS3DE::HingeJointParam in_param, real_t in_value) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	OrblitHingeJoint3D *hinge_joint = static_cast<OrblitHingeJoint3D *>(joint);
	hinge_joint->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem3D::hinge_joint_get_param(RID in_joint, PS3DE::HingeJointParam in_param) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, 0);
	OrblitHingeJoint3D *hinge_joint = static_cast<OrblitHingeJoint3D *>(joint);
	return hinge_joint->get_param(in_param);
}

void OrblitPhysicsSystem3D::hinge_joint_set_flag(RID in_joint, PS3DE::HingeJointFlag p_flag, bool in_enabled) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	OrblitHingeJoint3D *hinge_joint = static_cast<OrblitHingeJoint3D *>(joint);
	hinge_joint->set_flag(p_flag, in_enabled);
}

bool OrblitPhysicsSystem3D::hinge_joint_get_flag(RID in_joint, PS3DE::HingeJointFlag p_flag) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, false);
	OrblitHingeJoint3D *hinge_joint = static_cast<OrblitHingeJoint3D *>(joint);
	return hinge_joint->get_flag(p_flag);
}

void OrblitPhysicsSystem3D::joint_set_solver_priority(RID in_joint, int in_priority) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	joint->set_priority(in_priority);
}

int OrblitPhysicsSystem3D::joint_get_solver_priority(RID in_joint) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	return joint->get_priority();
}

void OrblitPhysicsSystem3D::joint_disable_collisions_between_bodies(RID in_joint, bool in_disable) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	joint->disable_collisions_between_bodies(in_disable);

	if (2 == joint->get_body_count()) {
		OrblitBody3D *body_a = *joint->get_body_ptr();
		OrblitBody3D *body_b = *(joint->get_body_ptr() + 1);

		if (in_disable) {
			body_add_collision_exception(body_a->get_self(), body_b->get_self());
			body_add_collision_exception(body_b->get_self(), body_a->get_self());
		} else {
			body_remove_collision_exception(body_a->get_self(), body_b->get_self());
			body_remove_collision_exception(body_b->get_self(), body_a->get_self());
		}
	}
}

bool OrblitPhysicsSystem3D::joint_is_disabled_collisions_between_bodies(RID in_joint) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, true);

	return joint->is_disabled_collisions_between_bodies();
}

PS3DE::JointType OrblitPhysicsSystem3D::joint_get_type(RID in_joint) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, PS3DE::JOINT_TYPE_PIN);
	return joint->get_type();
}

void OrblitPhysicsSystem3D::joint_make_slider(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitSliderJoint3D(body_A, body_B, in_local_frame_A, in_local_frame_B));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::slider_joint_set_param(RID in_joint, PS3DE::SliderJointParam in_param, real_t in_value) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER);
	OrblitSliderJoint3D *slider_joint = static_cast<OrblitSliderJoint3D *>(joint);
	slider_joint->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem3D::slider_joint_get_param(RID in_joint, PS3DE::SliderJointParam in_param) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, 0);
	OrblitSliderJoint3D *slider_joint = static_cast<OrblitSliderJoint3D *>(joint);
	return slider_joint->get_param(in_param);
}

void OrblitPhysicsSystem3D::joint_make_cone_twist(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitConeTwistJoint3D(body_A, body_B, in_local_frame_A, in_local_frame_B));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::cone_twist_joint_set_param(RID in_joint, PS3DE::ConeTwistJointParam in_param, real_t in_value) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST);
	OrblitConeTwistJoint3D *cone_twist_joint = static_cast<OrblitConeTwistJoint3D *>(joint);
	cone_twist_joint->set_param(in_param, in_value);
}

real_t OrblitPhysicsSystem3D::cone_twist_joint_get_param(RID in_joint, PS3DE::ConeTwistJointParam in_param) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, 0);
	OrblitConeTwistJoint3D *cone_twist_joint = static_cast<OrblitConeTwistJoint3D *>(joint);
	return cone_twist_joint->get_param(in_param);
}

void OrblitPhysicsSystem3D::joint_make_generic_6dof(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) {
	OrblitBody3D *body_A = body_owner.get_or_null(in_body_A);
	RETURN_IF_NULL(body_A);

	if (!in_body_B.is_valid()) {
		RETURN_IF_NULL(body_A->get_space());
		in_body_B = body_A->get_space()->get_static_global_body();
	}

	OrblitBody3D *body_B = body_owner.get_or_null(in_body_B);
	RETURN_IF_NULL(body_B);

	RETURN_IF(body_A == body_B);

	OrblitJoint3D *prev_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(prev_joint);

	OrblitJoint3D *joint = heap_new(OrblitGeneric6DOFJoint3D(body_A, body_B, in_local_frame_A, in_local_frame_B, true));

	joint->copy_settings_from(prev_joint);
	joint_owner.replace(in_joint, joint);
	heap_delete(prev_joint);
}

void OrblitPhysicsSystem3D::generic_6dof_joint_set_param(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	OrblitGeneric6DOFJoint3D *generic_6dof_joint = static_cast<OrblitGeneric6DOFJoint3D *>(joint);
	generic_6dof_joint->set_param(in_axis, in_param, in_value);
}

real_t OrblitPhysicsSystem3D::generic_6dof_joint_get_param(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, 0);
	OrblitGeneric6DOFJoint3D *generic_6dof_joint = static_cast<OrblitGeneric6DOFJoint3D *>(joint);
	return generic_6dof_joint->get_param(in_axis, in_param);
}

void OrblitPhysicsSystem3D::generic_6dof_joint_set_flag(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_enable) {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	OrblitGeneric6DOFJoint3D *generic_6dof_joint = static_cast<OrblitGeneric6DOFJoint3D *>(joint);
	generic_6dof_joint->set_flag(in_axis, p_flag, in_enable);
}

bool OrblitPhysicsSystem3D::generic_6dof_joint_get_flag(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag) const {
	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, false);
	OrblitGeneric6DOFJoint3D *generic_6dof_joint = static_cast<OrblitGeneric6DOFJoint3D *>(joint);
	return generic_6dof_joint->get_flag(in_axis, p_flag);
}

void OrblitPhysicsSystem3D::generic_6dof_joint_set_angular_target_rotation(RID in_joint, const Quaternion &in_target_rotation) {
	RETURN_IF_MSG(!in_target_rotation.is_finite() || in_target_rotation.length_squared() <= CMP_EPSILON, "Angular target rotation must be a finite, non-zero quaternion.");

	OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);
	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	PRINT_WARNING_ONCE("Quaternion angular target rotations for Generic6DOFJoint3D are only supported by Jolt Physics. This value will be ignored by OrblitPhysics3D.");
}

Quaternion OrblitPhysicsSystem3D::generic_6dof_joint_get_angular_target_rotation(RID in_joint) const {
	const OrblitJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Quaternion());
	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, Quaternion());

	// OrblitPhysics3D does not apply angular spring equilibrium points, so there is no body-space target to return.
	PRINT_WARNING_ONCE("Quaternion angular target rotations for Generic6DOFJoint3D are only supported by Jolt Physics. OrblitPhysics3D returns the identity quaternion.");
	return Quaternion();
}

void OrblitPhysicsSystem3D::free_rid(RID in_rid) {
	_update_shapes(); //just in case

	if (shape_owner.owns(in_rid)) {
		OrblitShape3D *shape = shape_owner.get_or_null(in_rid);

		while (shape->get_owners().size()) {
			OrblitShapeOwner3D *so = shape->get_owners().begin()->key;
			so->remove_shape(shape);
		}

		shape_owner.free(in_rid);
		heap_delete(shape);
	} else if (body_owner.owns(in_rid)) {
		OrblitBody3D *body = body_owner.get_or_null(in_rid);

		body->set_space(nullptr);

		while (body->get_shape_count()) {
			body->remove_shape(0);
		}

		body_owner.free(in_rid);
		heap_delete(body);
	} else if (soft_body_owner.owns(in_rid)) {
		OrblitSoftBody3D *soft_body = soft_body_owner.get_or_null(in_rid);

		soft_body->set_space(nullptr);

		soft_body_owner.free(in_rid);
		heap_delete(soft_body);
	} else if (area_owner.owns(in_rid)) {
		OrblitArea3D *area = area_owner.get_or_null(in_rid);

		area->set_space(nullptr);

		while (area->get_shape_count()) {
			area->remove_shape(0);
		}

		area_owner.free(in_rid);
		heap_delete(area);
	} else if (space_owner.owns(in_rid)) {
		OrblitSpace3D *space = space_owner.get_or_null(in_rid);

		while (space->get_objects().size()) {
			OrblitCollisionObject3D *co = static_cast<OrblitCollisionObject3D *>(*space->get_objects().begin());
			co->set_space(nullptr);
		}

		active_spaces.erase(space);
		free_rid(space->get_default_area()->get_self());
		free_rid(space->get_static_global_body());

		space_owner.free(in_rid);
		heap_delete(space);
	} else if (joint_owner.owns(in_rid)) {
		OrblitJoint3D *joint = joint_owner.get_or_null(in_rid);

		joint_owner.free(in_rid);
		heap_delete(joint);

	} else {
		RETURN_AFTER_ERROR_MSG("Invalid ID.");
	}
}

void OrblitPhysicsSystem3D::set_active(bool in_active) {
	active = in_active;
}

void OrblitPhysicsSystem3D::init() {
	stepper = heap_new(OrblitStep3D);
}

void OrblitPhysicsSystem3D::step(real_t in_step_arg) {
	if (!active) {
		return;
	}

	_update_shapes();

	island_count = 0;
	active_objects = 0;
	collision_pairs = 0;
	for (OrblitSpace3D *E : active_spaces) {
		stepper->step(E, in_step_arg);
		island_count += E->get_island_count();
		active_objects += E->get_active_objects();
		collision_pairs += E->get_collision_pairs();
	}
}

void OrblitPhysicsSystem3D::sync() {
	doing_sync = true;
}

void OrblitPhysicsSystem3D::flush_queries() {
	if (!active) {
		return;
	}

	flushing_queries = true;

	uint64_t time_beg = OS::get_singleton()->get_ticks_usec();

	for (OrblitSpace3D *E : active_spaces) {
		OrblitSpace3D *space = E;
		space->call_queries();
	}

	flushing_queries = false;

	if (EngineDebugger::is_profiling("servers")) {
		uint64_t total_time[OrblitSpace3D::ELAPSED_TIME_MAX];
		static const char *time_name[OrblitSpace3D::ELAPSED_TIME_MAX] = {
			"integrate_forces",
			"generate_islands",
			"setup_constraints",
			"solve_constraints",
			"integrate_velocities"
		};

		for (int i = 0; i < OrblitSpace3D::ELAPSED_TIME_MAX; i++) {
			total_time[i] = 0;
		}

		for (const OrblitSpace3D *E : active_spaces) {
			for (int i = 0; i < OrblitSpace3D::ELAPSED_TIME_MAX; i++) {
				total_time[i] += E->get_elapsed_time(OrblitSpace3D::ElapsedTime(i));
			}
		}

		Array values;
		values.resize(OrblitSpace3D::ELAPSED_TIME_MAX * 2);
		for (int i = 0; i < OrblitSpace3D::ELAPSED_TIME_MAX; i++) {
			values[i * 2 + 0] = time_name[i];
			values[i * 2 + 1] = USEC_TO_SEC(total_time[i]);
		}
		values.push_back("flush_queries");
		values.push_back(USEC_TO_SEC(OS::get_singleton()->get_ticks_usec() - time_beg));

		values.push_front("physics_spatial");
		EngineDebugger::profiler_add_frame_data("servers", values);
	}
}

void OrblitPhysicsSystem3D::end_sync() {
	doing_sync = false;
}

void OrblitPhysicsSystem3D::finish() {
	heap_delete(stepper);
}

int OrblitPhysicsSystem3D::get_process_info(PS3DE::ProcessInfo in_info) {
	switch (in_info) {
		case PS3DE::INFO_ACTIVE_OBJECTS: {
			return active_objects;
		} break;
		case PS3DE::INFO_COLLISION_PAIRS: {
			return collision_pairs;
		} break;
		case PS3DE::INFO_ISLAND_COUNT: {
			return island_count;
		} break;
	}

	return 0;
}

void OrblitPhysicsSystem3D::_update_shapes() {
	while (pending_shape_update_list.first()) {
		pending_shape_update_list.first()->self()->_shape_changed();
		pending_shape_update_list.remove(pending_shape_update_list.first());
	}
}

void OrblitPhysicsSystem3D::_shape_col_cbk(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata) {
	CollCbkData *cbk = static_cast<CollCbkData *>(in_userdata);

	if (cbk->max == 0) {
		return;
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

		real_t d = in_point_A.distance_squared_to(in_point_B);
		if (d < min_depth) {
			return;
		}
		cbk->ptr[min_depth_idx * 2 + 0] = in_point_A;
		cbk->ptr[min_depth_idx * 2 + 1] = in_point_B;

	} else {
		cbk->ptr[cbk->amount * 2 + 0] = in_point_A;
		cbk->ptr[cbk->amount * 2 + 1] = in_point_B;
		cbk->amount++;
	}
}

OrblitPhysicsSystem3D *OrblitPhysicsSystem3D::orblit_singleton = nullptr;
OrblitPhysicsSystem3D::OrblitPhysicsSystem3D(bool in_using_threads) {
	orblit_singleton = this;
	OrblitBroadPhase3D::create_func = OrblitBroadPhase3DBVH::_create;

	using_threads = in_using_threads;
}
