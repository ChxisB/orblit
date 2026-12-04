/**************************************************************************/
/*  jolt_physics_direct_space_state_spatial.cpp                                */

#include "jolt_physics_direct_space_state_spatial.h"

#include "../jolt_physics_system_spatial.h"
#include "../jolt_project_settings.h"
#include "../misc/jolt_math_funcs.h"
#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_area_spatial.h"
#include "../objects/jolt_body_spatial.h"
#include "../objects/jolt_object_spatial.h"
#include "../shapes/jolt_custom_instance_overrides_shape.h"
#include "../shapes/jolt_custom_motion_shape.h"
#include "../shapes/jolt_shape_spatial.h"
#include "jolt_motion_filter_spatial.h"
#include "jolt_query_collectors.h"
#include "jolt_query_filter_spatial.h"
#include "jolt_space_spatial.h"

#include <Jolt/Geometry/GJKClosestPoint.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseQuery.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/PhysicsSystem.h>

bool JoltPhysicsDirectSpaceState3D::_cast_motion_impl(const JPH::Shape &in_jolt_shape, const Transform3D &in_transform_com, const Vector3 &in_scale, const Vector3 &in_motion, bool in_use_edge_removal, bool in_ignore_overlaps, const JPH::CollideShapeSettings &in_settings, const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter, const JPH::ObjectLayerFilter &in_object_layer_filter, const JPH::BodyFilter &in_body_filter, const JPH::ShapeFilter &in_shape_filter, real_t &out_closest_safe, real_t &out_closest_unsafe) const {
	out_closest_safe = 1.0f;
	out_closest_unsafe = 1.0f;

	RETURN_VALUE_IF_MSG(in_jolt_shape.GetType() != JPH::EShapeType::Convex, false, "Shape-casting with non-convex shapes is not supported.");

	const float motion_length = (float)in_motion.length();

	if (in_ignore_overlaps && motion_length == 0.0f) {
		return false;
	}

	const JPH::RMat44 transform_com = to_jolt_r(in_transform_com);
	const JPH::Vec3 scale = to_jolt(in_scale);
	const JPH::Vec3 motion = to_jolt(in_motion);
	const JPH::Vec3 motion_local = transform_com.Multiply3x3Transposed(motion);

	JPH::AABox aabb = in_jolt_shape.GetWorldSpaceBounds(transform_com, scale);
	JPH::AABox aabb_translated = aabb;
	aabb_translated.Translate(motion);
	aabb.Encapsulate(aabb_translated);

	JoltQueryCollectorAnyMulti<JPH::CollideShapeBodyCollector, 1024> aabb_collector;
	space->get_broad_phase_query().CollideAABox(aabb, aabb_collector, in_broad_phase_layer_filter, in_object_layer_filter);

	if (!aabb_collector.had_hit()) {
		return false;
	}

	const JPH::RVec3 base_offset = transform_com.GetTranslation();

	JoltCustomMotionShape motion_shape(static_cast<const JPH::ConvexShape &>(in_jolt_shape));

	auto collides = [&](const JPH::Body &in_other_body, float in_fraction) {
		motion_shape.set_motion(motion_local * in_fraction);

		const JPH::TransformedShape other_shape = in_other_body.GetTransformedShape();

		JoltQueryCollectorAny<JPH::CollideShapeCollector> collector;

		if (in_use_edge_removal) {
			JPH::CollideShapeSettings eier_settings = in_settings;
			eier_settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
			eier_settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;

			JPH::InternalEdgeRemovingCollector eier_collector(collector, JPH::cDefaultInternalEdgeRemovalVertexToleranceSq);
			other_shape.CollideShape(&motion_shape, scale, transform_com, eier_settings, base_offset, eier_collector, in_shape_filter);
			eier_collector.Flush();
		} else {
			other_shape.CollideShape(&motion_shape, scale, transform_com, in_settings, base_offset, collector, in_shape_filter);
		}

		return collector.had_hit();
	};

	// Figure out the number of steps we need in our binary search in order to achieve millimeter precision, within reason.
	const int step_count = CLAMP(int(std::log(1000.0f * motion_length) / (float)Math::LN2), 4, 16);

	bool collided = false;

	for (int i = 0; i < aabb_collector.get_hit_count(); ++i) {
		const JPH::BodyID other_jolt_id = aabb_collector.get_hit(i);
		if (!in_body_filter.ShouldCollide(other_jolt_id)) {
			continue;
		}

		const JPH::Body *other_jolt_body = space->try_get_jolt_body(other_jolt_id);
		if (!in_body_filter.ShouldCollideLocked(*other_jolt_body)) {
			continue;
		}

		if (!collides(*other_jolt_body, 1.0f)) {
			continue;
		}

		if (in_ignore_overlaps && collides(*other_jolt_body, 0.0f)) {
			continue;
		}

		float lo = 0.0f;
		float hi = 1.0f;
		float coeff = 0.5f;

		for (int j = 0; j < step_count; ++j) {
			const float fraction = lo + (hi - lo) * coeff;

			if (collides(*other_jolt_body, fraction)) {
				collided = true;

				hi = fraction;

				if (j == 0 || lo > 0.0f) {
					coeff = 0.5f;
				} else {
					coeff = 0.25f;
				}
			} else {
				lo = fraction;

				if (j == 0 || hi < 1.0f) {
					coeff = 0.5f;
				} else {
					coeff = 0.75f;
				}
			}
		}

		if (lo < out_closest_safe) {
			out_closest_safe = lo;
			out_closest_unsafe = hi;
		}
	}

	return collided;
}

