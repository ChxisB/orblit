/**************************************************************************/
/*  spring_bone_collision_plane_spatial.h                                      */

#pragma once

#include "scene/spatial/spring_bone_collision_spatial.h"

class SpringBoneCollisionPlane3D : public SpringBoneCollision3D {
	ORBLIT_CLASS(SpringBoneCollisionPlane3D, SpringBoneCollision3D);

protected:
	virtual Vector3 _collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const override;
};
