/**************************************************************************/
/*  jolt_physics_system_spatial.cpp                                            */

#include "jolt_physics_system_spatial.h"

#include "joints/jolt_cone_twist_joint_spatial.h"
#include "joints/jolt_generic_6dof_joint_spatial.h"
#include "joints/jolt_hinge_joint_spatial.h"
#include "joints/jolt_joint_spatial.h"
#include "joints/jolt_pin_joint_spatial.h"
#include "joints/jolt_slider_joint_spatial.h"
#include "objects/jolt_area_spatial.h"
#include "objects/jolt_body_spatial.h"
#include "objects/jolt_soft_body_spatial.h"
#include "shapes/jolt_box_shape_spatial.h"
#include "shapes/jolt_capsule_shape_spatial.h"
#include "shapes/jolt_concave_polygon_shape_spatial.h"
#include "shapes/jolt_convex_polygon_shape_spatial.h"
#include "shapes/jolt_cylinder_shape_spatial.h"
#include "shapes/jolt_height_map_shape_spatial.h"
#include "shapes/jolt_separation_ray_shape_spatial.h"
#include "shapes/jolt_sphere_shape_spatial.h"
#include "shapes/jolt_world_boundary_shape_spatial.h"
#include "spaces/jolt_job_system.h"
#include "spaces/jolt_physics_direct_space_state_spatial.h"
#include "spaces/jolt_space_spatial.h"
#include "spaces/jolt_temp_allocator.h"

JoltPhysicsSystem3D::JoltPhysicsSystem3D(bool in_on_separate_thread) :
		on_separate_thread(in_on_separate_thread) {
	singleton = this;
}

JoltPhysicsSystem3D::~JoltPhysicsSystem3D() {
	if (singleton == this) {
		singleton = nullptr;
	}
}

RID JoltPhysicsSystem3D::world_boundary_shape_create() {
	JoltShape3D *shape = heap_new(JoltWorldBoundaryShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::separation_ray_shape_create() {
	JoltShape3D *shape = heap_new(JoltSeparationRayShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::sphere_shape_create() {
	JoltShape3D *shape = heap_new(JoltSphereShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::box_shape_create() {
	JoltShape3D *shape = heap_new(JoltBoxShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::capsule_shape_create() {
	JoltShape3D *shape = heap_new(JoltCapsuleShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::cylinder_shape_create() {
	JoltShape3D *shape = heap_new(JoltCylinderShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::convex_polygon_shape_create() {
	JoltShape3D *shape = heap_new(JoltConvexPolygonShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::concave_polygon_shape_create() {
	JoltShape3D *shape = heap_new(JoltConcavePolygonShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::heightmap_shape_create() {
	JoltShape3D *shape = heap_new(JoltHeightMapShape3D);
	RID rid = shape_owner.make_rid(shape);
	shape->set_rid(rid);
	return rid;
}

RID JoltPhysicsSystem3D::custom_shape_create() {
	RETURN_VALUE_AFTER_ERROR_MSG(RID(), "Custom shapes are not supported.");
}

void JoltPhysicsSystem3D::shape_set_data(RID in_shape, const Variant &in_data_arg) {
	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	shape->set_data(in_data_arg);
}

Variant JoltPhysicsSystem3D::shape_get_data(RID in_shape) const {
	const JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, Variant());

	return shape->get_data();
}

void JoltPhysicsSystem3D::shape_set_custom_solver_bias(RID in_shape, real_t in_bias) {
	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	shape->set_solver_bias((float)in_bias);
}

PS3DE::ShapeType JoltPhysicsSystem3D::shape_get_type(RID in_shape) const {
	const JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, PS3DE::SHAPE_CUSTOM);

	return shape->get_type();
}

void JoltPhysicsSystem3D::shape_set_margin(RID in_shape, real_t in_margin) {
	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	shape->set_margin((float)in_margin);
}

real_t JoltPhysicsSystem3D::shape_get_margin(RID in_shape) const {
	const JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, 0.0);

	return (real_t)shape->get_margin();
}

real_t JoltPhysicsSystem3D::shape_get_custom_solver_bias(RID in_shape) const {
	const JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_VALUE_IF_NULL(shape, 0.0);

	return (real_t)shape->get_solver_bias();
}

RID JoltPhysicsSystem3D::space_create() {
	JoltSpace3D *space = heap_new(JoltSpace3D(job_system, temp_allocator));
	RID rid = space_owner.make_rid(space);
	space->set_rid(rid);

	const RID default_area_rid = area_create();
	JoltArea3D *default_area = area_owner.get_or_null(default_area_rid);
	RETURN_VALUE_IF_NULL(default_area, RID());
	space->set_default_area(default_area);
	default_area->set_space(space);

	return rid;
}

void JoltPhysicsSystem3D::space_set_active(RID in_space, bool in_active) {
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	if (in_active) {
		space->set_active(true);
		active_spaces.insert(space);
	} else {
		space->set_active(false);
		active_spaces.erase(space);
	}
}

bool JoltPhysicsSystem3D::space_is_active(RID in_space) const {
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, false);

	return active_spaces.has(space);
}

void JoltPhysicsSystem3D::space_set_param(RID in_space, PS3DE::SpaceParameter in_param, real_t in_value) {
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	space->set_param(in_param, (double)in_value);
}

real_t JoltPhysicsSystem3D::space_get_param(RID in_space, PS3DE::SpaceParameter in_param) const {
	const JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0.0);

	return (real_t)space->get_param(in_param);
}

PhysicsDirectSpaceState3D *JoltPhysicsSystem3D::space_get_direct_state(RID in_space) {
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, nullptr);
	RETURN_VALUE_IF_MSG((on_separate_thread && !doing_sync) || space->is_stepping(), nullptr, "Space state is inaccessible right now, wait for iteration or physics process notification.");

	return space->get_direct_state();
}

void JoltPhysicsSystem3D::space_set_debug_contacts(RID in_space, int in_max_contacts) {
#ifdef DEBUG_ENABLED
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	space->set_max_debug_contacts(in_max_contacts);
#endif
}

PackedVector3Array JoltPhysicsSystem3D::space_get_contacts(RID in_space) const {
#ifdef DEBUG_ENABLED
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, PackedVector3Array());

	return space->get_debug_contacts();
#else
	return PackedVector3Array();
#endif
}

int JoltPhysicsSystem3D::space_get_contact_count(RID in_space) const {
#ifdef DEBUG_ENABLED
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_VALUE_IF_NULL(space, 0);

	return space->get_debug_contact_count();
#else
	return 0;
#endif
}

RID JoltPhysicsSystem3D::area_create() {
	JoltArea3D *area = heap_new(JoltArea3D);
	RID rid = area_owner.make_rid(area);
	area->set_rid(rid);
	return rid;
}

void JoltPhysicsSystem3D::area_set_space(RID in_area, RID in_space) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	JoltSpace3D *space = nullptr;

	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	area->set_space(space);
}

void JoltPhysicsSystem3D::soft_body_apply_point_impulse(RID in_body, int in_point_index, const Vector3 &in_impulse) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_vertex_impulse(in_point_index, in_impulse);
}

void JoltPhysicsSystem3D::soft_body_apply_point_force(RID in_body, int in_point_index, const Vector3 &in_force) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_vertex_force(in_point_index, in_force);
}

void JoltPhysicsSystem3D::soft_body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_central_impulse(in_impulse);
}

void JoltPhysicsSystem3D::soft_body_apply_central_force(RID in_body, const Vector3 &in_force) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->apply_central_force(in_force);
}

RID JoltPhysicsSystem3D::area_get_space(RID in_area) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	const JoltSpace3D *space = area->get_space();

	if (space == nullptr) {
		return RID();
	}

	return space->get_rid();
}

void JoltPhysicsSystem3D::area_add_shape(RID in_area, RID in_shape, const Transform3D &in_transform, bool in_disabled) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	area->add_shape(shape, in_transform, in_disabled);
}

void JoltPhysicsSystem3D::area_set_shape(RID in_area, int in_shape_idx, RID in_shape) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	area->set_shape(in_shape_idx, shape);
}

RID JoltPhysicsSystem3D::area_get_shape(RID in_area, int in_shape_idx) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, RID());

	const JoltShape3D *shape = area->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_rid();
}