bool JoltPhysicsDirectSpaceState3D::_body_motion_recover(const JoltBody3D &in_body, const Transform3D &in_transform, float in_margin, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, Vector3 &out_recovery) const {
	const JPH::Shape *jolt_shape = in_body.get_jolt_shape();

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	Transform3D transform_com = in_transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mMaxSeparationDistance = in_margin;

	const Vector3 &base_offset = transform_com.origin;

	const JoltMotionFilter3D motion_filter(in_body, in_excluded_bodies, in_excluded_objects);
	JoltQueryCollectorAnyMulti<JPH::CollideShapeCollector, 32> collector;

	bool recovered = false;

	for (int i = 0; i < JoltProjectSettings::motion_query_recovery_iterations; ++i) {
		collector.reset();

		_collide_shape_motion(jolt_shape, JPH::Vec3::sOne(), to_jolt_r(transform_com), settings, to_jolt_r(base_offset), collector, motion_filter, motion_filter, motion_filter, motion_filter);

		if (!collector.had_hit()) {
			break;
		}

		const int hit_count = collector.get_hit_count();

		float combined_priority = 0.0;

		for (int j = 0; j < hit_count; j++) {
			const JPH::CollideShapeResult &hit = collector.get_hit(j);
			const JoltBody3D *other_body = space->try_get_body(hit.mBodyID2);
			CONTINUE_IF(other_body == nullptr);

			combined_priority += other_body->get_collision_priority();
		}

		const float average_priority = MAX(combined_priority / (float)hit_count, (float)CMP_EPSILON);

		recovered = true;

		Vector3 recovery;

		for (int j = 0; j < hit_count; ++j) {
			const JPH::CollideShapeResult &hit = collector.get_hit(j);

			const Vector3 penetration_axis = to_orblit(hit.mPenetrationAxis.Normalized());
			const Vector3 margin_offset = penetration_axis * in_margin;

			const Vector3 point_on_1 = base_offset + to_orblit(hit.mContactPointOn1) + margin_offset;
			const Vector3 point_on_2 = base_offset + to_orblit(hit.mContactPointOn2);

			const real_t distance_to_1 = penetration_axis.dot(point_on_1 + recovery);
			const real_t distance_to_2 = penetration_axis.dot(point_on_2);

			const float penetration_depth = float(distance_to_1 - distance_to_2);

			if (penetration_depth <= 0.0f) {
				continue;
			}

			const JoltBody3D *other_body = space->try_get_body(hit.mBodyID2);
			CONTINUE_IF(other_body == nullptr);

			const float recovery_distance = penetration_depth * JoltProjectSettings::motion_query_recovery_amount;
			const float other_priority = other_body->get_collision_priority();
			const float other_priority_normalized = other_priority / average_priority;
			const float scaled_recovery_distance = recovery_distance * other_priority_normalized;

			recovery -= penetration_axis * scaled_recovery_distance;
		}

		if (recovery == Vector3()) {
			break;
		}

		out_recovery += recovery;
		transform_com.origin += recovery;
	}

	return recovered;
}

