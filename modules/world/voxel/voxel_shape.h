/**************************************************************************/
/*  voxel_shape.h                                                         */

#pragma once

#include "core/math/aabb.h"
#include "core/math/vector3.h"

// A brush: a ball, a box or a capsule, in voxel units. `distance` is negative inside the shape.
// The sizes are made valid on construction, so a shape never has a negative radius.
class VoxelShape {
public:
	enum Kind {
		BALL,
		BOX,
		CAPSULE,
	};

private:
	Kind kind;
	Vector3 a; // Ball center, box center or capsule start.
	Vector3 b; // Box half extents or capsule end.
	float radius;

	VoxelShape(Kind in_kind, const Vector3 &in_a_arg, const Vector3 &in_b_arg, float in_radius) :
			kind(in_kind), a(in_a_arg), b(in_b_arg), radius(MAX(in_radius, 0.0f)) {}

public:
	static VoxelShape ball(const Vector3 &in_centre, float in_radius) {
		return VoxelShape(BALL, in_centre, Vector3(), in_radius);
	}
	static VoxelShape box(const Vector3 &in_centre, const Vector3 &in_half_extents) {
		return VoxelShape(BOX, in_centre, in_half_extents.abs(), 0.0f);
	}
	static VoxelShape capsule(const Vector3 &in_from, const Vector3 &in_to, float in_radius) {
		return VoxelShape(CAPSULE, in_from, in_to, in_radius);
	}

	float distance(const Vector3 &in_point) const {
		switch (kind) {
			case BALL:
				return (in_point - a).length() - radius;
			case BOX: {
				const Vector3 q = (in_point - a).abs() - b;
				return q.max(Vector3()).length() + MIN(MAX(q.x, MAX(q.y, q.z)), 0.0f);
			}
			case CAPSULE: {
				const Vector3 along = b - a;
				const float length_squared = along.length_squared();
				const float t = length_squared > 0.0f ? CLAMP((in_point - a).dot(along) / length_squared, 0.0f, 1.0f) : 0.0f;
				return (in_point - (a + along * t)).length() - radius;
			}
		}
		return 0.0f; // Every kind returns above.
	}

	AABB get_bounds() const {
		switch (kind) {
			case BALL:
				return AABB(a - Vector3(radius, radius, radius), Vector3(radius, radius, radius) * 2.0f);
			case BOX:
				return AABB(a - b, b * 2.0f);
			case CAPSULE: {
				const Vector3 reach(radius, radius, radius);
				const Vector3 low = a.min(b) - reach;
				return AABB(low, a.max(b) + reach - low);
			}
		}
		return AABB();
	}
};
