/**************************************************************************/
/*  jolt_shape_instance_spatial.cpp                                            */

#include "jolt_shape_instance_spatial.h"

#include "jolt_shape_spatial.h"

#include <Jolt/Physics/Collision/Shape/DecoratedShape.h>

JoltShapeInstance3D::ShapeReference::ShapeReference(JoltShapedObject3D *in_parent, JoltShape3D *in_shape) :
		parent(in_parent),
		shape(in_shape) {
	if (shape != nullptr) {
		shape->add_owner(parent);
	}
}

JoltShapeInstance3D::ShapeReference::ShapeReference(ShapeReference &&in_other) :
		parent(in_other.parent),
		shape(in_other.shape) {
	in_other.parent = nullptr;
	in_other.shape = nullptr;
}

JoltShapeInstance3D::ShapeReference::~ShapeReference() {
	if (shape != nullptr) {
		shape->remove_owner(parent);
	}
}

JoltShapeInstance3D::ShapeReference &JoltShapeInstance3D::ShapeReference::operator=(ShapeReference &&in_other) {
	if (this != &in_other) {
		SWAP(parent, in_other.parent);
		SWAP(shape, in_other.shape);
	}

	return *this;
}

JoltShapeInstance3D::JoltShapeInstance3D(JoltShapedObject3D *in_parent, JoltShape3D *in_shape, const Transform3D &in_transform, const Vector3 &in_scale, bool in_disabled) :
		transform(in_transform),
		scale(in_scale),
		shape(in_parent, in_shape),
		disabled(in_disabled) {
}

AABB JoltShapeInstance3D::get_aabb() const {
	return get_transform_scaled().xform(shape->get_aabb());
}

bool JoltShapeInstance3D::try_build(bool in_object_has_back_face_collision) {
	RETURN_VALUE_IF(is_disabled(), false);

	const JPH::ShapeRefC maybe_new_shape = shape->try_build();

	if (maybe_new_shape == nullptr) {
		jolt_ref = nullptr;
		return false;
	}

	if (jolt_ref != nullptr) {
		const JPH::DecoratedShape *outer_shape = static_cast<const JPH::DecoratedShape *>(jolt_ref.GetPtr());

		if (outer_shape->GetInnerShape() == maybe_new_shape) {
			return true;
		}
	}

	jolt_ref = JoltShape3D::with_instance_overrides(maybe_new_shape, (uint64_t)id, in_object_has_back_face_collision, shape->has_back_face_collision());

	return true;
}