bool JoltPhysicsDirectSpaceState3D::_body_motion_cast(const JoltBody3D &in_body, const Transform3D &in_transform, const Vector3 &in_scale, const Vector3 &in_motion, bool in_collide_separation_ray, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, real_t &out_safe_fraction, real_t &out_unsafe_fraction) const {
	const Transform3D body_transform = in_transform.scaled_local(in_scale);

	const JPH::CollideShapeSettings settings;
	const JoltMotionFilter3D motion_filter(in_body, in_excluded_bodies, in_excluded_objects, in_collide_separation_ray);

	bool collided = false;

	for (int i = 0; i < in_body.get_shape_count(); ++i) {
		if (in_body.is_shape_disabled(i)) {
			continue;
		}

		JoltShape3D *shape = in_body.get_shape(i);

		if (!shape->is_convex()) {
			continue;
		}

		const JPH::ShapeRefC jolt_shape = shape->try_build();
		if (unlikely(jolt_shape == nullptr)) {
			return false;
		}

		const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
		const Transform3D transform_local = in_body.get_shape_transform_scaled(i);
		const Transform3D transform_com_local = transform_local.translated_local(com_scaled);
		Transform3D transform_com = body_transform * transform_com_local;

		Vector3 scale;
		JoltMath::decompose(transform_com, scale);
		JOLT_ENSURE_SCALE_VALID(jolt_shape, scale, "body_test_motion was passed an invalid transform along with body '%s'. This results in invalid scaling for shape at index %d.");

		real_t shape_safe_fraction = 1.0;
		real_t shape_unsafe_fraction = 1.0;

		collided |= _cast_motion_impl(*jolt_shape, transform_com, scale, in_motion, JoltProjectSettings::use_enhanced_internal_edge_removal_for_motion_queries, false, settings, motion_filter, motion_filter, motion_filter, motion_filter, shape_safe_fraction, shape_unsafe_fraction);

		out_safe_fraction = MIN(out_safe_fraction, shape_safe_fraction);
		out_unsafe_fraction = MIN(out_unsafe_fraction, shape_unsafe_fraction);
	}

	return collided;
}

bool JoltPhysicsDirectSpaceState3D::_body_motion_collide(const JoltBody3D &in_body, const Transform3D &in_transform, const Vector3 &in_motion, float in_margin, int in_max_collisions, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, PS3DT::MotionResult *in_result) const {
	if (in_max_collisions == 0) {
		return false;
	}

	const JPH::Shape *jolt_shape = in_body.get_jolt_shape();

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	const Transform3D transform_com = in_transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;
	settings.mMaxSeparationDistance = in_margin;

	const Vector3 &base_offset = transform_com.origin;

	const JoltMotionFilter3D motion_filter(in_body, in_excluded_bodies, in_excluded_objects);
	JoltQueryCollectorMotion<JPH::CollideShapeCollector, 32> collector(in_motion, in_margin, in_max_collisions);
	_collide_shape_motion(jolt_shape, JPH::Vec3::sOne(), to_jolt_r(transform_com), settings, to_jolt_r(base_offset), collector, motion_filter, motion_filter, motion_filter, motion_filter);

	if (!collector.had_hit() || in_result == nullptr) {
		return collector.had_hit();
	}

	int count = 0;

	for (int i = 0; i < collector.get_hit_count(); ++i) {
		const JPH::CollideShapeResult &hit = collector.get_hit(i);

		const Vector3 normal = to_orblit(-hit.mPenetrationAxis.Normalized());
		const float penetration_depth = hit.mPenetrationDepth + in_margin;

		JPH::ContactPoints contact_points1;
		JPH::ContactPoints contact_points2;

		if (in_max_collisions > 1) {
			_generate_manifold(hit, contact_points1, contact_points2 JPH_IF_DEBUG_RENDERER(, to_jolt_r(base_offset)));
		} else {
			contact_points2.push_back(hit.mContactPointOn2);
		}

		const JoltShapedObject3D *collider = space->try_get_shaped(hit.mBodyID2);
		RETURN_VALUE_IF_NULL(collider, false);

		const int local_shape = in_body.find_shape_index(hit.mSubShapeID1);
		RETURN_VALUE_IF(local_shape == -1, false);

		const int collider_shape = collider->find_shape_index(hit.mSubShapeID2);
		RETURN_VALUE_IF(collider_shape == -1, false);

		for (JPH::Vec3 contact_point : contact_points2) {
			const Vector3 position = base_offset + to_orblit(contact_point);

			PS3DT::MotionCollision &collision = in_result->collisions[count++];

			collision.position = position;
			collision.normal = normal;
			collision.collider_velocity = collider->get_velocity_at_position(position);
			collision.collider_angular_velocity = collider->get_angular_velocity();
			collision.depth = penetration_depth;
			collision.local_shape = local_shape;
			collision.collider_id = collider->get_instance_id();
			collision.collider = collider->get_rid();
			collision.collider_shape = collider_shape;

			if (count == in_max_collisions) {
				break;
			}
		}

		if (count == in_max_collisions) {
			break;
		}
	}

	in_result->collision_count = count;

	return count > 0;
}

int JoltPhysicsDirectSpaceState3D::_try_get_face_index(const JPH::Body &in_body, const JPH::SubShapeID &in_sub_shape_id) {
	if (!JoltProjectSettings::enable_ray_cast_face_index) {
		return -1;
	}

	const JPH::Shape *root_shape = in_body.GetShape();
	JPH::SubShapeID sub_shape_id_remainder;
	const JPH::Shape *leaf_shape = root_shape->GetLeafShape(in_sub_shape_id, sub_shape_id_remainder);

	if (leaf_shape->GetType() != JPH::EShapeType::Mesh) {
		return -1;
	}

	const JPH::MeshShape *mesh_shape = static_cast<const JPH::MeshShape *>(leaf_shape);
	return (int)mesh_shape->GetTriangleUserData(sub_shape_id_remainder);
}

