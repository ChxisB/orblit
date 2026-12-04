/**************************************************************************/
/*  jolt_query_filter_spatial.h                                                */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/rid.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

class JoltPhysicsDirectSpaceState3D;
class JoltSpace3D;

class JoltQueryFilter3D final
		: public JPH::BroadPhaseLayerFilter,
		  public JPH::ObjectLayerFilter,
		  public JPH::BodyFilter {
	const JoltSpace3D &space;
	const HashSet<RID> &excluded;
	uint32_t collision_mask = 0;
	bool collide_with_bodies = false;
	bool collide_with_areas = false;
	bool picking = false;

public:
	JoltQueryFilter3D(const JoltPhysicsDirectSpaceState3D &in_space_state, uint32_t in_collision_mask, bool in_collide_with_bodies, bool in_collide_with_areas, const HashSet<RID> &in_excluded, bool in_picking = false);

	virtual bool ShouldCollide(JPH::BroadPhaseLayer in_broad_phase_layer) const override;
	virtual bool ShouldCollide(JPH::ObjectLayer in_object_layer) const override;
	virtual bool ShouldCollide(const JPH::BodyID &in_body_id) const override;
	virtual bool ShouldCollideLocked(const JPH::Body &in_body) const override;
};
