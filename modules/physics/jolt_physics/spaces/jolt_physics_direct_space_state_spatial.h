/**************************************************************************/
/*  jolt_physics_direct_space_state_spatial.h                                  */

#pragma once

#include "systems/physics_spatial/physics_system_spatial.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

class JoltBody3D;
class JoltShape3D;
class JoltSpace3D;

class JoltPhysicsDirectSpaceState3D final : public PhysicsDirectSpaceState3D {
	ORBLIT_CLASS(JoltPhysicsDirectSpaceState3D, PhysicsDirectSpaceState3D)

	JoltSpace3D *space = nullptr;

	static void register_members() {}

	bool _cast_motion_impl(const JPH::Shape &in_jolt_shape, const Transform3D &in_transform_com, const Vector3 &in_scale, const Vector3 &in_motion, bool in_use_edge_removal, bool in_ignore_overlaps, const JPH::CollideShapeSettings &in_settings, const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter, const JPH::ObjectLayerFilter &in_object_layer_filter, const JPH::BodyFilter &in_body_filter, const JPH::ShapeFilter &in_shape_filter, real_t &out_closest_safe, real_t &out_closest_unsafe) const;

	bool _body_motion_recover(const JoltBody3D &in_body, const Transform3D &in_transform, float in_margin, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, Vector3 &out_recovery) const;
	bool _body_motion_cast(const JoltBody3D &in_body, const Transform3D &in_transform, const Vector3 &in_scale, const Vector3 &in_motion, bool in_collide_separation_ray, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, real_t &out_safe_fraction, real_t &out_unsafe_fraction) const;
	bool _body_motion_collide(const JoltBody3D &in_body, const Transform3D &in_transform, const Vector3 &in_motion, float in_margin, int in_max_collisions, const HashSet<RID> &in_excluded_bodies, const HashSet<ObjectID> &in_excluded_objects, PS3DT::MotionResult *out_result) const;

	int _try_get_face_index(const JPH::Body &in_body, const JPH::SubShapeID &in_sub_shape_id);

	void _generate_manifold(const JPH::CollideShapeResult &in_hit, JPH::ContactPoints &out_contact_points1, JPH::ContactPoints &out_contact_points2 JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg in_center_of_mass)) const;

	void _collide_shape_queries(const JPH::Shape *in_shape, JPH::Vec3Arg in_scale, JPH::RMat44Arg in_transform_com, const JPH::CollideShapeSettings &in_settings, JPH::RVec3Arg in_base_offset, JPH::CollideShapeCollector &in_collector, const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter = JPH::BroadPhaseLayerFilter(), const JPH::ObjectLayerFilter &in_object_layer_filter = JPH::ObjectLayerFilter(), const JPH::BodyFilter &in_body_filter = JPH::BodyFilter(), const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const;
	void _collide_shape_motion(const JPH::Shape *in_shape, JPH::Vec3Arg in_scale, JPH::RMat44Arg in_transform_com, const JPH::CollideShapeSettings &in_settings, JPH::RVec3Arg in_base_offset, JPH::CollideShapeCollector &in_collector, const JPH::BroadPhaseLayerFilter &in_broad_phase_layer_filter = JPH::BroadPhaseLayerFilter(), const JPH::ObjectLayerFilter &in_object_layer_filter = JPH::ObjectLayerFilter(), const JPH::BodyFilter &in_body_filter = JPH::BodyFilter(), const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const;

public:
	JoltPhysicsDirectSpaceState3D() = default;
	explicit JoltPhysicsDirectSpaceState3D(JoltSpace3D *in_space);

	virtual bool intersect_ray(const PS3DT::RayParameters &in_parameters, PS3DT::RayResult &out_result) override;
	virtual int intersect_point(const PS3DT::PointParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override;
	virtual int intersect_shape(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override;
	virtual bool cast_motion(const PS3DT::ShapeParameters &in_parameters, real_t &out_closest_safe, real_t &out_closest_unsafe, PS3DT::ShapeRestInfo *out_info_arg = nullptr) override;
	virtual bool collide_shape(const PS3DT::ShapeParameters &in_parameters, Vector3 *out_results, int in_result_max, int &out_result_count) override;
	virtual bool rest_info(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeRestInfo *out_info_arg) override;
	virtual Vector3 get_closest_point_to_object_volume(RID in_object, Vector3 in_point) const override;

	bool body_test_motion(const JoltBody3D &in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result) const;

	JoltSpace3D &get_space() const { return *space; }
};