void JoltPhysicsSystem3D::area_set_shape_transform(RID in_area, int in_shape_idx, const Transform3D &in_transform) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_shape_transform(in_shape_idx, in_transform);
}

Transform3D JoltPhysicsSystem3D::area_get_shape_transform(RID in_area, int in_shape_idx) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform3D());

	return area->get_shape_transform_scaled(in_shape_idx);
}

int JoltPhysicsSystem3D::area_get_shape_count(RID in_area) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_shape_count();
}

void JoltPhysicsSystem3D::area_remove_shape(RID in_area, int in_shape_idx) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->remove_shape(in_shape_idx);
}

void JoltPhysicsSystem3D::area_clear_shapes(RID in_area) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->clear_shapes();
}

void JoltPhysicsSystem3D::area_set_shape_disabled(RID in_area, int in_shape_idx, bool in_disabled) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_shape_disabled(in_shape_idx, in_disabled);
}

void JoltPhysicsSystem3D::area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) {
	RID area_rid = in_area;

	if (space_owner.owns(area_rid)) {
		const JoltSpace3D *space = space_owner.get_or_null(area_rid);
		area_rid = space->get_default_area()->get_rid();
	}

	JoltArea3D *area = area_owner.get_or_null(area_rid);
	RETURN_IF_NULL(area);

	area->set_instance_id(in_id_arg);
}

ObjectID JoltPhysicsSystem3D::area_get_object_instance_id(RID in_area) const {
	RID area_rid = in_area;

	if (space_owner.owns(area_rid)) {
		const JoltSpace3D *space = space_owner.get_or_null(area_rid);
		area_rid = space->get_default_area()->get_rid();
	}

	JoltArea3D *area = area_owner.get_or_null(area_rid);
	RETURN_VALUE_IF_NULL(area, ObjectID());

	return area->get_instance_id();
}

void JoltPhysicsSystem3D::area_set_param(RID in_area, PS3DE::AreaParameter in_param, const Variant &in_value) {
	RID area_rid = in_area;

	if (space_owner.owns(area_rid)) {
		const JoltSpace3D *space = space_owner.get_or_null(area_rid);
		area_rid = space->get_default_area()->get_rid();
	}

	JoltArea3D *area = area_owner.get_or_null(area_rid);
	RETURN_IF_NULL(area);

	area->set_param(in_param, in_value);
}

Variant JoltPhysicsSystem3D::area_get_param(RID in_area, PS3DE::AreaParameter in_param) const {
	RID area_rid = in_area;

	if (space_owner.owns(area_rid)) {
		const JoltSpace3D *space = space_owner.get_or_null(area_rid);
		area_rid = space->get_default_area()->get_rid();
	}

	JoltArea3D *area = area_owner.get_or_null(area_rid);
	RETURN_VALUE_IF_NULL(area, Variant());

	return area->get_param(in_param);
}

void JoltPhysicsSystem3D::area_set_transform(RID in_area, const Transform3D &in_transform) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	return area->set_transform(in_transform);
}

Transform3D JoltPhysicsSystem3D::area_get_transform(RID in_area) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, Transform3D());

	return area->get_transform_scaled();
}

void JoltPhysicsSystem3D::area_set_collision_mask(RID in_area, uint32_t in_mask_arg) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_mask(in_mask_arg);
}

uint32_t JoltPhysicsSystem3D::area_get_collision_mask(RID in_area) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_mask();
}

void JoltPhysicsSystem3D::area_set_collision_layer(RID in_area, uint32_t in_layer) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_collision_layer(in_layer);
}

uint32_t JoltPhysicsSystem3D::area_get_collision_layer(RID in_area) const {
	const JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_VALUE_IF_NULL(area, 0);

	return area->get_collision_layer();
}

void JoltPhysicsSystem3D::area_set_monitorable(RID in_area, bool in_monitorable) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_monitorable(in_monitorable);
}

void JoltPhysicsSystem3D::area_set_monitor_callback(RID in_area, const Callable &in_callback) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_body_monitor_callback(in_callback);
}

void JoltPhysicsSystem3D::area_set_area_monitor_callback(RID in_area, const Callable &in_callback) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_area_monitor_callback(in_callback);
}

