/**************************************************************************/
/*  jolt_custom_instance_overrides_shape.h                                */

#pragma once

#include "jolt_custom_shape_type.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/DecoratedShape.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

class JoltCustomInstanceOverridesShapeSettings final : public JPH::DecoratedShapeSettings {
public:
	bool object_back_face_collision = false;
	bool shape_back_face_collision = false;

	using JPH::DecoratedShapeSettings::DecoratedShapeSettings;

	virtual ShapeResult Create() const override;
};

class JoltCustomInstanceOverridesShape final : public JPH::DecoratedShape {
	bool object_back_face_collision = false;
	bool shape_back_face_collision = false;

public:
	static void register_type();

	JoltCustomInstanceOverridesShape() : JPH::DecoratedShape(JoltCustomShapeSubType::INSTANCE_OVERRIDES) {}

	JoltCustomInstanceOverridesShape(const JoltCustomInstanceOverridesShapeSettings &in_settings, JPH::Shape::ShapeResult &in_result) :
			JPH::DecoratedShape(JoltCustomShapeSubType::INSTANCE_OVERRIDES, in_settings, in_result),
			object_back_face_collision(in_settings.object_back_face_collision),
			shape_back_face_collision(in_settings.shape_back_face_collision) {
		if (!in_result.HasError()) {
			in_result.Set(this);
		}
	}

	bool object_has_back_face_collision() const { return object_back_face_collision; }

	bool shape_has_back_face_collision() const { return shape_back_face_collision; }

	virtual JPH::AABox GetLocalBounds() const override { return mInnerShape->GetLocalBounds(); }

	virtual JPH::AABox GetWorldSpaceBounds(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale) const override { return mInnerShape->GetWorldSpaceBounds(in_center_of_mass_transform, in_scale); }

	virtual float GetInnerRadius() const override { return mInnerShape->GetInnerRadius(); }

	virtual JPH::MassProperties GetMassProperties() const override { return mInnerShape->GetMassProperties(); }

	virtual JPH::Vec3 GetSurfaceNormal(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_local_surface_position) const override { return mInnerShape->GetSurfaceNormal(in_sub_shape_id, in_local_surface_position); }

	virtual JPH::uint64 GetSubShapeUserData(const JPH::SubShapeID &in_sub_shape_id) const override { return GetUserData(); }

	virtual JPH::TransformedShape GetSubShapeTransformedShape(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_position_com, JPH::QuatArg in_rotation, JPH::Vec3Arg in_scale, JPH::SubShapeID &in_remainder) const override { return mInnerShape->GetSubShapeTransformedShape(in_sub_shape_id, in_position_com, in_rotation, in_scale, in_remainder); }

	virtual void GetSubmergedVolume(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::Plane &in_surface, float &in_total_volume, float &in_submerged_volume, JPH::Vec3 &in_center_of_buoyancy JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg in_base_offset)) const override { mInnerShape->GetSubmergedVolume(in_center_of_mass_transform, in_scale, in_surface, in_total_volume, in_submerged_volume, in_center_of_buoyancy JPH_IF_DEBUG_RENDERER(, in_base_offset)); }

#ifdef JPH_DEBUG_RENDERER
	virtual void Draw(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, JPH::ColorArg in_color, bool in_use_material_colors, bool in_draw_wireframe) const override { mInnerShape->Draw(in_renderer, in_center_of_mass_transform, in_scale, in_color, in_use_material_colors, in_draw_wireframe); }

	virtual void DrawGetSupportFunction(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, JPH::ColorArg in_color, bool in_draw_support_direction) const override { mInnerShape->DrawGetSupportFunction(in_renderer, in_center_of_mass_transform, in_scale, in_color, in_draw_support_direction); }

	virtual void DrawGetSupportingFace(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale) const override { mInnerShape->DrawGetSupportingFace(in_renderer, in_center_of_mass_transform, in_scale); }
#endif

	virtual bool CastRay(const JPH::RayCast &in_ray, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::RayCastResult &in_hit) const override { return mInnerShape->CastRay(in_ray, in_sub_shape_id_creator, in_hit); }

	virtual void CastRay(const JPH::RayCast &in_ray, const JPH::RayCastSettings &in_ray_cast_settings, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CastRayCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override;

	virtual void CollidePoint(JPH::Vec3Arg in_point, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CollidePointCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override { mInnerShape->CollidePoint(in_point, in_sub_shape_id_creator, in_collector, in_shape_filter); }

	virtual void CollideSoftBodyVertices(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::CollideSoftBodyVertexIterator &in_vertices, JPH::uint in_num_vertices, int in_colliding_shape_index) const override { mInnerShape->CollideSoftBodyVertices(in_center_of_mass_transform, in_scale, in_vertices, in_num_vertices, in_colliding_shape_index); }

	virtual void TransformShape(JPH::Mat44Arg in_center_of_mass_transform, JPH::TransformedShapeCollector &in_collector) const override { mInnerShape->TransformShape(in_center_of_mass_transform, in_collector); }

	virtual void GetTrianglesStart(JPH::Shape::GetTrianglesContext &in_context_arg, const JPH::AABox &in_box_arg, JPH::Vec3Arg in_position_com, JPH::QuatArg in_rotation, JPH::Vec3Arg in_scale) const override { mInnerShape->GetTrianglesStart(in_context_arg, in_box_arg, in_position_com, in_rotation, in_scale); }

	virtual int GetTrianglesNext(JPH::Shape::GetTrianglesContext &in_context_arg, int in_max_triangles_requested, JPH::Float3 *in_triangle_vertices, const JPH::PhysicsMaterial **in_materials = nullptr) const override { return mInnerShape->GetTrianglesNext(in_context_arg, in_max_triangles_requested, in_triangle_vertices, in_materials); }

	virtual JPH::Shape::Stats GetStats() const override { return JPH::Shape::Stats(sizeof(*this), 0); }

	virtual float GetVolume() const override { return mInnerShape->GetVolume(); }
};
