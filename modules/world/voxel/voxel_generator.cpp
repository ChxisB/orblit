/**************************************************************************/
/*  voxel_generator.cpp                                                   */

#include "voxel_generator.h"

VoxelGenerator::VoxelGenerator(const VoxelGeneratorSettings &in_settings) :
		settings(in_settings) {
	settings.height_scale = MAX(settings.height_scale, 0.0f);
	settings.frequency = CLAMP(settings.frequency, 0.0001f, 1.0f);
	settings.cave_size = CLAMP(settings.cave_size, 0.0f, 1.0f);
	hills.instantiate();
	hills->set_seed(settings.seed);
	hills->set_frequency(settings.frequency);
	tunnels.instantiate();
	tunnels->set_seed(settings.seed + 1);
	tunnels->set_frequency(settings.frequency * 4.0f);
}

float VoxelGenerator::get_cave_distance(const Vector3 &in_voxel) const {
	const float width = settings.cave_size * CAVE_WIDTH;
	const float noise = tunnels->get_noise_3dv(in_voxel);
	// Positive inside a tunnel, so the larger of this and the ground distance carves it.
	return (width - Math::abs(noise)) / (tunnels->get_frequency() * CAVE_GRADIENT);
}

VoxelChunk VoxelGenerator::make_chunk(const Vector3i &in_position) const {
	VoxelChunk chunk;
	const Vector3 origin = Vector3(in_position) * VoxelChunk::SIZE;
	for (int z = 0; z < VoxelChunk::SIZE; z++) {
		for (int x = 0; x < VoxelChunk::SIZE; x++) {
			const float surface = settings.base_height + settings.height_scale * hills->get_noise_2d(origin.x + x, origin.z + z);
			for (int y = 0; y < VoxelChunk::SIZE; y++) {
				const Vector3 voxel = origin + Vector3(x, y, z);
				float distance = voxel.y - surface;
				if (settings.cave_size > 0.0f && distance < 128.0f) {
					distance = MAX(distance, get_cave_distance(voxel));
				}
				chunk.set(x, y, z, VoxelChunk::encode(distance));
			}
		}
	}
	chunk.collapse();
	return chunk;
}
