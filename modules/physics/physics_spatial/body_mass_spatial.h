/**************************************************************************/
/*  body_mass_spatial.h                                                   */

#pragma once

#include "collision_object_spatial.h"

// What the enabled shapes of a body say about its mass, each weighted by its share of the area.
class OrblitShapeMass3D {
	const OrblitCollisionObject3D &object;
	real_t total_area = 0;

public:
	explicit OrblitShapeMass3D(const OrblitCollisionObject3D &in_object);

	// A shape's origin is taken as its center of mass. Zero when the shapes have no area.
	[[nodiscard]] Vector3 center_of_mass(real_t in_mass) const;
	// About the given center, in the body's frame. The identity when no shape has area.
	[[nodiscard]] Basis inertia_tensor(real_t in_mass, const Vector3 &in_center) const;
};
