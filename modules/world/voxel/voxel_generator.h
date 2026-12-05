/**************************************************************************/
/*  voxel_generator.h                                                     */

#pragma once

#include "voxel_chunk.h"
#include "voxel_height_map.h"

#include "core/math/vector3i.h"
#include "core/object/ref_counted.h"

#include "modules/world/noise/fastnoise_lite.h"

// Settings of the generator, in voxels. The sizes are made valid when a generator is made.
// `voxel_size` is only used to read `heights`, whose coordinates and heights are in meters.
struct VoxelGeneratorSettings {
	int seed = 0;
	float base_height = 0.0f;
	float height_scale = 24.0f;
	float frequency = 0.01f;
	float cave_size = 0.0f;
	float voxel_size = 1.0f;
	VoxelHeightMap heights;
};

// Fills a chunk from a seed: hills from two dimensional noise, or from `heights` where it has a
// height, and, when `cave_size` is above zero, winding tunnels where a second noise passes
// through zero. Distances are close to true
// distances on gentle ground and too large on steep ground, which the surface does not mind.
// The same settings and chunk always give the same samples.
class VoxelGenerator {
	// How fast cave noise changes in noise units for each voxel, as a multiple of its frequency.
	static constexpr float CAVE_GRADIENT = 2.0f;
	// The widest tunnel, in noise units, at a `cave_size` of 1.
	static constexpr float CAVE_WIDTH = 0.25f;

	VoxelGeneratorSettings settings;
	Ref<FastNoiseLite> hills;
	Ref<FastNoiseLite> tunnels;

	float get_cave_distance(const Vector3 &in_voxel) const;
	// The height of the ground in voxels above a column of voxel coordinates.
	float get_surface(float in_x_arg, float in_z) const;
	float get_distance(const Vector3 &in_voxel, float in_surface) const;

public:
	explicit VoxelGenerator(const VoxelGeneratorSettings &in_settings);

	// The settings as made valid.
	const VoxelGeneratorSettings &get_settings() const { return settings; }
	VoxelChunk make_chunk(const Vector3i &in_position) const;
	// Fills the 18 cubed samples a mesher reads for a chunk that is `in_step_arg` voxels per sample.
	// Sample 1 is at `in_origin` and the distances are in steps. A step of 1 gives the samples of
	// the chunk at `in_origin` and one more on every side.
	void fill_padded(const Vector3 &in_origin, float in_step_arg, int16_t *out_padded) const;
};
