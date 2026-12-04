/**************************************************************************/
/*  physics_intersect_point_result_spatial.cpp                                 */

#include "physics_intersect_point_result_spatial.h"

#include "core/object/class_registry.h"

PhysicsIntersectPointResult3D::PhysicsIntersectPointResult3D(int in_max_intersections) {
	RETURN_IF(in_max_intersections < 0);
	result.resize(in_max_intersections);
}

int PhysicsIntersectPointResult3D::get_max_intersections() const {
	return result.size();
}

void PhysicsIntersectPointResult3D::set_max_intersections(int in_max_intersections) {
	RETURN_IF(in_max_intersections < 0);
	result.resize(in_max_intersections);
	intersection_count = MIN(intersection_count, static_cast<int>(result.size()));
}

int PhysicsIntersectPointResult3D::get_intersection_count() const {
	return intersection_count;
}

RID PhysicsIntersectPointResult3D::get_collider_rid(int in_intersection_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_intersection_index, intersection_count, RID());
	return result[in_intersection_index].rid;
}

ObjectID PhysicsIntersectPointResult3D::get_collider_id(int in_intersection_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_intersection_index, intersection_count, ObjectID());
	return result[in_intersection_index].collider_id;
}

Object *PhysicsIntersectPointResult3D::get_collider(int in_intersection_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_intersection_index, intersection_count, nullptr);
	return result[in_intersection_index].get_collider();
}

int PhysicsIntersectPointResult3D::get_collider_shape(int in_intersection_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_intersection_index, intersection_count, 0);
	return result[in_intersection_index].shape;
}

void PhysicsIntersectPointResult3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_max_intersections"), &PhysicsIntersectPointResult3D::get_max_intersections);
	ClassRegistry::bind_method(D_METHOD("set_max_intersections", "max_intersections"), &PhysicsIntersectPointResult3D::set_max_intersections);
	ClassRegistry::bind_method(D_METHOD("get_intersection_count"), &PhysicsIntersectPointResult3D::get_intersection_count);
	ClassRegistry::bind_method(D_METHOD("get_collider_id", "intersection_index"), &PhysicsIntersectPointResult3D::get_collider_id);
	ClassRegistry::bind_method(D_METHOD("get_collider_rid", "intersection_index"), &PhysicsIntersectPointResult3D::get_collider_rid);
	ClassRegistry::bind_method(D_METHOD("get_collider", "intersection_index"), &PhysicsIntersectPointResult3D::get_collider);
	ClassRegistry::bind_method(D_METHOD("get_collider_shape", "intersection_index"), &PhysicsIntersectPointResult3D::get_collider_shape);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_intersections"), "set_max_intersections", "get_max_intersections");
}
