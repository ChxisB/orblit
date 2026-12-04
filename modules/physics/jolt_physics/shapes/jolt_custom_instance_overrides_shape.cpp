/**************************************************************************/
/*  jolt_custom_instance_overrides_shape.cpp                              */

#include "jolt_custom_instance_overrides_shape.h"

#include "core/error/error_macros.h"

#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>

namespace {

JPH::Shape *construct_instance_overrides_shape() {
	return new JoltCustomInstanceOverridesShape();
}

void collide_instance_overrides_vs_shape(const JPH::Shape *in_shape1, const JPH::Shape *in_shape2, JPH::Vec3Arg in_scale1, JPH::Vec3Arg in_scale2, JPH::Mat44Arg in_center_of_mass_transform1, JPH::Mat44Arg in_center_of_mass_transform2, const JPH::SubShapeIDCreator &in_sub_shape_id_creator1, const JPH::SubShapeIDCreator &in_sub_shape_id_creator2, const JPH::CollideShapeSettings &in_collide_shape_settings, JPH::CollideShapeCollector &in_collector, const JPH::ShapeFilter &in_shape_filter) {
	RETURN_IF(in_shape1->GetSubType() != JoltCustomShapeSubType::INSTANCE_OVERRIDES);

	const JoltCustomInstanceOverridesShape *shape1 = static_cast<const JoltCustomInstanceOverridesShape *>(in_shape1);

	JPH::CollideShapeSettings new_collide_shape_settings = in_collide_shape_settings;
	if (shape1->object_has_back_face_collision() || shape1->shape_has_back_face_collision()) {
		new_collide_shape_settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
	}

	JPH::CollisionDispatch::sCollideShapeVsShape(shape1->GetInnerShape(), in_shape2, in_scale1, in_scale2, in_center_of_mass_transform1, in_center_of_mass_transform2, in_sub_shape_id_creator1, in_sub_shape_id_creator2, new_collide_shape_settings, in_collector, in_shape_filter);
}

void collide_shape_vs_instance_overrides(const JPH::Shape *in_shape1, const JPH::Shape *in_shape2, JPH::Vec3Arg in_scale1, JPH::Vec3Arg in_scale2, JPH::Mat44Arg in_center_of_mass_transform1, JPH::Mat44Arg in_center_of_mass_transform2, const JPH::SubShapeIDCreator &in_sub_shape_id_creator1, const JPH::SubShapeIDCreator &in_sub_shape_id_creator2, const JPH::CollideShapeSettings &in_collide_shape_settings, JPH::CollideShapeCollector &in_collector, const JPH::ShapeFilter &in_shape_filter) {
	RETURN_IF(in_shape2->GetSubType() != JoltCustomShapeSubType::INSTANCE_OVERRIDES);

	const JoltCustomInstanceOverridesShape *shape2 = static_cast<const JoltCustomInstanceOverridesShape *>(in_shape2);

	JPH::CollideShapeSettings new_collide_shape_settings = in_collide_shape_settings;
	if (shape2->object_has_back_face_collision() || shape2->shape_has_back_face_collision()) {
		new_collide_shape_settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
	}

	JPH::CollisionDispatch::sCollideShapeVsShape(in_shape1, shape2->GetInnerShape(), in_scale1, in_scale2, in_center_of_mass_transform1, in_center_of_mass_transform2, in_sub_shape_id_creator1, in_sub_shape_id_creator2, new_collide_shape_settings, in_collector, in_shape_filter);
}

void cast_instance_overrides_vs_shape(const JPH::ShapeCast &in_shape_cast, const JPH::ShapeCastSettings &in_shape_cast_settings, const JPH::Shape *in_shape, JPH::Vec3Arg in_scale, const JPH::ShapeFilter &in_shape_filter, JPH::Mat44Arg in_center_of_mass_transform2, const JPH::SubShapeIDCreator &in_sub_shape_id_creator1, const JPH::SubShapeIDCreator &in_sub_shape_id_creator2, JPH::CastShapeCollector &in_collector) {
	RETURN_IF(in_shape_cast.mShape->GetSubType() != JoltCustomShapeSubType::INSTANCE_OVERRIDES);

	const JoltCustomInstanceOverridesShape *shape = static_cast<const JoltCustomInstanceOverridesShape *>(in_shape_cast.mShape);
	const JPH::ShapeCast shape_cast(shape->GetInnerShape(), in_shape_cast.mScale, in_shape_cast.mCenterOfMassStart, in_shape_cast.mDirection);

	JPH::CollisionDispatch::sCastShapeVsShapeLocalSpace(shape_cast, in_shape_cast_settings, in_shape, in_scale, in_shape_filter, in_center_of_mass_transform2, in_sub_shape_id_creator1, in_sub_shape_id_creator2, in_collector);
}

void cast_shape_vs_instance_overrides(const JPH::ShapeCast &in_shape_cast, const JPH::ShapeCastSettings &in_shape_cast_settings, const JPH::Shape *in_shape, JPH::Vec3Arg in_scale, const JPH::ShapeFilter &in_shape_filter, JPH::Mat44Arg in_center_of_mass_transform2, const JPH::SubShapeIDCreator &in_sub_shape_id_creator1, const JPH::SubShapeIDCreator &in_sub_shape_id_creator2, JPH::CastShapeCollector &in_collector) {
	RETURN_IF(in_shape->GetSubType() != JoltCustomShapeSubType::INSTANCE_OVERRIDES);

	const JoltCustomInstanceOverridesShape *shape = static_cast<const JoltCustomInstanceOverridesShape *>(in_shape);

	JPH::ShapeCastSettings new_shape_cast_settings = in_shape_cast_settings;
	if (shape->object_has_back_face_collision() || shape->shape_has_back_face_collision()) {
		new_shape_cast_settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
	}

	JPH::CollisionDispatch::sCastShapeVsShapeLocalSpace(in_shape_cast, new_shape_cast_settings, shape->GetInnerShape(), in_scale, in_shape_filter, in_center_of_mass_transform2, in_sub_shape_id_creator1, in_sub_shape_id_creator2, in_collector);
}

} // namespace

