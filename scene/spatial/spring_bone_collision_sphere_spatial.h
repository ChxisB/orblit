/**************************************************************************/
/*  spring_bone_collision_sphere_spatial.h                                     */

#pragma once

#include "scene/spatial/spring_bone_collision_spatial.h"

class SpringBoneCollisionCapsule3D;

class SpringBoneCollisionSphere3D : public SpringBoneCollision3D {
	ORBLIT_CLASS(SpringBoneCollisionSphere3D, SpringBoneCollision3D);

	friend class SpringBoneCollisionCapsule3D;

	float radius = 0.1;
	bool inside = false;

protected:
	static void register_members();

	static Vector3 _collide_sphere(const Vector3 &in_origin, float in_radius, bool in_inside, float in_bone_radius, float in_bone_length, const Vector3 &in_current);
	virtual Vector3 _collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const override;

public:
	void set_radius(float in_radius);
	float get_radius() const;
	void set_inside(bool in_enabled);
	bool is_inside() const;
};