void JoltPhysicsDirectSpaceState3D::_generate_manifold(const JPH::CollideShapeResult &in_hit, JPH::ContactPoints &out_contact_points1, JPH::ContactPoints &out_contact_points2 JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg in_center_of_mass)) const {
	const JPH::PhysicsSystem &physics_system = space->get_physics_system();
	const JPH::PhysicsSettings &physics_settings = physics_system.GetPhysicsSettings();
	const JPH::Vec3 penetration_axis = in_hit.mPenetrationAxis.Normalized();

	JPH::ManifoldBetweenTwoFaces(in_hit.mContactPointOn1, in_hit.mContactPointOn2, penetration_axis, physics_settings.mManifoldTolerance, in_hit.mShape1Face, in_hit.mShape2Face, out_contact_points1, out_contact_points2 JPH_IF_DEBUG_RENDERER(, in_center_of_mass));

	if (out_contact_points1.size() > 4) {
		JPH::PruneContactPoints(penetration_axis, out_contact_points1, out_contact_points2 JPH_IF_DEBUG_RENDERER(, in_center_of_mass));
	}
}

void JoltPhysicsDirectSpaceState3D::_collide_shape_queries(
		const JPH::Shape *in_shape,
		JPH::Vec3Arg in_scale,
		JPH::RMat44Arg in_transform_com,
		const JPH::CollideShapeSettings &in_settings,
		JPH::RVec3Arg in_base_offset,
		JPH::CollideShapeCollector &in_collector,
		const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter,
		const JPH::ObjectLayerFilter &in_object_layer_filter,
		const JPH::BodyFilter &in_body_filter,
		const JPH::ShapeFilter &in_shape_filter) const {
	if (JoltProjectSettings::use_enhanced_internal_edge_removal_for_queries) {
		space->get_narrow_phase_query().CollideShapeWithInternalEdgeRemoval(in_shape, in_scale, in_transform_com, in_settings, in_base_offset, in_collector, in_broad_phase_layer_filter, in_object_layer_filter, in_body_filter, in_shape_filter);
	} else {
		space->get_narrow_phase_query().CollideShape(in_shape, in_scale, in_transform_com, in_settings, in_base_offset, in_collector, in_broad_phase_layer_filter, in_object_layer_filter, in_body_filter, in_shape_filter);
	}
}

void JoltPhysicsDirectSpaceState3D::_collide_shape_motion(
		const JPH::Shape *in_shape,
		JPH::Vec3Arg in_scale,
		JPH::RMat44Arg in_transform_com,
		const JPH::CollideShapeSettings &in_settings,
		JPH::RVec3Arg in_base_offset,
		JPH::CollideShapeCollector &in_collector,
		const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter,
		const JPH::ObjectLayerFilter &in_object_layer_filter,
		const JPH::BodyFilter &in_body_filter,
		const JPH::ShapeFilter &in_shape_filter) const {
	if (JoltProjectSettings::use_enhanced_internal_edge_removal_for_motion_queries) {
		space->get_narrow_phase_query().CollideShapeWithInternalEdgeRemoval(in_shape, in_scale, in_transform_com, in_settings, in_base_offset, in_collector, in_broad_phase_layer_filter, in_object_layer_filter, in_body_filter, in_shape_filter);
	} else {
		space->get_narrow_phase_query().CollideShape(in_shape, in_scale, in_transform_com, in_settings, in_base_offset, in_collector, in_broad_phase_layer_filter, in_object_layer_filter, in_body_filter, in_shape_filter);
	}
}

JoltPhysicsDirectSpaceState3D::JoltPhysicsDirectSpaceState3D(JoltSpace3D *in_space) :
		space(in_space) {
}

