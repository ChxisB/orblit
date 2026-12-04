/**************************************************************************/
/*  physics_collide_shape_result_planar.cpp                                   */

#include "physics_collide_shape_result_planar.h"

#include "core/object/class_registry.h"

PhysicsCollideShapeResult2D::PhysicsCollideShapeResult2D(int in_max_collisions) {
	RETURN_IF(in_max_collisions < 0);
	result.resize(2 * in_max_collisions);
}

int PhysicsCollideShapeResult2D::get_max_collisions() const {
	return result.size() / 2;
}

void PhysicsCollideShapeResult2D::set_max_collisions(int in_max_collisions) {
	RETURN_IF(in_max_collisions < 0);
	result.resize(2 * in_max_collisions);
	collision_count = MIN(collision_count, static_cast<int>(result.size() / 2));
}

int PhysicsCollideShapeResult2D::get_collision_count() const {
	return collision_count;
}

Vector2 PhysicsCollideShapeResult2D::get_point_on_queried_shape(int in_collision_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_collision_index, collision_count, Vector2());
	return result[2 * in_collision_index];
}

Vector2 PhysicsCollideShapeResult2D::get_point_on_colliding_shape(int in_collision_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_collision_index, collision_count, Vector2());
	return result[2 * in_collision_index + 1];
}

void PhysicsCollideShapeResult2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_max_collisions"), &PhysicsCollideShapeResult2D::get_max_collisions);
	ClassRegistry::bind_method(D_METHOD("set_max_collisions", "max_collisions"), &PhysicsCollideShapeResult2D::set_max_collisions);
	ClassRegistry::bind_method(D_METHOD("get_collision_count"), &PhysicsCollideShapeResult2D::get_collision_count);
	ClassRegistry::bind_method(D_METHOD("get_point_on_queried_shape", "collision_index"), &PhysicsCollideShapeResult2D::get_point_on_queried_shape);
	ClassRegistry::bind_method(D_METHOD("get_point_on_colliding_shape", "collision_index"), &PhysicsCollideShapeResult2D::get_point_on_colliding_shape);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_collisions"), "set_max_collisions", "get_max_collisions");
}
