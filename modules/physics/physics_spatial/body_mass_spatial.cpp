/**************************************************************************/
/*  body_mass_spatial.cpp                                                 */

#include "body_mass_spatial.h"

OrblitShapeMass3D::OrblitShapeMass3D(const OrblitCollisionObject3D &in_object) :
		object(in_object) {
	for (int i = 0; i < object.get_shape_count(); i++) {
		if (!object.is_shape_disabled(i)) {
			total_area += object.get_shape_area(i);
		}
	}
}

Vector3 OrblitShapeMass3D::center_of_mass(real_t in_mass) const {
	Vector3 weighted;
	if (total_area == 0.0) {
		return weighted;
	}
	for (int i = 0; i < object.get_shape_count(); i++) {
		if (!object.is_shape_disabled(i)) {
			const real_t share = object.get_shape_area(i) * in_mass / total_area;
			weighted += share * object.get_shape_transform(i).origin;
		}
	}
	return weighted / in_mass;
}

Basis OrblitShapeMass3D::inertia_tensor(real_t in_mass, const Vector3 &in_center) const {
	Basis sum;
	sum.set_zero();
	bool any_area = false;

	for (int i = 0; i < object.get_shape_count(); i++) {
		if (object.is_shape_disabled(i) || object.get_shape_area(i) == 0.0) {
			continue;
		}
		any_area = true;

		const real_t share = object.get_shape_area(i) * in_mass / total_area;
		const Transform3D &placed = object.get_shape_transform(i);
		// The shape's scale is left out. Only its rotation turns its own tensor.
		const Basis turn = placed.basis.orthonormalized();
		const Basis own = turn * Basis::from_scale(object.get_shape(i)->get_moment_of_inertia(share)) * turn.transposed();
		// Parallel axis theorem, for a shape that sits away from the center.
		const Vector3 arm = placed.origin - in_center;
		sum += own + (Basis() * arm.dot(arm) - arm.outer(arm)) * share;
	}

	return any_area ? sum : Basis();
}
