/**************************************************************************/
/*  jolt_shape_spatial.cpp                                                     */

#include "jolt_shape_spatial.h"

#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_shaped_object_spatial.h"
#include "jolt_custom_instance_overrides_shape.h"

#include <Jolt/Physics/Collision/Shape/MutableCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

namespace {

constexpr float DEFAULT_SOLVER_BIAS = 0.0;

} // namespace

String JoltShape3D::_owners_to_string() const {
	const int owner_count = ref_counts_by_owner.size();

	if (owner_count == 0) {
		return "'<unknown>' and 0 other object(s)";
	}

	const JoltShapedObject3D &random_owner = *ref_counts_by_owner.begin()->key;

	return vformat("'%s' and %d other object(s)", random_owner.to_string(), owner_count - 1);
}

JoltShape3D::~JoltShape3D() = default;

void JoltShape3D::add_owner(JoltShapedObject3D *in_owner) {
	ref_counts_by_owner[in_owner]++;
}

void JoltShape3D::remove_owner(JoltShapedObject3D *in_owner) {
	if (--ref_counts_by_owner[in_owner] <= 0) {
		ref_counts_by_owner.erase(in_owner);
	}
}

void JoltShape3D::remove_self() {
	// `remove_owner` will be called when we `remove_shape`, so we need to copy the map since the
	// iterator would be invalidated from underneath us.
	const HashMap<JoltShapedObject3D *, int> ref_counts_by_owner_copy(ref_counts_by_owner);

	for (const KeyValue<JoltShapedObject3D *, int> &E : ref_counts_by_owner_copy) {
		E.key->remove_shape(this);
	}
}

float JoltShape3D::get_solver_bias() const {
	return DEFAULT_SOLVER_BIAS;
}

void JoltShape3D::set_solver_bias(float in_bias) {
	if (!Math::is_equal_approx(in_bias, DEFAULT_SOLVER_BIAS)) {
		PRINT_WARNING(vformat("Custom solver bias for shapes is not supported when using Jolt Physics. Any such value will be ignored. This shape belongs to %s.", _owners_to_string()));
	}
}

JPH::ShapeRefC JoltShape3D::try_build() {
	jolt_ref_mutex.lock();

	if (jolt_ref == nullptr) {
		jolt_ref = _build();
	}

	jolt_ref_mutex.unlock();

	return jolt_ref;
}

void JoltShape3D::destroy() {
	jolt_ref_mutex.lock();
	jolt_ref = nullptr;
	jolt_ref_mutex.unlock();

	for (const KeyValue<JoltShapedObject3D *, int> &E : ref_counts_by_owner) {
		E.key->_shapes_changed();
	}
}

JPH::ShapeRefC JoltShape3D::with_scale(const JPH::Shape *in_shape, const Vector3 &in_scale) {
	RETURN_VALUE_IF_NULL(in_shape, nullptr);

	const JPH::ScaledShapeSettings shape_settings(in_shape, to_jolt(in_scale));
	const JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
	RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to scale shape with {scale=%v}. It returned the following error: '%s'.", in_scale, to_orblit(shape_result.GetError())));

	return shape_result.Get();
}

JPH::ShapeRefC JoltShape3D::with_basis_origin(const JPH::Shape *in_shape, const Basis &in_basis, const Vector3 &in_origin) {
	RETURN_VALUE_IF_NULL(in_shape, nullptr);

	const JPH::RotatedTranslatedShapeSettings shape_settings(to_jolt(in_origin), to_jolt(in_basis), in_shape);

	const JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
	RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to offset shape with {basis=%s origin=%v}. It returned the following error: '%s'.", in_basis, in_origin, to_orblit(shape_result.GetError())));

	return shape_result.Get();
}

JPH::ShapeRefC JoltShape3D::with_center_of_mass_offset(const JPH::Shape *in_shape, const Vector3 &in_offset_arg) {
	RETURN_VALUE_IF_NULL(in_shape, nullptr);

	const JPH::OffsetCenterOfMassShapeSettings shape_settings(to_jolt(in_offset_arg), in_shape);
	const JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
	RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to offset center of mass with {offset=%v}. It returned the following error: '%s'.", in_offset_arg, to_orblit(shape_result.GetError())));

	return shape_result.Get();
}

JPH::ShapeRefC JoltShape3D::with_center_of_mass(const JPH::Shape *in_shape, const Vector3 &in_center_of_mass) {
	RETURN_VALUE_IF_NULL(in_shape, nullptr);

	const Vector3 center_of_mass_inner = to_orblit(in_shape->GetCenterOfMass());
	const Vector3 center_of_mass_offset = in_center_of_mass - center_of_mass_inner;

	if (center_of_mass_offset == Vector3()) {
		return in_shape;
	}

	return with_center_of_mass_offset(in_shape, center_of_mass_offset);
}

