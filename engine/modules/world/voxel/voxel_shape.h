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

	VoxelShape(Kind p_kind, const Vector3 &p_a, const Vector3 &p_b, float p_radius) :
			kind(p_kind), a(p_a), b(p_b), radius(MAX(p_radius, 0.0f)) {}

public:
	static VoxelShape ball(const Vector3 &p_centre, float p_radius) {
		return VoxelShape(BALL, p_centre, Vector3(), p_radius);
	}
	static VoxelShape box(const Vector3 &p_centre, const Vector3 &p_half_extents) {
		return VoxelShape(BOX, p_centre, p_half_extents.abs(), 0.0f);
	}
	static VoxelShape capsule(const Vector3 &p_from, const Vector3 &p_to, float p_radius) {
		return VoxelShape(CAPSULE, p_from, p_to, p_radius);
	}

	float distance(const Vector3 &p_point) const {
		switch (kind) {
			case BALL:
				return (p_point - a).length() - radius;
			case BOX: {
				const Vector3 q = (p_point - a).abs() - b;
				return q.max(Vector3()).length() + MIN(MAX(q.x, MAX(q.y, q.z)), 0.0f);
			}
			case CAPSULE: {
				const Vector3 along = b - a;
				const float length_squared = along.length_squared();
				const float t = length_squared > 0.0f ? CLAMP((p_point - a).dot(along) / length_squared, 0.0f, 1.0f) : 0.0f;
				return (p_point - (a + along * t)).length() - radius;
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
