/**************************************************************************/
/*  jolt_query_filter_spatial.cpp                                              */

#include "jolt_query_filter_spatial.h"

#include "../objects/jolt_object_spatial.h"
#include "jolt_broad_phase_layer.h"
#include "jolt_physics_direct_space_state_spatial.h"
#include "jolt_space_spatial.h"

JoltQueryFilter3D::JoltQueryFilter3D(const JoltPhysicsDirectSpaceState3D &in_space_state, uint32_t in_collision_mask, bool in_collide_with_bodies, bool in_collide_with_areas, const HashSet<RID> &in_excluded, bool in_picking) :
		space(in_space_state.get_space()),
		excluded(in_excluded),
		collision_mask(in_collision_mask),
		collide_with_bodies(in_collide_with_bodies),
		collide_with_areas(in_collide_with_areas),
		picking(in_picking) {
}

bool JoltQueryFilter3D::ShouldCollide(JPH::BroadPhaseLayer in_broad_phase_layer) const {
	const JPH::BroadPhaseLayer::Type broad_phase_layer = (JPH::BroadPhaseLayer::Type)in_broad_phase_layer;

	switch (broad_phase_layer) {
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_STATIC:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_STATIC_BIG:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_DYNAMIC: {
			return collide_with_bodies;
		} break;
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::AREA_DETECTABLE:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::AREA_UNDETECTABLE: {
			return collide_with_areas;
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled broad phase layer: '%d'. This should not happen. Please report this.", broad_phase_layer));
		}
	}
}

bool JoltQueryFilter3D::ShouldCollide(JPH::ObjectLayer in_object_layer) const {
	JPH::BroadPhaseLayer object_broad_phase_layer = JoltBroadPhaseLayer::BODY_STATIC;
	uint32_t object_collision_layer = 0;
	uint32_t object_collision_mask = 0;

	space.map_from_object_layer(in_object_layer, object_broad_phase_layer, object_collision_layer, object_collision_mask);

	return (collision_mask & object_collision_layer) != 0;
}

bool JoltQueryFilter3D::ShouldCollide(const JPH::BodyID &in_body_id) const {
	return true;
}

bool JoltQueryFilter3D::ShouldCollideLocked(const JPH::Body &in_body) const {
	JoltObject3D *object = reinterpret_cast<JoltObject3D *>(in_body.GetUserData());
	return (!picking || object->is_pickable()) && !excluded.has(object->get_rid());
}