JPH::ShapeRefC JoltShape3D::with_instance_overrides(const JPH::Shape *in_shape, uint64_t in_user_data, bool in_object_has_back_face_collision, bool in_shape_has_back_face_collision) {
	RETURN_VALUE_IF_NULL(in_shape, nullptr);

	JoltCustomInstanceOverridesShapeSettings shape_settings(in_shape);
	shape_settings.mUserData = (JPH::uint64)in_user_data;
	shape_settings.object_back_face_collision = in_object_has_back_face_collision;
	shape_settings.shape_back_face_collision = in_shape_has_back_face_collision;

	const JPH::ShapeSettings::ShapeResult shape_result = shape_settings.Create();
	RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to set instance overrides on shape. It returned the following error: '%s'.", to_orblit(shape_result.GetError())));

	return shape_result.Get();
}

JPH::ShapeRefC JoltShape3D::without_custom_shapes(const JPH::Shape *in_shape) {
	switch (in_shape->GetSubType()) {
		case JoltCustomShapeSubType::RAY:
		case JoltCustomShapeSubType::MOTION: {
			// Replace unsupported shapes with a small sphere.
			return new JPH::SphereShape(0.1f);
		}

		case JoltCustomShapeSubType::INSTANCE_OVERRIDES: {
			const JPH::DecoratedShape *shape = static_cast<const JPH::DecoratedShape *>(in_shape);

			// Replace unsupported decorator shapes with the inner shape.
			return without_custom_shapes(shape->GetInnerShape());
		}

		case JPH::EShapeSubType::StaticCompound: {
			const JPH::StaticCompoundShape *shape = static_cast<const JPH::StaticCompoundShape *>(in_shape);

			JPH::StaticCompoundShapeSettings settings;

			for (const JPH::CompoundShape::SubShape &sub_shape : shape->GetSubShapes()) {
				settings.AddShape(shape->GetCenterOfMass() + sub_shape.GetPositionCOM() - sub_shape.GetRotation() * sub_shape.mShape->GetCenterOfMass(), sub_shape.GetRotation(), without_custom_shapes(sub_shape.mShape));
			}

			const JPH::ShapeSettings::ShapeResult shape_result = settings.Create();
			RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to recreate static compound shape during filtering of custom shapes. It returned the following error: '%s'.", to_orblit(shape_result.GetError())));

			return shape_result.Get();
		}

		case JPH::EShapeSubType::MutableCompound: {
			const JPH::MutableCompoundShape *shape = static_cast<const JPH::MutableCompoundShape *>(in_shape);

			JPH::MutableCompoundShapeSettings settings;

			for (const JPH::MutableCompoundShape::SubShape &sub_shape : shape->GetSubShapes()) {
				settings.AddShape(shape->GetCenterOfMass() + sub_shape.GetPositionCOM() - sub_shape.GetRotation() * sub_shape.mShape->GetCenterOfMass(), sub_shape.GetRotation(), without_custom_shapes(sub_shape.mShape));
			}

			const JPH::ShapeSettings::ShapeResult shape_result = settings.Create();
			RETURN_VALUE_IF_MSG(shape_result.HasError(), nullptr, vformat("Failed to recreate mutable compound shape during filtering of custom shapes. It returned the following error: '%s'.", to_orblit(shape_result.GetError())));

			return shape_result.Get();
		}

		case JPH::EShapeSubType::RotatedTranslated: {
			const JPH::RotatedTranslatedShape *shape = static_cast<const JPH::RotatedTranslatedShape *>(in_shape);

			const JPH::Shape *inner_shape = shape->GetInnerShape();
			const JPH::ShapeRefC new_inner_shape = without_custom_shapes(inner_shape);

			if (inner_shape == new_inner_shape) {
				return in_shape;
			}

			return new JPH::RotatedTranslatedShape(shape->GetPosition(), shape->GetRotation(), new_inner_shape);
		}

		case JPH::EShapeSubType::Scaled: {
			const JPH::ScaledShape *shape = static_cast<const JPH::ScaledShape *>(in_shape);

			const JPH::Shape *inner_shape = shape->GetInnerShape();
			const JPH::ShapeRefC new_inner_shape = without_custom_shapes(inner_shape);

			if (inner_shape == new_inner_shape) {
				return in_shape;
			}

			return new JPH::ScaledShape(new_inner_shape, shape->GetScale());
		}

		case JPH::EShapeSubType::OffsetCenterOfMass: {
			const JPH::OffsetCenterOfMassShape *shape = static_cast<const JPH::OffsetCenterOfMassShape *>(in_shape);

			const JPH::Shape *inner_shape = shape->GetInnerShape();
			const JPH::ShapeRefC new_inner_shape = without_custom_shapes(inner_shape);

			if (inner_shape == new_inner_shape) {
				return in_shape;
			}

			return new JPH::OffsetCenterOfMassShape(new_inner_shape, shape->GetOffset());
		}

		default: {
			return in_shape;
		}
	}
}

Vector3 JoltShape3D::make_scale_valid(const JPH::Shape *in_shape, const Vector3 &in_scale) {
	return to_orblit(in_shape->MakeScaleValid(to_jolt(in_scale)));
}

bool JoltShape3D::is_scale_valid(const Vector3 &in_scale, const Vector3 &in_valid_scale, real_t in_tolerance) {
	return Math::is_equal_approx(in_scale.x, in_valid_scale.x, in_tolerance) && Math::is_equal_approx(in_scale.y, in_valid_scale.y, in_tolerance) && Math::is_equal_approx(in_scale.z, in_valid_scale.z, in_tolerance);
}
