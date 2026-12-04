/**************************************************************************/
/*  jolt_custom_ray_shape.h                                               */

#pragma once

#include "jolt_custom_shape_type.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/ConvexShape.h>

class JoltCustomRayShapeSettings final : public JPH::ConvexShapeSettings {
public:
	JPH::RefConst<JPH::PhysicsMaterial> material;
	float length = 1.0f;
	bool slide_on_slope = false;

	JoltCustomRayShapeSettings() = default;
	JoltCustomRayShapeSettings(float in_length_arg, bool in_slide_on_slope, const JPH::PhysicsMaterial *in_material = nullptr) :
			material(in_material), length(in_length_arg), slide_on_slope(in_slide_on_slope) {}

	virtual JPH::ShapeSettings::ShapeResult Create() const override;
};

class JoltCustomRayShape final : public JPH::ConvexShape {
public:
	JPH::RefConst<JPH::PhysicsMaterial> material;
	float length = 0.0f;
	bool slide_on_slope = false;

	static void register_type();

	JoltCustomRayShape() :
			JPH::ConvexShape(JoltCustomShapeSubType::RAY) {}

	JoltCustomRayShape(const JoltCustomRayShapeSettings &in_settings, JPH::Shape::ShapeResult &in_result) :
			JPH::ConvexShape(JoltCustomShapeSubType::RAY, in_settings, in_result), material(in_settings.material), length(in_settings.length), slide_on_slope(in_settings.slide_on_slope) {
		if (!in_result.HasError()) {
			in_result.Set(this);
		}
	}

	JoltCustomRayShape(float in_length_arg, bool in_slide_on_slope, const JPH::PhysicsMaterial *in_material = nullptr) :
			JPH::ConvexShape(JoltCustomShapeSubType::RAY), material(in_material), length(in_length_arg), slide_on_slope(in_slide_on_slope) {}

	virtual JPH::AABox GetLocalBounds() const override;

	virtual float GetInnerRadius() const override;

	virtual JPH::MassProperties GetMassProperties() const override;

	virtual JPH::Vec3 GetSurfaceNormal(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_local_surface_position) const override { return JPH::Vec3::sAxisZ(); }

	virtual void GetSubmergedVolume(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::Plane &in_surface, float &in_total_volume, float &in_submerged_volume, JPH::Vec3 &in_center_of_buoyancy JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg in_base_offset)) const override {
		in_total_volume = 0.0f;
		in_submerged_volume = 0.0f;
		in_center_of_buoyancy = JPH::Vec3::sZero();
	}

#ifdef JPH_DEBUG_RENDERER
	virtual void Draw(JPH::DebugRenderer *in_renderer, JPH::RMat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, JPH::ColorArg in_color, bool in_use_material_colors, bool in_draw_wireframe) const override;
#endif

	virtual bool CastRay(const JPH::RayCast &in_ray, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::RayCastResult &in_hit) const override { return false; }

	virtual void CastRay(const JPH::RayCast &in_ray, const JPH::RayCastSettings &in_ray_cast_settings, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CastRayCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override {}

	virtual void CollidePoint(JPH::Vec3Arg in_point, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CollidePointCollector &in_collector, const JPH::ShapeFilter &in_shape_filter = JPH::ShapeFilter()) const override {}

	virtual void CollideSoftBodyVertices(JPH::Mat44Arg in_center_of_mass_transform, JPH::Vec3Arg in_scale, const JPH::CollideSoftBodyVertexIterator &in_vertices, JPH::uint in_num_vertices, int in_colliding_shape_index) const override {}

	virtual JPH::Shape::Stats GetStats() const override { return JPH::Shape::Stats(sizeof(*this), 0); }

	virtual float GetVolume() const override { return 0.0f; }

	virtual const JPH::ConvexShape::Support *GetSupportFunction(JPH::ConvexShape::ESupportMode in_mode, JPH::ConvexShape::SupportBuffer &in_buffer_arg, JPH::Vec3Arg in_scale) const override;
};
