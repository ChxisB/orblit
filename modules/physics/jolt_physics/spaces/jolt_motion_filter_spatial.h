/**************************************************************************/
/*  jolt_motion_filter_spatial.h                                               */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/rid.h"
#include "core/object/object_id.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

class JoltBody3D;
class JoltPhysicsSystem3D;
class JoltSpace3D;

class JoltMotionFilter3D final
		: public JPH::BroadPhaseLayerFilter,
		  public JPH::ObjectLayerFilter,
		  public JPH::BodyFilter,
		  public JPH::ShapeFilter {
	const JoltBody3D &body_self;
	const JoltSpace3D &space;
	const HashSet<RID> &excluded_bodies;
	const HashSet<ObjectID> &excluded_objects;
	bool collide_separation_ray = false;

public:
	explicit JoltMotionFilter3D(const JoltBody3D &in_body, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, bool in_collide_separation_ray = true);

	virtual bool ShouldCollide(JPH::BroadPhaseLayer in_broad_phase_layer) const override;
	virtual bool ShouldCollide(JPH::ObjectLayer in_object_layer) const override;
	virtual bool ShouldCollide(const JPH::BodyID &in_jolt_id) const override;
	virtual bool ShouldCollideLocked(const JPH::Body &in_jolt_body) const override;
	virtual bool ShouldCollide(const JPH::Shape *in_jolt_shape, const JPH::SubShapeID &in_jolt_shape_id) const override;
	virtual bool ShouldCollide(const JPH::Shape *in_jolt_shape_self, const JPH::SubShapeID &in_jolt_shape_id_self, const JPH::Shape *in_jolt_shape_other, const JPH::SubShapeID &in_jolt_shape_id_other) const override;
};
