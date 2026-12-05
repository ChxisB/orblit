/**************************************************************************/
/*  voxel_generator.h                                                     */

#pragma once

#include "voxel_chunk.h"

#include "core/math/vector3i.h"
#include "core/object/ref_counted.h"

#include "modules/world/noise/fastnoise_lite.h"

// Settings of the generator, in voxels. The sizes are made valid when a generator is made.
struct VoxelGeneratorSettings {
	int seed = 0;
	float base_height = 0.0f;
	float height_scale = 24.0f;
	float frequency = 0.01f;
	float cave_size = 0.0f;
};

// Fills a chunk from a seed: hills from two dimensional noise and, when `cave_size` is above
// zero, winding tunnels where a second noise passes through zero. Distances are close to true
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

public:
	explicit VoxelGenerator(const VoxelGeneratorSettings &in_settings);

	// The settings as made valid.
	const VoxelGeneratorSettings &get_settings() const { return settings; }
	VoxelChunk make_chunk(const Vector3i &in_position) const;
};
