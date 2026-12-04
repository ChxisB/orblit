/**************************************************************************/
/*  spring_bone_collision_plane_spatial.cpp                                    */

#include "spring_bone_collision_plane_spatial.h"

Vector3 SpringBoneCollisionPlane3D::_collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const {
	Transform3D tr = get_transform_from_skeleton(in_center);
	Vector3 pos = tr.origin;
	Vector3 normal = tr.basis.get_rotation_quaternion().xform(Vector3::UP);
	Vector3 to_vec = in_current - pos;
	float distance = to_vec.dot(normal) - in_bone_radius;
	if (distance > 0) {
		return in_current;
	}
	return in_current + normal * -distance;
}
