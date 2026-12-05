/**************************************************************************/
/*  voxel_ray.h                                                           */

#pragma once

#include "voxel_field.h"

struct VoxelRayHit {
	bool hit = false;
	// Voxels along the ray.
	float distance = 0.0f;
	Vector3 position;
	// Points out of the ground.
	Vector3 normal;
};

// Finds where a ray first enters the ground of a field. A step is half the distance to the
// surface, at most 2 voxels, so a wall thinner than that can be missed when the ray starts far
// from it. A ray that reaches a chunk that is not loaded stops with no hit. Everything is in
// voxels.
class VoxelRay final {
	static constexpr float MIN_STEP = 0.25f;
	static constexpr float MAX_STEP = 2.0f;
	static constexpr int MAX_STEPS = 4096;
	// Ten halvings narrow a 2 voxel step to about 0.002 voxels.
	static constexpr int REFINE_STEPS = 10;
	static constexpr float NORMAL_STEP = 0.5f;
	static constexpr float MISS = -1.0f;

	static float find_crossing(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_length_arg);
	static float refine(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_outside, float in_inside);
	static Vector3 get_normal(const VoxelField &in_field, const Vector3 &in_point);

public:
	// `in_direction` must be a unit vector and `in_length_arg` above zero.
	static VoxelRayHit cast(const VoxelField &in_field, const Vector3 &in_origin, const Vector3 &in_direction, float in_length_arg);
};