bool JoltPhysicsDirectSpaceState3D::intersect_ray(const PS3DT::RayParameters &in_parameters, PS3DT::RayResult &out_result) {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "intersect_ray must not be called while the physics space is being stepped.");

	space->flush_pending_objects();

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude, in_parameters.pick_ray);

	const JPH::RVec3 from = to_jolt_r(in_parameters.from);
	const JPH::RVec3 to = to_jolt_r(in_parameters.to);
	const JPH::Vec3 vector = JPH::Vec3(to - from);
	const JPH::RRayCast ray(from, vector);

	const JPH::EBackFaceMode back_face_mode = in_parameters.hit_back_faces ? JPH::EBackFaceMode::CollideWithBackFaces : JPH::EBackFaceMode::IgnoreBackFaces;

	JPH::RayCastSettings settings;
	settings.mTreatConvexAsSolid = in_parameters.hit_from_inside;
	settings.mBackFaceModeTriangles = back_face_mode;

	JoltQueryCollectorClosest<JPH::CastRayCollector> collector;
	space->get_narrow_phase_query().CastRay(ray, settings, collector, query_filter, query_filter, query_filter);

	if (!collector.had_hit()) {
		return false;
	}

	const JPH::RayCastResult &hit = collector.get_hit();

	const JPH::BodyID &body_id = hit.mBodyID;
	const JPH::SubShapeID &sub_shape_id = hit.mSubShapeID2;

	const JoltObject3D *object = space->try_get_object(body_id);
	RETURN_VALUE_IF_NULL(object, false);

	const JPH::RVec3 position = ray.GetPointOnRay(hit.mFraction);

	JPH::Vec3 normal = JPH::Vec3::sZero();

	if (!in_parameters.hit_from_inside || hit.mFraction > 0.0f) {
		normal = object->get_jolt_body()->GetWorldSpaceSurfaceNormal(sub_shape_id, position);

		// If we got a back-face normal we need to flip it.
		if (normal.Dot(vector) > 0) {
			normal = -normal;
		}
	}

	out_result.position = to_orblit(position);
	out_result.normal = to_orblit(normal);
	out_result.rid = object->get_rid();
	out_result.collider_id = object->get_instance_id();
	out_result.shape = 0;

	if (const JoltShapedObject3D *shaped_object = object->as_shaped()) {
		const int shape_index = shaped_object->find_shape_index(sub_shape_id);
		RETURN_VALUE_IF(shape_index == -1, false);
		out_result.shape = shape_index;
		out_result.face_index = _try_get_face_index(*object->get_jolt_body(), sub_shape_id);
	}

	return true;
}

int JoltPhysicsDirectSpaceState3D::intersect_point(const PS3DT::PointParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "intersect_point must not be called while the physics space is being stepped.");

	if (in_result_max == 0) {
		return 0;
	}

	space->flush_pending_objects();

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude);
	JoltQueryCollectorAnyMulti<JPH::CollidePointCollector, 32> collector(in_result_max);
	space->get_narrow_phase_query().CollidePoint(to_jolt_r(in_parameters.position), collector, query_filter, query_filter, query_filter);

	const int hit_count = collector.get_hit_count();

	for (int i = 0; i < hit_count; ++i) {
		const JPH::CollidePointResult &hit = collector.get_hit(i);
		const JoltObject3D *object = space->try_get_object(hit.mBodyID);
		RETURN_VALUE_IF_NULL(object, 0);

		PS3DT::ShapeResult &result = *out_results++;

		result.shape = 0;

		if (const JoltShapedObject3D *shaped_object = object->as_shaped()) {
			const int shape_index = shaped_object->find_shape_index(hit.mSubShapeID2);
			RETURN_VALUE_IF(shape_index == -1, 0);
			result.shape = shape_index;
		}

		result.rid = object->get_rid();
		result.collider_id = object->get_instance_id();
	}

	return hit_count;
}

int JoltPhysicsDirectSpaceState3D::intersect_shape(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "intersect_shape must not be called while the physics space is being stepped.");

	if (in_result_max == 0) {
		return 0;
	}

	space->flush_pending_objects();

	JoltShape3D *shape = JoltPhysicsSystem3D::get_singleton()->get_shape(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, 0);

	const JPH::ShapeRefC jolt_shape = shape->try_build();
	RETURN_VALUE_IF_NULL(jolt_shape, 0);

	Transform3D transform = in_parameters.transform;
	JOLT_ENSURE_SCALE_NOT_ZERO(transform, "intersect_shape was passed an invalid transform.");

	Vector3 scale;
	JoltMath::decompose(transform, scale);
	JOLT_ENSURE_SCALE_VALID(jolt_shape, scale, "intersect_shape was passed an invalid transform.");

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	const Transform3D transform_com = transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mMaxSeparationDistance = (float)in_parameters.margin;

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude);

	// Calculate bounds for query shape and expand by max separation distance
	JPH::RMat44 jolt_transform_com = to_jolt_r(transform_com);
	JPH::Vec3 jolt_scale = to_jolt(scale);
	JPH::AABox jolt_bounds = jolt_shape->GetWorldSpaceBounds(jolt_transform_com, jolt_scale);
	jolt_bounds.ExpandBy(JPH::Vec3::sReplicate(settings.mMaxSeparationDistance));

	// Collect all transformed shapes that intersect with the bounding box of the query shape
	JoltQueryCollectorAll<JPH::TransformedShapeCollector, 32> ts_collector;
	space->get_narrow_phase_query().CollectTransformedShapes(jolt_bounds, ts_collector, query_filter, query_filter, query_filter);

	// Loop over all collected transformed shapes
	int hit_count = 0;
	for (int ts = 0, nts = ts_collector.get_hit_count(); ts < nts; ts++) {
		const JPH::TransformedShape &transformed_shape = ts_collector.get_hit(ts);

		JoltQueryCollectorAny<JPH::CollideShapeCollector> leaf_collector;
		transformed_shape.CollideShape(jolt_shape, jolt_scale, jolt_transform_com, settings, jolt_transform_com.GetTranslation(), leaf_collector);

		if (leaf_collector.had_hit()) {
			const JPH::CollideShapeResult &hit = leaf_collector.get_hit();

			const JoltObject3D *object = space->try_get_object(transformed_shape.mBodyID);
			RETURN_VALUE_IF_NULL(object, 0);

			PS3DT::ShapeResult &result = *out_results++;

			result.shape = 0;

			if (const JoltShapedObject3D *shaped_object = object->as_shaped()) {
				const int shape_index = shaped_object->find_shape_index(hit.mSubShapeID2);
				RETURN_VALUE_IF(shape_index == -1, 0);
				result.shape = shape_index;
			}

			result.rid = object->get_rid();
			result.collider_id = object->get_instance_id();

			hit_count++;
			if (hit_count >= in_result_max) {
				// Early out if we reach the maximum number of results
				return hit_count;
			}
		}
	}
	return hit_count;
}

