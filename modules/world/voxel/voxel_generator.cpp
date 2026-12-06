/**************************************************************************/
/*  voxel_generator.cpp                                                   */

#include "voxel_generator.h"

VoxelGenerator::VoxelGenerator(const VoxelGeneratorSettings &in_settings) :
		settings(in_settings) {
	settings.height_scale = MAX(settings.height_scale, 0.0f);
	settings.frequency = CLAMP(settings.frequency, 0.0001f, 1.0f);
	settings.cave_size = CLAMP(settings.cave_size, 0.0f, 1.0f);
	settings.voxel_size = MAX(settings.voxel_size, 0.01f);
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

float VoxelGenerator::get_surface(float in_x_arg, float in_z) const {
	const float mapped = settings.heights.sample(in_x_arg * settings.voxel_size, in_z * settings.voxel_size);
	if (!Math::is_nan(mapped)) {
		return mapped / settings.voxel_size;
	}
	return settings.base_height + settings.height_scale * hills->get_noise_2d(in_x_arg, in_z);
}

float VoxelGenerator::get_distance(const Vector3 &in_voxel, float in_surface) const {
	float distance = in_voxel.y - in_surface;
	if (settings.cave_size > 0.0f && distance < 128.0f) {
		distance = MAX(distance, get_cave_distance(in_voxel));
	}
	return distance;
}

VoxelChunk VoxelGenerator::make_chunk(const Vector3i &in_position) const {
	VoxelChunk chunk;
	const Vector3 origin = Vector3(in_position) * VoxelChunk::SIZE;
	for (int z = 0; z < VoxelChunk::SIZE; z++) {
		for (int x = 0; x < VoxelChunk::SIZE; x++) {
			const float surface = get_surface(origin.x + x, origin.z + z);
			for (int y = 0; y < VoxelChunk::SIZE; y++) {
				chunk.set(x, y, z, VoxelChunk::encode(get_distance(origin + Vector3(x, y, z), surface)));
			}
		}
	}
	chunk.collapse();
	return chunk;
}

void VoxelGenerator::fill_padded(const Vector3 &in_origin, float in_step_arg, int16_t *out_padded) const {
	constexpr int P = VoxelChunk::PADDED;
	for (int z = 0; z < P; z++) {
		for (int x = 0; x < P; x++) {
			const float at_x = in_origin.x + (x - 1) * in_step_arg;
			const float at_z = in_origin.z + (z - 1) * in_step_arg;
			const float surface = get_surface(at_x, at_z);
			for (int y = 0; y < P; y++) {
				const Vector3 voxel(at_x, in_origin.y + (y - 1) * in_step_arg, at_z);
				out_padded[(z * P + y) * P + x] = VoxelChunk::encode(get_distance(voxel, surface) / in_step_arg);
			}
		}
	}
}
