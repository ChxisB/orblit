/**************************************************************************/
/*  jolt_motion_filter_spatial.cpp                                             */

#include "jolt_motion_filter_spatial.h"

#include "../objects/jolt_body_spatial.h"
#include "../objects/jolt_object_spatial.h"
#include "../shapes/jolt_custom_motion_shape.h"
#include "../shapes/jolt_custom_ray_shape.h"
#include "../shapes/jolt_custom_shape_type.h"
#include "jolt_broad_phase_layer.h"
#include "jolt_space_spatial.h"

JoltMotionFilter3D::JoltMotionFilter3D(const JoltBody3D &in_body, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, bool in_collide_separation_ray) :
		body_self(in_body),
		space(*body_self.get_space()),
		excluded_bodies(in_excluded_bodies),
		excluded_objects(in_excluded_objects),
		collide_separation_ray(in_collide_separation_ray) {
}

bool JoltMotionFilter3D::ShouldCollide(JPH::BroadPhaseLayer in_broad_phase_layer) const {
	const JPH::BroadPhaseLayer::Type broad_phase_layer = (JPH::BroadPhaseLayer::Type)in_broad_phase_layer;

	switch (broad_phase_layer) {
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_STATIC:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_STATIC_BIG:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::BODY_DYNAMIC: {
			return true;
		} break;
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::AREA_DETECTABLE:
		case (JPH::BroadPhaseLayer::Type)JoltBroadPhaseLayer::AREA_UNDETECTABLE: {
			return false;
		} break;
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled broad phase layer: '%d'. This should not happen. Please report this.", broad_phase_layer));
		}
	}
}

bool JoltMotionFilter3D::ShouldCollide(JPH::ObjectLayer in_object_layer) const {
	JPH::BroadPhaseLayer object_broad_phase_layer = JoltBroadPhaseLayer::BODY_STATIC;
	uint32_t object_collision_layer = 0;
	uint32_t object_collision_mask = 0;

	space.map_from_object_layer(in_object_layer, object_broad_phase_layer, object_collision_layer, object_collision_mask);

	return (body_self.get_collision_mask() & object_collision_layer) != 0;
}

bool JoltMotionFilter3D::ShouldCollide(const JPH::BodyID &in_jolt_id) const {
	return in_jolt_id != body_self.get_jolt_id();
}

bool JoltMotionFilter3D::ShouldCollideLocked(const JPH::Body &in_jolt_body) const {
	if (in_jolt_body.IsSoftBody()) {
		return false;
	}

	const JoltObject3D *object = reinterpret_cast<const JoltObject3D *>(in_jolt_body.GetUserData());
	if (excluded_objects.has(object->get_instance_id()) || excluded_bodies.has(object->get_rid())) {
		return false;
	}

	return body_self.get_jolt_body()->GetCollisionGroup().CanCollide(in_jolt_body.GetCollisionGroup());
}

bool JoltMotionFilter3D::ShouldCollide(const JPH::Shape *in_jolt_shape, const JPH::SubShapeID &in_jolt_shape_id) const {
	return true;
}

bool JoltMotionFilter3D::ShouldCollide(const JPH::Shape *in_jolt_shape_self, const JPH::SubShapeID &in_jolt_shape_id_self, const JPH::Shape *in_jolt_shape_other, const JPH::SubShapeID &in_jolt_shape_id_other) const {
	if (collide_separation_ray) {
		return true;
	}

	const JoltCustomMotionShape *motion_shape = static_cast<const JoltCustomMotionShape *>(in_jolt_shape_self);
	const JPH::ConvexShape &actual_shape_self = motion_shape->get_inner_shape();
	if (actual_shape_self.GetSubType() == JoltCustomShapeSubType::RAY) {
		// When `slide_on_slope` is enabled the ray shape acts as a regular shape.
		return static_cast<const JoltCustomRayShape &>(actual_shape_self).slide_on_slope;
	}

	return true;
}