bool JoltPhysicsDirectSpaceState3D::cast_motion(const PS3DT::ShapeParameters &in_parameters, real_t &out_closest_safe, real_t &out_closest_unsafe, PS3DT::ShapeRestInfo *out_info_arg) {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "cast_motion must not be called while the physics space is being stepped.");
	RETURN_VALUE_IF_MSG(out_info_arg != nullptr, false, "Providing rest info as part of cast_motion is not supported when using Jolt Physics.");

	space->flush_pending_objects();

	JoltShape3D *shape = JoltPhysicsSystem3D::get_singleton()->get_shape(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const JPH::ShapeRefC jolt_shape = shape->try_build();
	RETURN_VALUE_IF_NULL(jolt_shape, false);

	Transform3D transform = in_parameters.transform;
	JOLT_ENSURE_SCALE_NOT_ZERO(transform, "cast_motion (maybe from ShapeCast3D?) was passed an invalid transform.");

	Vector3 scale;
	JoltMath::decompose(transform, scale);
	JOLT_ENSURE_SCALE_VALID(jolt_shape, scale, "cast_motion (maybe from ShapeCast3D?) was passed an invalid transform.");

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	Transform3D transform_com = transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mMaxSeparationDistance = (float)in_parameters.margin;

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude);
	_cast_motion_impl(*jolt_shape, transform_com, scale, in_parameters.motion, JoltProjectSettings::use_enhanced_internal_edge_removal_for_queries, true, settings, query_filter, query_filter, query_filter, JPH::ShapeFilter(), out_closest_safe, out_closest_unsafe);

	return true;
}

bool JoltPhysicsDirectSpaceState3D::collide_shape(const PS3DT::ShapeParameters &in_parameters, Vector3 *out_results, int in_result_max, int &out_result_count) {
	out_result_count = 0;

	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "collide_shape must not be called while the physics space is being stepped.");

	if (in_result_max == 0) {
		return false;
	}

	space->flush_pending_objects();

	JoltShape3D *shape = JoltPhysicsSystem3D::get_singleton()->get_shape(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const JPH::ShapeRefC jolt_shape = shape->try_build();
	RETURN_VALUE_IF_NULL(jolt_shape, false);

	Transform3D transform = in_parameters.transform;
	JOLT_ENSURE_SCALE_NOT_ZERO(transform, "collide_shape was passed an invalid transform.");

	Vector3 scale;
	JoltMath::decompose(transform, scale);
	JOLT_ENSURE_SCALE_VALID(jolt_shape, scale, "collide_shape was passed an invalid transform.");

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	const Transform3D transform_com = transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;
	settings.mMaxSeparationDistance = (float)in_parameters.margin;

	const Vector3 &base_offset = transform_com.origin;

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude);
	JoltQueryCollectorAnyMulti<JPH::CollideShapeCollector, 32> collector(in_result_max);
	_collide_shape_queries(jolt_shape, to_jolt(scale), to_jolt_r(transform_com), settings, to_jolt_r(base_offset), collector, query_filter, query_filter, query_filter);

	if (!collector.had_hit()) {
		return false;
	}

	const int max_points = in_result_max * 2;

	int point_count = 0;

	for (int i = 0; i < collector.get_hit_count(); ++i) {
		const JPH::CollideShapeResult &hit = collector.get_hit(i);

		const Vector3 penetration_axis = to_orblit(hit.mPenetrationAxis.Normalized());
		const Vector3 margin_offset = penetration_axis * (float)in_parameters.margin;

		JPH::ContactPoints contact_points1;
		JPH::ContactPoints contact_points2;

		_generate_manifold(hit, contact_points1, contact_points2 JPH_IF_DEBUG_RENDERER(, to_jolt_r(base_offset)));

		for (JPH::uint j = 0; j < contact_points1.size(); ++j) {
			out_results[point_count++] = base_offset + to_orblit(contact_points1[j]) + margin_offset;
			out_results[point_count++] = base_offset + to_orblit(contact_points2[j]);

			if (point_count >= max_points) {
				break;
			}
		}

		if (point_count >= max_points) {
			break;
		}
	}

	out_result_count = point_count / 2;

	return true;
}

