/**************************************************************************/
/*  jolt_custom_motion_shape.h                                            */

#pragma once

#include "jolt_custom_shape_type.h"

#include "core/error/error_macros.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

class JoltCustomMotionShape final : public JPH::ConvexShape {
	mutable JPH::ConvexShape::SupportBuffer inner_support_buffer;

	JPH::Vec3 motion = JPH::Vec3::sZero();

	const JPH::ConvexShape &inner_shape;

public:
	explicit JoltCustomMotionShape(const JPH::ConvexShape &in_shape) :
			JPH::ConvexShape(JoltCustomShapeSubType::MOTION), inner_shape(in_shape) {}

	virtual bool MustBeStatic() const override { return false; }

	virtual JPH::Vec3 GetCenterOfMass() const override { RETURN_VALUE_AFTER_ERROR_MSG(JPH::Vec3::sZero(), "Not implemented."); }

	virtual JPH::AABox GetLocalBounds() const override;

	virtual JPH::uint GetSubShapeIDBitsRecursive() const override { RETURN_VALUE_AFTER_ERROR_MSG(0, "Not implemented."); }

	virtual JPH::AABox GetWorldSpaceBounds(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale) const override { RETURN_VALUE_AFTER_ERROR_MSG(JPH::AABox(), "Not implemented."); }

	virtual float GetInnerRadius() const override { RETURN_VALUE_AFTER_ERROR_MSG(0.0f, "Not implemented."); }

	virtual JPH::MassProperties GetMassProperties() const override { RETURN_VALUE_AFTER_ERROR_MSG(JPH::MassProperties(), "Not implemented."); }

	virtual const JPH::PhysicsMaterial *GetMaterial(const JPH::SubShapeID &in_sub_shape_id) const override { RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Not implemented."); }

	virtual JPH::Vec3 GetSurfaceNormal(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_local_surface_position) const override { RETURN_VALUE_AFTER_ERROR_MSG(JPH::Vec3::sZero(), "Not implemented."); }

	virtual void GetSupportingFace(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_direction, JPH::Vec3Arg in_scale, JPH::Mat44Arg in_center_of_mass_transform, JPH::Shape::SupportingFace &in_vertices) const override;

	virtual JPH::uint64 GetSubShapeUserData(const JPH::SubShapeID &in_sub_shape_id) const override { RETURN_VALUE_AFTER_ERROR_MSG(0, "Not implemented."); }

	virtual JPH::TransformedShape GetSubShapeTransformedShape(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_position_com, JPH::QuatArg in_rotation, JPH::Vec3Arg in_scale, JPH::SubShapeID &in_remainder) const override { RETURN_VALUE_AFTER_ERROR_MSG(JPH::TransformedShape(), "Not implemented."); }

	virtual void GetSubmergedVolume(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::Plane &in_surface, float &in_total_volume, float &in_submerged_volume, JPH::Vec3 &in_center_of_buoyancy JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg in_base_offset)) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual const JPH::ConvexShape::Support *GetSupportFunction(JPH::ConvexShape::ESupportMode in_mode, JPH::ConvexShape::SupportBuffer &in_buffer_arg, JPH::Vec3Arg in_scale) const override;

#ifdef JPH_DEBUG_RENDERER
	virtual void Draw(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, JPH::ColorArg in_color, bool in_use_material_colors, bool in_draw_wireframe) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void DrawGetSupportFunction(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, JPH::ColorArg in_color, bool in_draw_support_direction) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void DrawGetSupportingFace(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }
#endif

	virtual bool CastRay(const JPH::RayCast &in_ray, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::RayCastResult &in_hit) const override { RETURN_VALUE_AFTER_ERROR_MSG(false, "Not implemented."); }

	virtual void CastRay(const JPH::RayCast &in_ray, const JPH::RayCastSettings &in_ray_cast_settings, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CastRayCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void CollidePoint(JPH::Vec3Arg in_point, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CollidePointCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void CollideSoftBodyVertices(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::CollideSoftBodyVertexIterator &in_vertices, JPH::uint in_num_vertices, int in_colliding_shape_index) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void CollectTransformedShapes(const JPH::AABox &in_box_arg, JPH::Vec3Arg in_position_com, JPH::QuatArg in_rotation, JPH::Vec3Arg in_scale, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::TransformedShapeCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void TransformShape(JPH::Mat44Arg in_center_of_mass_transform, JPH::TransformedShapeCollector &in_collector) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual void GetTrianglesStart(JPH::Shape::GetTrianglesContext &in_context_arg, const JPH::AABox &in_box_arg, JPH::Vec3Arg in_position_com, JPH::QuatArg in_rotation, JPH::Vec3Arg in_scale) const override { RETURN_AFTER_ERROR_MSG("Not implemented."); }

	virtual int GetTrianglesNext(JPH::Shape::GetTrianglesContext &in_context_arg, int in_max_triangles_requested, JPH::Float3 *in_triangle_vertices, const JPH::PhysicsMaterial **in_materials = nullptr) const override { RETURN_VALUE_AFTER_ERROR_MSG(0, "Not implemented."); }

	virtual JPH::Shape::Stats GetStats() const override { return JPH::Shape::Stats(sizeof(*this), 0); }

	virtual float GetVolume() const override { RETURN_VALUE_AFTER_ERROR_MSG(0.0f, "Not implemented."); }

	virtual bool IsValidScale(JPH::Vec3Arg in_scale) const override { RETURN_VALUE_AFTER_ERROR_MSG(false, "Not implemented."); }

	const JPH::ConvexShape &get_inner_shape() const { return inner_shape; }

	void set_motion(JPH::Vec3Arg in_motion) { motion = in_motion; }
};