void JoltPhysicsSystem3D::area_set_ray_pickable(RID in_area, bool in_enable) {
	JoltArea3D *area = area_owner.get_or_null(in_area);
	RETURN_IF_NULL(area);

	area->set_pickable(in_enable);
}

RID JoltPhysicsSystem3D::body_create() {
	JoltBody3D *body = heap_new(JoltBody3D);
	RID rid = body_owner.make_rid(body);
	body->set_rid(rid);
	return rid;
}

void JoltPhysicsSystem3D::body_set_space(RID in_body, RID in_space) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	JoltSpace3D *space = nullptr;

	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	body->set_space(space);
}

RID JoltPhysicsSystem3D::body_get_space(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	const JoltSpace3D *space = body->get_space();

	if (space == nullptr) {
		return RID();
	}

	return space->get_rid();
}

void JoltPhysicsSystem3D::body_set_mode(RID in_body, PS3DE::BodyMode in_mode) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_mode(in_mode);
}

PS3DE::BodyMode JoltPhysicsSystem3D::body_get_mode(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, PS3DE::BODY_MODE_STATIC);

	return body->get_mode();
}

void JoltPhysicsSystem3D::body_add_shape(RID in_body, RID in_shape, const Transform3D &in_transform, bool in_disabled) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	body->add_shape(shape, in_transform, in_disabled);
}

void JoltPhysicsSystem3D::body_set_shape(RID in_body, int in_shape_idx, RID in_shape) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	JoltShape3D *shape = shape_owner.get_or_null(in_shape);
	RETURN_IF_NULL(shape);

	body->set_shape(in_shape_idx, shape);
}

RID JoltPhysicsSystem3D::body_get_shape(RID in_body, int in_shape_idx) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	const JoltShape3D *shape = body->get_shape(in_shape_idx);
	RETURN_VALUE_IF_NULL(shape, RID());

	return shape->get_rid();
}

void JoltPhysicsSystem3D::body_set_shape_transform(RID in_body, int in_shape_idx, const Transform3D &in_transform) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_shape_transform(in_shape_idx, in_transform);
}

Transform3D JoltPhysicsSystem3D::body_get_shape_transform(RID in_body, int in_shape_idx) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Transform3D());

	return body->get_shape_transform_scaled(in_shape_idx);
}

int JoltPhysicsSystem3D::body_get_shape_count(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_shape_count();
}

void JoltPhysicsSystem3D::body_remove_shape(RID in_body, int in_shape_idx) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_shape(in_shape_idx);
}

void JoltPhysicsSystem3D::body_clear_shapes(RID in_body) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->clear_shapes();
}

void JoltPhysicsSystem3D::body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_shape_disabled(in_shape_idx, in_disabled);
}

void JoltPhysicsSystem3D::body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) {
	if (JoltBody3D *body = body_owner.get_or_null(in_body)) {
		body->set_instance_id(in_id_arg);
	} else if (JoltSoftBody3D *soft_body = soft_body_owner.get_or_null(in_body)) {
		soft_body->set_instance_id(in_id_arg);
	} else {
		RETURN_AFTER_ERROR();
	}
}

ObjectID JoltPhysicsSystem3D::body_get_object_instance_id(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, ObjectID());

	return body->get_instance_id();
}

void JoltPhysicsSystem3D::body_set_enable_continuous_collision_detection(RID in_body, bool in_enable) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_ccd_enabled(in_enable);
}

bool JoltPhysicsSystem3D::body_is_continuous_collision_detection_enabled(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	return body->is_ccd_enabled();
}

void JoltPhysicsSystem3D::body_set_collision_layer(RID in_body, uint32_t in_layer) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_layer(in_layer);
}

uint32_t JoltPhysicsSystem3D::body_get_collision_layer(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_layer();
}

void JoltPhysicsSystem3D::body_set_collision_mask(RID in_body, uint32_t in_mask_arg) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_mask(in_mask_arg);
}

uint32_t JoltPhysicsSystem3D::body_get_collision_mask(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_mask();
}

void JoltPhysicsSystem3D::body_set_collision_priority(RID in_body, real_t in_priority) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_priority((float)in_priority);
}

real_t JoltPhysicsSystem3D::body_get_collision_priority(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_collision_priority();
}

void JoltPhysicsSystem3D::body_set_user_flags(RID in_body, uint32_t in_flags_arg) {
	PRINT_WARNING("Body user flags are not supported. Any such value will be ignored.");
}

uint32_t JoltPhysicsSystem3D::body_get_user_flags(RID in_body) const {
	return 0;
}

void JoltPhysicsSystem3D::body_set_param(RID in_body, PS3DE::BodyParameter in_param, const Variant &in_value) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_param(in_param, in_value);
}

Variant JoltPhysicsSystem3D::body_get_param(RID in_body, PS3DE::BodyParameter in_param) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Variant());

	return body->get_param(in_param);
}

void JoltPhysicsSystem3D::body_reset_mass_properties(RID in_body) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->reset_mass_properties();
}

void JoltPhysicsSystem3D::body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_value) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_state(in_state_arg, in_value);
}

Variant JoltPhysicsSystem3D::body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Variant());

	return body->get_state(in_state_arg);
}

void JoltPhysicsSystem3D::body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_central_impulse(in_impulse);
}

void JoltPhysicsSystem3D::body_apply_impulse(RID in_body, const Vector3 &in_impulse, const Vector3 &in_position) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_impulse(in_impulse, in_position);
}

void JoltPhysicsSystem3D::body_apply_torque_impulse(RID in_body, const Vector3 &in_impulse) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_torque_impulse(in_impulse);
}

void JoltPhysicsSystem3D::body_apply_central_force(RID in_body, const Vector3 &in_force) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_central_force(in_force);
}

void JoltPhysicsSystem3D::body_apply_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_force(in_force, in_position);
}

void JoltPhysicsSystem3D::body_apply_torque(RID in_body, const Vector3 &in_torque) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->apply_torque(in_torque);
}

void JoltPhysicsSystem3D::body_add_constant_central_force(RID in_body, const Vector3 &in_force) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_central_force(in_force);
}

void JoltPhysicsSystem3D::body_add_constant_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_force(in_force, in_position);
}

void JoltPhysicsSystem3D::body_add_constant_torque(RID in_body, const Vector3 &in_torque) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_constant_torque(in_torque);
}

