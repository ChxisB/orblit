/**************************************************************************/
/*  physics_system_spatial_rendering_system_handler.h                          */

#pragma once

#include "core/object/object.h"
#include "core/object/orblit_virtual.gen.h"

struct AABB;
struct Vector3;

class PhysicsSystem3DRenderingSystemHandler : public Object {
	ORBLIT_CLASS(PhysicsSystem3DRenderingSystemHandler, Object)
protected:
	ORBLIT_VIRTUAL2_REQUIRED(_set_vertex, int, const Vector3 &)
	ORBLIT_VIRTUAL2_REQUIRED(_set_normal, int, const Vector3 &)
	ORBLIT_VIRTUAL1_REQUIRED(_set_aabb, const AABB &)

	static void register_members();

public:
	virtual void set_vertex(int in_vertex_id, const Vector3 &in_vertex);
	virtual void set_normal(int in_vertex_id, const Vector3 &in_normal);
	virtual void set_aabb(const AABB &in_aabb_arg);

	virtual ~PhysicsSystem3DRenderingSystemHandler() {}
};