bool JoltPhysicsDirectSpaceState3D::rest_info(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeRestInfo *out_info_arg) {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "get_rest_info must not be called while the physics space is being stepped.");

	space->flush_pending_objects();

	JoltShape3D *shape = JoltPhysicsSystem3D::get_singleton()->get_shape(in_parameters.shape_rid);
	RETURN_VALUE_IF_NULL(shape, false);

	const JPH::ShapeRefC jolt_shape = shape->try_build();
	RETURN_VALUE_IF_NULL(jolt_shape, false);

	Transform3D transform = in_parameters.transform;
	JOLT_ENSURE_SCALE_NOT_ZERO(transform, "get_rest_info (maybe from ShapeCast3D?) was passed an invalid transform.");

	Vector3 scale;
	JoltMath::decompose(transform, scale);
	JOLT_ENSURE_SCALE_VALID(jolt_shape, scale, "get_rest_info (maybe from ShapeCast3D?) was passed an invalid transform.");

	const Vector3 com_scaled = to_orblit(jolt_shape->GetCenterOfMass());
	const Transform3D transform_com = transform.translated_local(com_scaled);

	JPH::CollideShapeSettings settings;
	settings.mMaxSeparationDistance = (float)in_parameters.margin;

	const Vector3 &base_offset = transform_com.origin;

	const JoltQueryFilter3D query_filter(*this, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.exclude);
	JoltQueryCollectorClosest<JPH::CollideShapeCollector> collector;
	_collide_shape_queries(jolt_shape, to_jolt(scale), to_jolt_r(transform_com), settings, to_jolt_r(base_offset), collector, query_filter, query_filter, query_filter);

	if (!collector.had_hit()) {
		return false;
	}

	const JPH::CollideShapeResult &hit = collector.get_hit();
	const JoltObject3D *object = space->try_get_object(hit.mBodyID2);
	RETURN_VALUE_IF_NULL(object, false);

	out_info_arg->shape = 0;

	if (const JoltShapedObject3D *shaped_object = object->as_shaped()) {
		const int shape_index = shaped_object->find_shape_index(hit.mSubShapeID2);
		RETURN_VALUE_IF(shape_index == -1, false);
		out_info_arg->shape = shape_index;
	}

	const Vector3 hit_point = base_offset + to_orblit(hit.mContactPointOn2);

	out_info_arg->point = hit_point;
	out_info_arg->normal = to_orblit(-hit.mPenetrationAxis.Normalized());
	out_info_arg->rid = object->get_rid();
	out_info_arg->collider_id = object->get_instance_id();
	out_info_arg->linear_velocity = object->get_velocity_at_position(hit_point);

	return true;
}