void JoltPhysicsSystem3D::body_set_constant_force(RID in_body, const Vector3 &in_force) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_force(in_force);
}

Vector3 JoltPhysicsSystem3D::body_get_constant_force(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector3());

	return body->get_constant_force();
}

void JoltPhysicsSystem3D::body_set_constant_torque(RID in_body, const Vector3 &in_torque) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_constant_torque(in_torque);
}

Vector3 JoltPhysicsSystem3D::body_get_constant_torque(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector3());

	return body->get_constant_torque();
}

void JoltPhysicsSystem3D::body_set_axis_velocity(RID in_body, const Vector3 &in_axis_velocity) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_axis_velocity(in_axis_velocity);
}

void JoltPhysicsSystem3D::body_set_axis_lock(RID in_body, PS3DE::BodyAxis in_axis, bool in_lock) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_axis_lock(in_axis, in_lock);
}

bool JoltPhysicsSystem3D::body_is_axis_locked(RID in_body, PS3DE::BodyAxis in_axis) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	return body->is_axis_locked(in_axis);
}

void JoltPhysicsSystem3D::body_add_collision_exception(RID in_body, RID in_excepted_body) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_collision_exception(in_excepted_body);
}

void JoltPhysicsSystem3D::body_remove_collision_exception(RID in_body, RID in_excepted_body) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_collision_exception(in_excepted_body);
}

void JoltPhysicsSystem3D::body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	for (const RID &exception : body->get_collision_exceptions()) {
		in_exceptions->push_back(exception);
	}
}

void JoltPhysicsSystem3D::body_set_max_contacts_reported(RID in_body, int in_amount) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_max_contacts_reported(in_amount);
}

int JoltPhysicsSystem3D::body_get_max_contacts_reported(RID in_body) const {
	const JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_max_contacts_reported();
}

void JoltPhysicsSystem3D::body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) {
	PRINT_WARNING("Per-body contact depth threshold is not supported. Any such value will be ignored.");
}

real_t JoltPhysicsSystem3D::body_get_contacts_reported_depth_threshold(RID in_body) const {
	return 0.0;
}

void JoltPhysicsSystem3D::body_set_omit_force_integration(RID in_body, bool in_enable) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_custom_integrator(in_enable);
}

bool JoltPhysicsSystem3D::body_is_omitting_force_integration(RID in_body) const {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	return body->has_custom_integrator();
}

void JoltPhysicsSystem3D::body_set_state_sync_callback(RID in_body, const Callable &in_callable) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_state_sync_callback(in_callable);
}

void JoltPhysicsSystem3D::body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_userdata) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_custom_integration_callback(in_callable, in_userdata);
}

void JoltPhysicsSystem3D::body_set_ray_pickable(RID in_body, bool in_enable) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_pickable(in_enable);
}

bool JoltPhysicsSystem3D::body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result) {
	JoltBody3D *body = body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	JoltSpace3D *space = body->get_space();
	RETURN_VALUE_IF_NULL(space, false);

	return space->get_direct_state()->body_test_motion(*body, in_parameters, out_result);
}

PhysicsDirectBodyState3D *JoltPhysicsSystem3D::body_get_direct_state(RID in_body) {
	RETURN_VALUE_IF_MSG((on_separate_thread && !doing_sync), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	JoltBody3D *body = body_owner.get_or_null(in_body);
	if (unlikely(body == nullptr || body->get_space() == nullptr)) {
		return nullptr;
	}

	RETURN_VALUE_IF_MSG(body->get_space()->is_stepping(), nullptr, "Body state is inaccessible right now, wait for iteration or physics process notification.");

	return body->get_direct_state();
}

RID JoltPhysicsSystem3D::soft_body_create() {
	JoltSoftBody3D *body = heap_new(JoltSoftBody3D);
	RID rid = soft_body_owner.make_rid(body);
	body->set_rid(rid);
	return rid;
}

void JoltPhysicsSystem3D::soft_body_update_rendering_system(RID in_body, RequiredParam<PhysicsSystem3DRenderingSystemHandler> in_rendering_system_handler) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);
	EXTRACT_PARAM_OR_FAIL(rendering_system_handler, in_rendering_system_handler);

	return body->update_rendering_system(rendering_system_handler);
}

void JoltPhysicsSystem3D::soft_body_set_space(RID in_body, RID in_space) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	JoltSpace3D *space = nullptr;

	if (in_space.is_valid()) {
		space = space_owner.get_or_null(in_space);
		RETURN_IF_NULL(space);
	}

	body->set_space(space);
}

RID JoltPhysicsSystem3D::soft_body_get_space(RID in_body) const {
	const JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, RID());

	const JoltSpace3D *space = body->get_space();

	if (space == nullptr) {
		return RID();
	}

	return space->get_rid();
}

void JoltPhysicsSystem3D::soft_body_set_mesh(RID in_body, RID in_mesh) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_mesh(in_mesh);
}

AABB JoltPhysicsSystem3D::soft_body_get_bounds(RID in_body) const {
	const JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, AABB());

	return body->get_bounds();
}

void JoltPhysicsSystem3D::soft_body_set_collision_layer(RID in_body, uint32_t in_layer) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_layer(in_layer);
}

uint32_t JoltPhysicsSystem3D::soft_body_get_collision_layer(RID in_body) const {
	const JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_layer();
}

void JoltPhysicsSystem3D::soft_body_set_collision_mask(RID in_body, uint32_t in_mask_arg) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_collision_mask(in_mask_arg);
}

uint32_t JoltPhysicsSystem3D::soft_body_get_collision_mask(RID in_body) const {
	const JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_collision_mask();
}

void JoltPhysicsSystem3D::soft_body_add_collision_exception(RID in_body, RID in_excepted_body) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->add_collision_exception(in_excepted_body);
}

void JoltPhysicsSystem3D::soft_body_remove_collision_exception(RID in_body, RID in_excepted_body) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->remove_collision_exception(in_excepted_body);
}

void JoltPhysicsSystem3D::soft_body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) {
	const JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	for (const RID &exception : body->get_collision_exceptions()) {
		in_exceptions->push_back(exception);
	}
}

void JoltPhysicsSystem3D::soft_body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_value) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_state(in_state_arg, in_value);
}

