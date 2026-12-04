/**************************************************************************/
/*  jolt_custom_motion_shape.cpp                                          */

#include "jolt_custom_motion_shape.h"

namespace {

class JoltMotionConvexSupport final : public JPH::ConvexShape::Support {
public:
	JoltMotionConvexSupport(JPH::Vec3Arg in_motion, const JPH::ConvexShape::Support *in_inner_support) :
			motion(in_motion),
			inner_support(in_inner_support) {}

	virtual JPH::Vec3 GetSupport(JPH::Vec3Arg in_direction) const override {
		JPH::Vec3 support = inner_support->GetSupport(in_direction);

		if (in_direction.Dot(motion) > 0) {
			support += motion;
		}

		return support;
	}

	virtual float GetConvexRadius() const override { return inner_support->GetConvexRadius(); }

private:
	JPH::Vec3 motion = JPH::Vec3::sZero();

	const JPH::ConvexShape::Support *inner_support = nullptr;
};

} // namespace

JPH::AABox JoltCustomMotionShape::GetLocalBounds() const {
	JPH::AABox aabb = inner_shape.GetLocalBounds();
	JPH::AABox aabb_translated = aabb;
	aabb_translated.Translate(motion);
	aabb.Encapsulate(aabb_translated);

	return aabb;
}

void JoltCustomMotionShape::GetSupportingFace(const JPH::SubShapeID &in_sub_shape_id, JPH::Vec3Arg in_direction, JPH::Vec3Arg in_scale, JPH::Mat44Arg in_center_of_mass_transform, JPH::Shape::SupportingFace &in_vertices) const {
	// This is technically called when using the enhanced internal edge removal, but `JPH::InternalEdgeRemovingCollector` will
	// only ever use the faces of the second shape in the collision pair, and this shape will always be the first in the pair, so
	// we can safely skip this.
}

const JPH::ConvexShape::Support *JoltCustomMotionShape::GetSupportFunction(JPH::ConvexShape::ESupportMode in_mode, JPH::ConvexShape::SupportBuffer &in_buffer_arg, JPH::Vec3Arg in_scale) const {
	return new (&in_buffer_arg) JoltMotionConvexSupport(motion, inner_shape.GetSupportFunction(in_mode, inner_support_buffer, in_scale));
}
