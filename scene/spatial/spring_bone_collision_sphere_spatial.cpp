/**************************************************************************/
/*  spring_bone_collision_sphere_spatial.cpp                                   */

#include "spring_bone_collision_sphere_spatial.h"

#include "core/object/class_registry.h"

void SpringBoneCollisionSphere3D::set_radius(float in_radius) {
	radius = in_radius;
#ifdef TOOLS_ENABLED
	update_gizmos();
#endif // TOOLS_ENABLED
}

float SpringBoneCollisionSphere3D::get_radius() const {
	return radius;
}

void SpringBoneCollisionSphere3D::set_inside(bool in_enabled) {
	inside = in_enabled;
#ifdef TOOLS_ENABLED
	update_gizmos();
#endif // TOOLS_ENABLED
}

bool SpringBoneCollisionSphere3D::is_inside() const {
	return inside;
}

void SpringBoneCollisionSphere3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &SpringBoneCollisionSphere3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &SpringBoneCollisionSphere3D::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_inside", "enabled"), &SpringBoneCollisionSphere3D::set_inside);
	ClassRegistry::bind_method(D_METHOD("is_inside"), &SpringBoneCollisionSphere3D::is_inside);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "inside"), "set_inside", "is_inside");
}

Vector3 SpringBoneCollisionSphere3D::_collide_sphere(const Vector3 &in_origin, float in_radius, bool in_inside, float in_bone_radius, float in_bone_length, const Vector3 &in_current) {
	Vector3 diff = in_current - in_origin;
	float length = diff.length();
	float r = in_inside ? in_radius - in_bone_radius : in_bone_radius + in_radius;
	float distance = in_inside ? r - length : length - r;
	if (distance > 0) {
		return in_current;
	}
	return in_origin + diff.normalized() * r;
}

Vector3 SpringBoneCollisionSphere3D::_collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const {
	return _collide_sphere(get_transform_from_skeleton(in_center).origin, radius, inside, in_bone_radius, in_bone_length, in_current);
}