Variant JoltPhysicsSystem3D::soft_body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Variant());

	return body->get_state(in_state_arg);
}

void JoltPhysicsSystem3D::soft_body_set_transform(RID in_body, const Transform3D &in_transform) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_transform(in_transform);
}

void JoltPhysicsSystem3D::soft_body_set_ray_pickable(RID in_body, bool in_enable) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_pickable(in_enable);
}

void JoltPhysicsSystem3D::soft_body_set_simulation_precision(RID in_body, int in_precision) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_simulation_precision(in_precision);
}

int JoltPhysicsSystem3D::soft_body_get_simulation_precision(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0);

	return body->get_simulation_precision();
}

void JoltPhysicsSystem3D::soft_body_set_total_mass(RID in_body, real_t in_total_mass) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_mass((float)in_total_mass);
}

real_t JoltPhysicsSystem3D::soft_body_get_total_mass(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_mass();
}

void JoltPhysicsSystem3D::soft_body_set_linear_stiffness(RID in_body, real_t in_coefficient) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_stiffness_coefficient((float)in_coefficient);
}

real_t JoltPhysicsSystem3D::soft_body_get_linear_stiffness(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_stiffness_coefficient();
}

void JoltPhysicsSystem3D::soft_body_set_shrinking_factor(RID in_body, real_t in_shrinking_factor) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_shrinking_factor((float)in_shrinking_factor);
}

real_t JoltPhysicsSystem3D::soft_body_get_shrinking_factor(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_shrinking_factor();
}

void JoltPhysicsSystem3D::soft_body_set_pressure_coefficient(RID in_body, real_t in_coefficient) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_pressure((float)in_coefficient);
}

real_t JoltPhysicsSystem3D::soft_body_get_pressure_coefficient(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_pressure();
}

void JoltPhysicsSystem3D::soft_body_set_damping_coefficient(RID in_body, real_t in_coefficient) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_linear_damping((float)in_coefficient);
}

real_t JoltPhysicsSystem3D::soft_body_get_damping_coefficient(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_linear_damping();
}

void JoltPhysicsSystem3D::soft_body_set_drag_coefficient(RID in_body, real_t in_coefficient) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	return body->set_drag((float)in_coefficient);
}

real_t JoltPhysicsSystem3D::soft_body_get_drag_coefficient(RID in_body) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, 0.0);

	return (real_t)body->get_drag();
}

void JoltPhysicsSystem3D::soft_body_move_point(RID in_body, int in_point_index, const Vector3 &in_global_position) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->set_vertex_position(in_point_index, in_global_position);
}

Vector3 JoltPhysicsSystem3D::soft_body_get_point_global_position(RID in_body, int in_point_index) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, Vector3());

	return body->get_vertex_position(in_point_index);
}

void JoltPhysicsSystem3D::soft_body_remove_all_pinned_points(RID in_body) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	body->unpin_all_vertices();
}

void JoltPhysicsSystem3D::soft_body_pin_point(RID in_body, int in_point_index, bool in_pin) {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_IF_NULL(body);

	if (in_pin) {
		body->pin_vertex(in_point_index);
	} else {
		body->unpin_vertex(in_point_index);
	}
}

bool JoltPhysicsSystem3D::soft_body_is_point_pinned(RID in_body, int in_point_index) const {
	JoltSoftBody3D *body = soft_body_owner.get_or_null(in_body);
	RETURN_VALUE_IF_NULL(body, false);

	return body->is_vertex_pinned(in_point_index);
}

RID JoltPhysicsSystem3D::joint_create() {
	JoltJoint3D *joint = heap_new(JoltJoint3D);
	RID rid = joint_owner.make_rid(joint);
	joint->set_rid(rid);
	return rid;
}

void JoltPhysicsSystem3D::joint_clear(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	if (joint->get_type() != PS3DE::JOINT_TYPE_MAX) {
		JoltJoint3D *empty_joint = heap_new(JoltJoint3D);
		empty_joint->set_rid(joint->get_rid());

		heap_delete(joint);
		joint = nullptr;

		joint_owner.replace(in_joint, empty_joint);
	}
}

void JoltPhysicsSystem3D::joint_make_pin(RID in_joint, RID in_body_a, const Vector3 &in_local_a, RID in_body_b, const Vector3 &in_local_b) {
	JoltJoint3D *old_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(old_joint);

	JoltBody3D *body_a = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(body_a);

	JoltBody3D *body_b = body_owner.get_or_null(in_body_b);
	RETURN_IF(body_a == body_b);

	JoltJoint3D *new_joint = heap_new(JoltPinJoint3D(*old_joint, body_a, body_b, in_local_a, in_local_b));

	heap_delete(old_joint);
	old_joint = nullptr;

	joint_owner.replace(in_joint, new_joint);
}

void JoltPhysicsSystem3D::pin_joint_set_param(RID in_joint, PS3DE::PinJointParam in_param, real_t in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	JoltPinJoint3D *pin_joint = static_cast<JoltPinJoint3D *>(joint);

	pin_joint->set_param(in_param, (double)in_value);
}

real_t JoltPhysicsSystem3D::pin_joint_get_param(RID in_joint, PS3DE::PinJointParam in_param) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, 0.0);
	const JoltPinJoint3D *pin_joint = static_cast<const JoltPinJoint3D *>(joint);

	return (real_t)pin_joint->get_param(in_param);
}

void JoltPhysicsSystem3D::pin_joint_set_local_a(RID in_joint, const Vector3 &in_local_a) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	JoltPinJoint3D *pin_joint = static_cast<JoltPinJoint3D *>(joint);

	pin_joint->set_local_a(in_local_a);
}

Vector3 JoltPhysicsSystem3D::pin_joint_get_local_a(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Vector3());

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, Vector3());
	const JoltPinJoint3D *pin_joint = static_cast<const JoltPinJoint3D *>(joint);

	return pin_joint->get_local_a();
}

void JoltPhysicsSystem3D::pin_joint_set_local_b(RID in_joint, const Vector3 &in_local_b) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN);
	JoltPinJoint3D *pin_joint = static_cast<JoltPinJoint3D *>(joint);

	pin_joint->set_local_b(in_local_b);
}

Vector3 JoltPhysicsSystem3D::pin_joint_get_local_b(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Vector3());

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, Vector3());
	const JoltPinJoint3D *pin_joint = static_cast<const JoltPinJoint3D *>(joint);

	return pin_joint->get_local_b();
}