Vector3 JoltPhysicsDirectSpaceState3D::get_closest_point_to_object_volume(RID in_object, Vector3 in_point) const {
	RETURN_VALUE_IF_MSG(space->is_stepping(), Vector3(), "get_closest_point_to_object_volume must not be called while the physics space is being stepped.");

	space->flush_pending_objects();

	JoltPhysicsSystem3D *physics_system = JoltPhysicsSystem3D::get_singleton();
	JoltObject3D *object = physics_system->get_area(in_object);

	if (object == nullptr) {
		object = physics_system->get_body(in_object);
	}

	RETURN_VALUE_IF_NULL(object, Vector3());
	RETURN_VALUE_IF(object->get_space() != space, Vector3());

	JoltQueryCollectorAll<JPH::TransformedShapeCollector, 32> collector;
	const JPH::TransformedShape root_shape = object->get_jolt_body()->GetTransformedShape();
	root_shape.CollectTransformedShapes(object->get_jolt_body()->GetWorldSpaceBounds(), collector);

	const JPH::RVec3 point = to_jolt_r(in_point);

	float closest_distance_sq = FLT_MAX;
	JPH::RVec3 closest_point = JPH::RVec3::sZero();

	bool found_point = false;

	for (int i = 0; i < collector.get_hit_count(); ++i) {
		const JPH::TransformedShape &shape_transformed = collector.get_hit(i);
		const JPH::Shape *shape = shape_transformed.mShape;
		if (unlikely(shape->GetSubType() != JoltCustomShapeSubType::INSTANCE_OVERRIDES)) {
			continue;
		}

		shape = static_cast<const JoltCustomInstanceOverridesShape *>(shape)->GetInnerShape();
		if (shape->GetType() != JPH::EShapeType::Convex) {
			continue;
		}

		const JPH::ConvexShape *shape_convex = static_cast<const JPH::ConvexShape *>(shape);

		JPH::GJKClosestPoint gjk;

		JPH::ConvexShape::SupportBuffer shape_support_buffer;
		const JPH::ConvexShape::Support *shape_support = shape_convex->GetSupportFunction(JPH::ConvexShape::ESupportMode::IncludeConvexRadius, shape_support_buffer, shape_transformed.GetShapeScale());

		const JPH::RMat44 shape_rotation = JPH::RMat44::sRotation(shape_transformed.mShapeRotation);
		const JPH::Vec3 shape_com = shape_rotation.Multiply3x3(shape->GetCenterOfMass());
		const JPH::RVec3 shape_pos = shape_transformed.mShapePositionCOM - JPH::RVec3(shape_com);
		const JPH::RMat44 shape_xform = shape_rotation.PostTranslated(shape_pos);
		const JPH::RMat44 shape_xform_inv = shape_xform.InversedRotationTranslation();

		JPH::PointConvexSupport point_support;
		point_support.mPoint = JPH::Vec3(shape_xform_inv * point);

		JPH::Vec3 separating_axis = JPH::Vec3::sAxisX();
		JPH::Vec3 point_on_a = JPH::Vec3::sZero();
		JPH::Vec3 point_on_b = JPH::Vec3::sZero();

		const float distance_sq = gjk.GetClosestPoints(*shape_support, point_support, JPH::cDefaultCollisionTolerance, FLT_MAX, separating_axis, point_on_a, point_on_b);

		if (distance_sq == 0.0f) {
			closest_point = point;
			found_point = true;
			break;
		}

		if (distance_sq < closest_distance_sq) {
			closest_distance_sq = distance_sq;
			closest_point = shape_xform * point_on_a;
			found_point = true;
		}
	}

	if (found_point) {
		return to_orblit(closest_point);
	} else {
		return to_orblit(object->get_jolt_body()->GetPosition());
	}
}

bool JoltPhysicsDirectSpaceState3D::body_test_motion(const JoltBody3D &in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result) const {
	RETURN_VALUE_IF_MSG(space->is_stepping(), false, "body_test_motion (maybe from move_and_slide?) must not be called while the physics space is being stepped.");

	if (!in_body.in_space()) {
		return false;
	}

	space->flush_pending_objects();

	const float margin = MAX((float)in_parameters.margin, 0.0001f);
	const int max_collisions = MIN(in_parameters.max_collisions, 32);

	Transform3D transform = in_parameters.from;
	JOLT_ENSURE_SCALE_NOT_ZERO(transform, vformat("body_test_motion (maybe from move_and_slide?) was passed an invalid transform along with body '%s'.", in_body.to_string()));

	Vector3 scale;
	JoltMath::decompose(transform, scale);

	Vector3 recovery;
	const bool recovered = _body_motion_recover(in_body, transform, margin, in_parameters.exclude_bodies, in_parameters.exclude_objects, recovery);

	transform.origin += recovery;

	real_t safe_fraction = 1.0;
	real_t unsafe_fraction = 1.0;

	const bool hit = _body_motion_cast(in_body, transform, scale, in_parameters.motion, in_parameters.collide_separation_ray, in_parameters.exclude_bodies, in_parameters.exclude_objects, safe_fraction, unsafe_fraction);

	bool collided = false;

	if (hit || (recovered && in_parameters.recovery_as_collision)) {
		collided = _body_motion_collide(in_body, transform.translated(in_parameters.motion * unsafe_fraction), in_parameters.motion, margin, max_collisions, in_parameters.exclude_bodies, in_parameters.exclude_objects, out_result);
	}

	if (out_result == nullptr) {
		return collided;
	}

	if (collided) {
		const PS3DT::MotionCollision &deepest = out_result->collisions[0];

		out_result->travel = recovery + in_parameters.motion * safe_fraction;
		out_result->remainder = in_parameters.motion - in_parameters.motion * safe_fraction;
		out_result->collision_depth = deepest.depth;
		out_result->collision_safe_fraction = safe_fraction;
		out_result->collision_unsafe_fraction = unsafe_fraction;
	} else {
		out_result->travel = recovery + in_parameters.motion;
		out_result->remainder = Vector3();
		out_result->collision_depth = 0.0f;
		out_result->collision_safe_fraction = 1.0f;
		out_result->collision_unsafe_fraction = 1.0f;
		out_result->collision_count = 0;
	}

	return collided;
}