JPH::ShapeSettings::ShapeResult JoltCustomInstanceOverridesShapeSettings::Create() const {
	if (mCachedResult.IsEmpty()) {
		new JoltCustomInstanceOverridesShape(*this, mCachedResult);
	}

	return mCachedResult;
}

void JoltCustomInstanceOverridesShape::register_type() {
	JPH::ShapeFunctions &shape_functions = JPH::ShapeFunctions::sGet(JoltCustomShapeSubType::INSTANCE_OVERRIDES);

	shape_functions.mConstruct = construct_instance_overrides_shape;
	shape_functions.mColor = JPH::Color::sCyan;

	for (const JPH::EShapeSubType sub_type : JPH::sAllSubShapeTypes) {
		JPH::CollisionDispatch::sRegisterCollideShape(JoltCustomShapeSubType::INSTANCE_OVERRIDES, sub_type, collide_instance_overrides_vs_shape);
		JPH::CollisionDispatch::sRegisterCollideShape(sub_type, JoltCustomShapeSubType::INSTANCE_OVERRIDES, collide_shape_vs_instance_overrides);
		JPH::CollisionDispatch::sRegisterCastShape(JoltCustomShapeSubType::INSTANCE_OVERRIDES, sub_type, cast_instance_overrides_vs_shape);
		JPH::CollisionDispatch::sRegisterCastShape(sub_type, JoltCustomShapeSubType::INSTANCE_OVERRIDES, cast_shape_vs_instance_overrides);
	}
}

void JoltCustomInstanceOverridesShape::CastRay(const JPH::RayCast &in_ray, const JPH::RayCastSettings &in_ray_cast_settings, const JPH::SubShapeIDCreator &in_sub_shape_id_creator, JPH::CastRayCollector &in_collector, const JPH::ShapeFilter &in_shape_filter) const {
	JPH::RayCastSettings new_ray_cast_settings = in_ray_cast_settings;
	if (!shape_has_back_face_collision()) {
		// While ray-casts in Orblit can be configured to hit back-faces, it's only allowed to do so if the `backface_collision` property of the shape is enabled as well.
		new_ray_cast_settings.mBackFaceModeTriangles = JPH::EBackFaceMode::IgnoreBackFaces;
	}

	mInnerShape->CastRay(in_ray, new_ray_cast_settings, in_sub_shape_id_creator, in_collector, in_shape_filter);
}