void JoltPhysicsSystem3D::joint_make_hinge(RID in_joint, RID in_body_a, const Transform3D &in_hinge_a, RID in_body_b, const Transform3D &in_hinge_b) {
	JoltJoint3D *old_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(old_joint);

	JoltBody3D *body_a = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(body_a);

	JoltBody3D *body_b = body_owner.get_or_null(in_body_b);
	RETURN_IF(body_a == body_b);

	JoltJoint3D *new_joint = heap_new(JoltHingeJoint3D(*old_joint, body_a, body_b, in_hinge_a, in_hinge_b));

	heap_delete(old_joint);
	old_joint = nullptr;

	joint_owner.replace(in_joint, new_joint);
}

void JoltPhysicsSystem3D::joint_make_hinge_simple(RID in_joint, RID in_body_a, const Vector3 &in_pivot_a, const Vector3 &in_axis_a, RID in_body_b, const Vector3 &in_pivot_b, const Vector3 &in_axis_b) {
	RETURN_AFTER_ERROR_MSG("Simple hinge joints are not supported when using Jolt Physics.");
}

void JoltPhysicsSystem3D::hinge_joint_set_param(RID in_joint, PS3DE::HingeJointParam in_param, real_t in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->set_param(in_param, (double)in_value);
}

real_t JoltPhysicsSystem3D::hinge_joint_get_param(RID in_joint, PS3DE::HingeJointParam in_param) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, 0.0);
	const JoltHingeJoint3D *hinge_joint = static_cast<const JoltHingeJoint3D *>(joint);

	return (real_t)hinge_joint->get_param(in_param);
}

void JoltPhysicsSystem3D::hinge_joint_set_flag(RID in_joint, PS3DE::HingeJointFlag p_flag, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->set_flag(p_flag, in_enabled);
}

bool JoltPhysicsSystem3D::hinge_joint_get_flag(RID in_joint, PS3DE::HingeJointFlag p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, false);
	const JoltHingeJoint3D *hinge_joint = static_cast<const JoltHingeJoint3D *>(joint);

	return hinge_joint->get_flag(p_flag);
}

void JoltPhysicsSystem3D::joint_make_slider(RID in_joint, RID in_body_a, const Transform3D &in_local_ref_a, RID in_body_b, const Transform3D &in_local_ref_b) {
	JoltJoint3D *old_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(old_joint);

	JoltBody3D *body_a = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(body_a);

	JoltBody3D *body_b = body_owner.get_or_null(in_body_b);
	RETURN_IF(body_a == body_b);

	JoltJoint3D *new_joint = heap_new(JoltSliderJoint3D(*old_joint, body_a, body_b, in_local_ref_a, in_local_ref_b));

	heap_delete(old_joint);
	old_joint = nullptr;

	joint_owner.replace(in_joint, new_joint);
}

void JoltPhysicsSystem3D::slider_joint_set_param(RID in_joint, PS3DE::SliderJointParam in_param, real_t in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->set_param(in_param, (real_t)in_value);
}

real_t JoltPhysicsSystem3D::slider_joint_get_param(RID in_joint, PS3DE::SliderJointParam in_param) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, 0.0);
	const JoltSliderJoint3D *slider_joint = static_cast<const JoltSliderJoint3D *>(joint);

	return slider_joint->get_param(in_param);
}

void JoltPhysicsSystem3D::joint_make_cone_twist(RID in_joint, RID in_body_a, const Transform3D &in_local_ref_a, RID in_body_b, const Transform3D &in_local_ref_b) {
	JoltJoint3D *old_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(old_joint);

	JoltBody3D *body_a = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(body_a);

	JoltBody3D *body_b = body_owner.get_or_null(in_body_b);
	RETURN_IF(body_a == body_b);

	JoltJoint3D *new_joint = heap_new(JoltConeTwistJoint3D(*old_joint, body_a, body_b, in_local_ref_a, in_local_ref_b));

	heap_delete(old_joint);
	old_joint = nullptr;

	joint_owner.replace(in_joint, new_joint);
}

void JoltPhysicsSystem3D::cone_twist_joint_set_param(RID in_joint, PS3DE::ConeTwistJointParam in_param, real_t in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->set_param(in_param, (double)in_value);
}

real_t JoltPhysicsSystem3D::cone_twist_joint_get_param(RID in_joint, PS3DE::ConeTwistJointParam in_param) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, 0.0);
	const JoltConeTwistJoint3D *cone_twist_joint = static_cast<const JoltConeTwistJoint3D *>(joint);

	return (real_t)cone_twist_joint->get_param(in_param);
}

void JoltPhysicsSystem3D::joint_make_generic_6dof(RID in_joint, RID in_body_a, const Transform3D &in_local_ref_a, RID in_body_b, const Transform3D &in_local_ref_b) {
	JoltJoint3D *old_joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(old_joint);

	JoltBody3D *body_a = body_owner.get_or_null(in_body_a);
	RETURN_IF_NULL(body_a);

	JoltBody3D *body_b = body_owner.get_or_null(in_body_b);
	RETURN_IF(body_a == body_b);

	JoltJoint3D *new_joint = heap_new(JoltGeneric6DOFJoint3D(*old_joint, body_a, body_b, in_local_ref_a, in_local_ref_b));

	heap_delete(old_joint);
	old_joint = nullptr;

	joint_owner.replace(in_joint, new_joint);
}

void JoltPhysicsSystem3D::generic_6dof_joint_set_param(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->set_param(in_axis, in_param, (double)in_value);
}

real_t JoltPhysicsSystem3D::generic_6dof_joint_get_param(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisParam in_param) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, 0.0);
	const JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<const JoltGeneric6DOFJoint3D *>(joint);

	return (real_t)g6dof_joint->get_param(in_axis, in_param);
}

void JoltPhysicsSystem3D::generic_6dof_joint_set_flag(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_enable) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->set_flag(in_axis, p_flag, in_enable);
}

bool JoltPhysicsSystem3D::generic_6dof_joint_get_flag(RID in_joint, Vector3::Axis in_axis, PS3DE::G6DOFJointAxisFlag p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, false);
	const JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<const JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_flag(in_axis, p_flag);
}

void JoltPhysicsSystem3D::generic_6dof_joint_set_angular_target_rotation(RID in_joint, const Quaternion &in_target_rotation) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	g6dof_joint->set_angular_target_rotation(in_target_rotation);
}

Quaternion JoltPhysicsSystem3D::generic_6dof_joint_get_angular_target_rotation(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, Quaternion());

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, Quaternion());
	const JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<const JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_angular_target_rotation();
}

PS3DE::JointType JoltPhysicsSystem3D::joint_get_type(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, PS3DE::JOINT_TYPE_PIN);

	return joint->get_type();
}

void JoltPhysicsSystem3D::joint_set_solver_priority(RID in_joint, int in_priority) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	joint->set_solver_priority(in_priority);
}

int JoltPhysicsSystem3D::joint_get_solver_priority(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);

	return joint->get_solver_priority();
}

void JoltPhysicsSystem3D::joint_disable_collisions_between_bodies(RID in_joint, bool in_disable) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	joint->set_collision_disabled(in_disable);
}

bool JoltPhysicsSystem3D::joint_is_disabled_collisions_between_bodies(RID in_joint) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	return joint->is_collision_disabled();
}

void JoltPhysicsSystem3D::free_rid(RID in_rid) {
	if (JoltShape3D *shape = shape_owner.get_or_null(in_rid)) {
		free_shape(shape);
	} else if (JoltBody3D *body = body_owner.get_or_null(in_rid)) {
		free_body(body);
	} else if (JoltJoint3D *joint = joint_owner.get_or_null(in_rid)) {
		free_joint(joint);
	} else if (JoltArea3D *area = area_owner.get_or_null(in_rid)) {
		free_area(area);
	} else if (JoltSoftBody3D *soft_body = soft_body_owner.get_or_null(in_rid)) {
		free_soft_body(soft_body);
	} else if (JoltSpace3D *space = space_owner.get_or_null(in_rid)) {
		free_space(space);
	} else {
		RETURN_AFTER_ERROR_MSG("Failed to free RID: The specified RID has no owner.");
	}
}

void JoltPhysicsSystem3D::set_active(bool in_active) {
	active = in_active;
}

void JoltPhysicsSystem3D::init() {
	job_system = new JoltJobSystem();
	temp_allocator = new JoltTempAllocator();
}

void JoltPhysicsSystem3D::finish() {
	if (temp_allocator != nullptr) {
		delete temp_allocator;
		temp_allocator = nullptr;
	}

	if (job_system != nullptr) {
		// Finished jobs wait on a list that every job system shares. Drain it, or the next system pops pointers into
		// this one's freed storage.
		job_system->post_step();
		delete job_system;
		job_system = nullptr;
	}
}

void JoltPhysicsSystem3D::step(real_t in_step_arg) {
	if (!active) {
		return;
	}

	for (JoltSpace3D *active_space : active_spaces) {
		job_system->pre_step();

		active_space->step((float)in_step_arg);

		job_system->post_step();
	}
}

void JoltPhysicsSystem3D::sync() {
	doing_sync = true;
}

void JoltPhysicsSystem3D::end_sync() {
	doing_sync = false;
}

void JoltPhysicsSystem3D::flush_queries() {
	if (!active) {
		return;
	}

	flushing_queries = true;

	for (JoltSpace3D *space : active_spaces) {
		space->call_queries();
	}

	flushing_queries = false;

#ifdef DEBUG_ENABLED
	job_system->flush_timings();
#endif
}

bool JoltPhysicsSystem3D::is_flushing_queries() const {
	return flushing_queries;
}

int JoltPhysicsSystem3D::get_process_info(PS3DE::ProcessInfo in_process_info) {
	return 0;
}

void JoltPhysicsSystem3D::free_space(JoltSpace3D *in_space) {
	RETURN_IF_NULL(in_space);

	free_area(in_space->get_default_area());
	space_set_active(in_space->get_rid(), false);
	space_owner.free(in_space->get_rid());
	heap_delete(in_space);
}

void JoltPhysicsSystem3D::free_area(JoltArea3D *in_area) {
	RETURN_IF_NULL(in_area);

	in_area->set_space(nullptr);
	area_owner.free(in_area->get_rid());
	heap_delete(in_area);
}

void JoltPhysicsSystem3D::free_body(JoltBody3D *in_body) {
	RETURN_IF_NULL(in_body);

	in_body->set_space(nullptr);
	body_owner.free(in_body->get_rid());
	heap_delete(in_body);
}

void JoltPhysicsSystem3D::free_soft_body(JoltSoftBody3D *in_body) {
	RETURN_IF_NULL(in_body);

	in_body->set_space(nullptr);
	soft_body_owner.free(in_body->get_rid());
	heap_delete(in_body);
}

void JoltPhysicsSystem3D::free_shape(JoltShape3D *in_shape) {
	RETURN_IF_NULL(in_shape);

	in_shape->remove_self();
	shape_owner.free(in_shape->get_rid());
	heap_delete(in_shape);
}

void JoltPhysicsSystem3D::free_joint(JoltJoint3D *in_joint) {
	RETURN_IF_NULL(in_joint);

	joint_owner.free(in_joint->get_rid());
	heap_delete(in_joint);
}

#ifdef DEBUG_ENABLED

void JoltPhysicsSystem3D::dump_debug_snapshots(const String &in_dir_arg) {
	for (JoltSpace3D *space : active_spaces) {
		space->dump_debug_snapshot(in_dir_arg);
	}
}

void JoltPhysicsSystem3D::space_dump_debug_snapshot(RID in_space, const String &in_dir_arg) {
	JoltSpace3D *space = space_owner.get_or_null(in_space);
	RETURN_IF_NULL(space);

	space->dump_debug_snapshot(in_dir_arg);
}

#endif

bool JoltPhysicsSystem3D::joint_get_enabled(RID in_joint) const {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	return joint->is_enabled();
}

void JoltPhysicsSystem3D::joint_set_enabled(RID in_joint, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	joint->set_enabled(in_enabled);
}

int JoltPhysicsSystem3D::joint_get_solver_velocity_iterations(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);

	return joint->get_solver_velocity_iterations();
}

void JoltPhysicsSystem3D::joint_set_solver_velocity_iterations(RID in_joint, int in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	return joint->set_solver_velocity_iterations(in_value);
}

int JoltPhysicsSystem3D::joint_get_solver_position_iterations(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0);

	return joint->get_solver_position_iterations();
}

void JoltPhysicsSystem3D::joint_set_solver_position_iterations(RID in_joint, int in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	return joint->set_solver_position_iterations(in_value);
}

float JoltPhysicsSystem3D::pin_joint_get_applied_force(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_PIN, 0.0);
	JoltPinJoint3D *pin_joint = static_cast<JoltPinJoint3D *>(joint);

	return pin_joint->get_applied_force();
}

double JoltPhysicsSystem3D::hinge_joint_get_jolt_param(RID in_joint, HingeJointParamJolt in_param) const {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, 0.0);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->get_jolt_param(in_param);
}

void JoltPhysicsSystem3D::hinge_joint_set_jolt_param(RID in_joint, HingeJointParamJolt in_param, double in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->set_jolt_param(in_param, in_value);
}

bool JoltPhysicsSystem3D::hinge_joint_get_jolt_flag(RID in_joint, HingeJointFlagJolt p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, false);
	const JoltHingeJoint3D *hinge_joint = static_cast<const JoltHingeJoint3D *>(joint);

	return hinge_joint->get_jolt_flag(p_flag);
}

void JoltPhysicsSystem3D::hinge_joint_set_jolt_flag(RID in_joint, HingeJointFlagJolt p_flag, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->set_jolt_flag(p_flag, in_enabled);
}

float JoltPhysicsSystem3D::hinge_joint_get_applied_force(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, 0.0f);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->get_applied_force();
}

float JoltPhysicsSystem3D::hinge_joint_get_applied_torque(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_HINGE, 0.0f);
	JoltHingeJoint3D *hinge_joint = static_cast<JoltHingeJoint3D *>(joint);

	return hinge_joint->get_applied_torque();
}

double JoltPhysicsSystem3D::slider_joint_get_jolt_param(RID in_joint, SliderJointParamJolt in_param) const {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, 0.0);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->get_jolt_param(in_param);
}

void JoltPhysicsSystem3D::slider_joint_set_jolt_param(RID in_joint, SliderJointParamJolt in_param, double in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->set_jolt_param(in_param, in_value);
}

bool JoltPhysicsSystem3D::slider_joint_get_jolt_flag(RID in_joint, SliderJointFlagJolt p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, false);
	const JoltSliderJoint3D *slider_joint = static_cast<const JoltSliderJoint3D *>(joint);

	return slider_joint->get_jolt_flag(p_flag);
}

void JoltPhysicsSystem3D::slider_joint_set_jolt_flag(RID in_joint, SliderJointFlagJolt p_flag, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->set_jolt_flag(p_flag, in_enabled);
}

float JoltPhysicsSystem3D::slider_joint_get_applied_force(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, 0.0f);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->get_applied_force();
}

float JoltPhysicsSystem3D::slider_joint_get_applied_torque(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_SLIDER, 0.0f);
	JoltSliderJoint3D *slider_joint = static_cast<JoltSliderJoint3D *>(joint);

	return slider_joint->get_applied_torque();
}

double JoltPhysicsSystem3D::cone_twist_joint_get_jolt_param(RID in_joint, ConeTwistJointParamJolt in_param) const {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, 0.0);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->get_jolt_param(in_param);
}

void JoltPhysicsSystem3D::cone_twist_joint_set_jolt_param(RID in_joint, ConeTwistJointParamJolt in_param, double in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->set_jolt_param(in_param, in_value);
}

bool JoltPhysicsSystem3D::cone_twist_joint_get_jolt_flag(RID in_joint, ConeTwistJointFlagJolt p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, false);
	const JoltConeTwistJoint3D *cone_twist_joint = static_cast<const JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->get_jolt_flag(p_flag);
}

void JoltPhysicsSystem3D::cone_twist_joint_set_jolt_flag(RID in_joint, ConeTwistJointFlagJolt p_flag, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->set_jolt_flag(p_flag, in_enabled);
}

float JoltPhysicsSystem3D::cone_twist_joint_get_applied_force(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, 0.0f);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->get_applied_force();
}

float JoltPhysicsSystem3D::cone_twist_joint_get_applied_torque(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_CONE_TWIST, 0.0f);
	JoltConeTwistJoint3D *cone_twist_joint = static_cast<JoltConeTwistJoint3D *>(joint);

	return cone_twist_joint->get_applied_torque();
}

double JoltPhysicsSystem3D::generic_6dof_joint_get_jolt_param(RID in_joint, Vector3::Axis in_axis, G6DOFJointAxisParamJolt in_param) const {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, 0.0);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_jolt_param(in_axis, in_param);
}

void JoltPhysicsSystem3D::generic_6dof_joint_set_jolt_param(RID in_joint, Vector3::Axis in_axis, G6DOFJointAxisParamJolt in_param, double in_value) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->set_jolt_param(in_axis, in_param, in_value);
}

bool JoltPhysicsSystem3D::generic_6dof_joint_get_jolt_flag(RID in_joint, Vector3::Axis in_axis, G6DOFJointAxisFlagJolt p_flag) const {
	const JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, false);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, false);
	const JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<const JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_jolt_flag(in_axis, p_flag);
}

void JoltPhysicsSystem3D::generic_6dof_joint_set_jolt_flag(RID in_joint, Vector3::Axis in_axis, G6DOFJointAxisFlagJolt p_flag, bool in_enabled) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_IF_NULL(joint);

	RETURN_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->set_jolt_flag(in_axis, p_flag, in_enabled);
}

float JoltPhysicsSystem3D::generic_6dof_joint_get_applied_force(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, 0.0f);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_applied_force();
}

float JoltPhysicsSystem3D::generic_6dof_joint_get_applied_torque(RID in_joint) {
	JoltJoint3D *joint = joint_owner.get_or_null(in_joint);
	RETURN_VALUE_IF_NULL(joint, 0.0f);

	RETURN_VALUE_IF(joint->get_type() != PS3DE::JOINT_TYPE_6DOF, 0.0f);
	JoltGeneric6DOFJoint3D *g6dof_joint = static_cast<JoltGeneric6DOFJoint3D *>(joint);

	return g6dof_joint->get_applied_torque();
}
